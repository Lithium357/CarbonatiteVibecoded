#include "session.h"
#include <QDebug>
#include <stdexcept>
using namespace crypto;

#define REQUIRE(x) do { if (!(x)) qFatal("Failed: %s", #x); } while (false)

template<class F> void mustReject(F operation) {
    try { operation(); }
    catch (const std::runtime_error &) { return; }
    qFatal("Expected rejection");
}

int main() {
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