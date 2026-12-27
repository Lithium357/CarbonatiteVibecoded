#include "session.h"
#include <QDebug>
#include <stdexcept>
#include <openssl/rand.h>
using namespace crypto;

#define REQUIRE(x) do { if (!(x)) qFatal("Failed: %s", #x); } while (false)

template<class F> void mustReject(F operation) {
    try { operation(); }
    catch (const std::runtime_error &) { return; }
    qFatal("Expected rejection");
}

// Separate provider tests for the block primitive and the HKDF MAC.
static void providerChecks() {
    auto key = Bytes::fromHex("000102030405060708090a0b0c0d0e0f101112131415161718191a1b1c1d1e1f");
    auto block = Bytes::fromHex("00112233445566778899aabbccddeeff");
    unsigned char out[64]{};
    int n = 0, extra = 0;
    std::unique_ptr<EVP_CIPHER_CTX, decltype(&EVP_CIPHER_CTX_free)> ctx(
        EVP_CIPHER_CTX_new(), EVP_CIPHER_CTX_free);
    REQUIRE(ctx && EVP_EncryptInit_ex(ctx.get(), EVP_aes_256_ecb(), nullptr,
        reinterpret_cast<const unsigned char *>(key.constData()), nullptr) == 1);
    REQUIRE(EVP_CIPHER_CTX_set_padding(ctx.get(), 0) == 1);
    REQUIRE(EVP_EncryptUpdate(ctx.get(), out, &n,
        reinterpret_cast<const unsigned char *>(block.constData()), block.size()) == 1);
    REQUIRE(EVP_EncryptFinal_ex(ctx.get(), out + n, &extra) == 1 && n + extra == 16);
    REQUIRE(Bytes(reinterpret_cast<char *>(out), 16).toHex() ==
        "8ea2b7ca516745bfeafc49904b496089");

    Bytes macKey(20, 0x0b);
    size_t size = 0;
    REQUIRE(EVP_Q_mac(nullptr, "HMAC", nullptr, "SHA512", nullptr,
        macKey.constData(), macKey.size(), reinterpret_cast<const unsigned char *>("Hi There"),
        8, out, sizeof out, &size) && size == 64);
    REQUIRE(Bytes(reinterpret_cast<char *>(out), 64).toHex() ==
        "87aa7cdea5ef619d4ff0b4241a1d6cb02379f4e2ce4ec2787ad0b30545e17cde"
        "daa833b7d6b8a702038b274eaea3f4e4be9d914eeb61f1702e696c203a126854");

    REQUIRE(crypto::random(12).size() == 12 && RAND_status() == 1);
    auto rng = RAND_get0_public(nullptr);
    REQUIRE(rng && EVP_RAND_get_state(rng) == EVP_RAND_STATE_READY);
    qInfo() << "AES and HMAC passed. Public RNG" << EVP_RAND_get0_name(EVP_RAND_CTX_get0_rand(rng))
            << "reported strength" << EVP_RAND_get_strength(rng);
}

static void timingChecks() {
    BindingTiming binding;
    for (qint64 at : {0, 500, 1500, 3500, 7500, 15500, 31500}) {
        REQUIRE(!binding.due(at - 1));
        REQUIRE(binding.due(at));
        REQUIRE(!binding.due(at));
    }
    REQUIRE(!binding.expired(39499) && binding.expired(39500) && !binding.due(39500));
    TransferTiming sender;
    REQUIRE(sender.sendWindow == 4 && sender.rto == 1000);
    sender.acknowledge(600, false);
    REQUIRE(sender.smoothed == 600 && sender.deviation == 300 && sender.rto == 1800);
    sender.loss();
    REQUIRE(sender.sendWindow == 1 && sender.rto == 3600);
    sender.acknowledge(1200, true);
    REQUIRE(sender.smoothed == 600 && sender.rto == 3600);
    sender.acknowledge(1000, false);
    REQUIRE(sender.smoothed == 650 && sender.deviation == 325 && sender.rto == 1950);
    for (int i = 0; i < 1000; ++i)
        sender.acknowledge(10, false);
    REQUIRE(sender.sendWindow == 32 && sender.rto == 1000);
    for (int i = 0; i < 16; ++i)
        sender.loss();
    REQUIRE(sender.rto == 60000 && sender.sendWindow == 1);
    qInfo() << "STUN schedule and transfer timing passed";
}

int main() {
    timingChecks();
    providerChecks();
    REQUIRE(hash("abc").toHex() ==
        "ddaf35a193617abacc417349ae20413112e6fa4e89a97ea20a9eeee64b55d39a"
        "2192992a274fc1a836ba3c23a3feebbd454d4423643ce80e2a9ac94fa54ca49f");
    Secret zero, a, b;
    derive(zero, "context", "CB1 A to B", a);
    derive(zero, "context", "CB1 B to A", b);
    REQUIRE(Bytes(reinterpret_cast<char *>(a.data), 32).toHex() ==
            "2bf513a672319e966b5fcbbb8f73312c1275b8b8af5787320e0082fbd2aef5ab");
    REQUIRE(CRYPTO_memcmp(a.data, b.data, 32) != 0);

    Bytes iv(12, 0), plain(16, 0);
    auto frame = seal(zero, iv, plain);
    REQUIRE(frame == iv + Bytes::fromHex(
        "cea7403d4d606b6e074ec5d3baf39d18d0d1c8a799996bf0265b98b5d48ab919"));
    REQUIRE(crypto::open(zero, frame) == plain);
    REQUIRE(!crypto::open(a, frame));
    for (int i = 0; i < frame.size(); ++i) {
        auto changed = frame;
        changed[i] ^= 1;
        REQUIRE(!crypto::open(zero, changed));
        REQUIRE(!crypto::open(zero, frame.left(i)));
    }
    mustReject([&] { seal(zero, iv.left(11), plain); });
    qInfo() << "SHA-512, HKDF and AES-GCM passed";

    auto identity = generate("ML-DSA-87");
    auto pub = publicKey(identity), signature = sign(identity, "hello");
    REQUIRE(signature.size() == 4627);
    verify(pub, signature, "hello");
    mustReject([&] { verify(pub, signature, "changed"); });
    mustReject([&] { verify(pub + "!", signature, "hello"); });
    auto kem = generate("ML-KEM-1024");
    auto ct = encapsulate(publicKey(kem), a);
    REQUIRE(ct.size() == 1568);
    decapsulate(kem, ct, b);
    REQUIRE(CRYPTO_memcmp(a.data, b.data, 32) == 0);
    ct[0] ^= 1;
    decapsulate(kem, ct, b);
    REQUIRE(CRYPTO_memcmp(a.data, b.data, 32) != 0);
    qInfo() << "ML-DSA and ML-KEM functional tests passed";

    const auto request = Bytes::fromHex("000100002112a442000102030405060708090a0b");
    auto response = Bytes::fromHex(
        "010100102112a442000102030405060708090a0b00200008000121135e12a443a0ff0000");
    REQUIRE(mappedAddress(response, request).toHex() == "7f0000010001");
    for (int i = 0; i < response.size(); ++i)
        REQUIRE(mappedAddress(response.left(i), request).isEmpty());
    response[32] = 0x20; // unknown comprehension-required attribute
    REQUIRE(mappedAddress(response, request).isEmpty());
    qInfo() << "STUN passed";
}
