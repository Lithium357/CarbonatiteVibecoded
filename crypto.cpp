#include "crypto.h"
#include <openssl/kdf.h>
#include <openssl/rand.h>
#include <openssl/x509.h>
#include <stdexcept>
namespace crypto {
static void check(bool ok) {
    if (!ok)
        throw std::runtime_error("Cryptographic operation or peer authentication failed.");
}
static auto ptr(const Bytes &b) { return reinterpret_cast<const unsigned char *>(b.constData()); }
static auto out(Bytes &b) { return reinterpret_cast<unsigned char *>(b.data()); }
template <auto Free, class T> auto own(T *p) {
    check(p != nullptr);
    return std::unique_ptr<T, decltype(Free)>(p, Free);
}
Bytes random(int n) {
    Bytes b(n, 0);
    check(RAND_bytes(out(b), n) == 1);
    return b;
}
Bytes hash(const Bytes &b) {
    Bytes h(64, 0);
    check(EVP_Digest(ptr(b), b.size(), out(h), nullptr, EVP_sha512(), nullptr) == 1);
    return h;
}
Key generate(const char *name) {
    return own<EVP_PKEY_free>(EVP_PKEY_Q_keygen(nullptr, nullptr, name));
}
Bytes publicKey(const Key &key) {
    int n = i2d_PUBKEY(key.get(), nullptr);
    check(n > 0);
    Bytes b(n, 0);
    auto p = out(b);
    check(i2d_PUBKEY(key.get(), &p) == n);
    return b;
}
static Key parse(const Bytes &b, const char *name) {
    auto p = ptr(b);
    auto k = own<EVP_PKEY_free>(d2i_PUBKEY(nullptr, &p, b.size()));
    check(p == ptr(b) + b.size() && EVP_PKEY_is_a(k.get(), name) == 1);
    return k;
}
Bytes sign(const Key &k, const Bytes &msg) {
    auto c = own<EVP_MD_CTX_free>(EVP_MD_CTX_new());
    check(EVP_DigestSignInit(c.get(), nullptr, nullptr, nullptr, k.get()) == 1);
    size_t n = EVP_PKEY_get_size(k.get());
    Bytes sig(n, 0);
    check(EVP_DigestSign(c.get(), out(sig), &n, ptr(msg), msg.size()) == 1);
    sig.resize(n);
    return sig;
}
void verify(const Bytes &pub, const Bytes &sig, const Bytes &msg) {
    auto k = parse(pub, "ML-DSA-87");
    auto c = own<EVP_MD_CTX_free>(EVP_MD_CTX_new());
    check(EVP_DigestVerifyInit(c.get(), nullptr, nullptr, nullptr, k.get()) == 1);
    check(EVP_DigestVerify(c.get(), ptr(sig), sig.size(), ptr(msg), msg.size()) == 1);
}
Bytes encapsulate(const Bytes &pub, Secret &s) {
    auto k = parse(pub, "ML-KEM-1024");
    auto c = own<EVP_PKEY_CTX_free>(EVP_PKEY_CTX_new(k.get(), nullptr));
    check(EVP_PKEY_encapsulate_init(c.get(), nullptr) == 1);
    size_t n = 1568, m = 32;
    Bytes b(n, 0);
    check(EVP_PKEY_encapsulate(c.get(), out(b), &n, s.data, &m) == 1 && n == 1568 && m == 32);
    return b;
}
void decapsulate(const Key &k, const Bytes &b, Secret &s) {
    auto c = own<EVP_PKEY_CTX_free>(EVP_PKEY_CTX_new(k.get(), nullptr));
    size_t m = 32;
    check(b.size() == 1568 && EVP_PKEY_decapsulate_init(c.get(), nullptr) == 1 &&
          EVP_PKEY_decapsulate(c.get(), s.data, &m, ptr(b), b.size()) == 1 && m == 32);
}
void derive(const Secret &s, const Bytes &context, const char *label, Secret &dest) {
    auto c = own<EVP_PKEY_CTX_free>(EVP_PKEY_CTX_new_id(EVP_PKEY_HKDF, nullptr));
    size_t n = 32;
    auto salt = hash(context);
    Bytes info(label);
    check(EVP_PKEY_derive_init(c.get()) == 1 &&
          EVP_PKEY_CTX_set_hkdf_md(c.get(), EVP_sha512()) == 1 &&
          EVP_PKEY_CTX_set1_hkdf_salt(c.get(), ptr(salt), 64) == 1 &&
          EVP_PKEY_CTX_set1_hkdf_key(c.get(), s.data, 32) == 1 &&
          EVP_PKEY_CTX_add1_hkdf_info(c.get(), ptr(info), info.size()) == 1 &&
          EVP_PKEY_derive(c.get(), dest.data, &n) == 1 && n == 32);
}
// Each direction has its own key. The 12-byte packet identifier is the GCM IV.
Bytes seal(const Secret &k, const Bytes &iv, const Bytes &b) {
    auto c = own<EVP_CIPHER_CTX_free>(EVP_CIPHER_CTX_new());
    Bytes r(b.size() + 16, 0);
    int n, m;
    check(iv.size() == 12 &&
          EVP_EncryptInit_ex(c.get(), EVP_aes_256_gcm(), nullptr, k.data, ptr(iv)) == 1 &&
          EVP_EncryptUpdate(c.get(), out(r), &n, ptr(b), b.size()) == 1 &&
          EVP_EncryptFinal_ex(c.get(), out(r) + n, &m) == 1 &&
          EVP_CIPHER_CTX_ctrl(c.get(), EVP_CTRL_GCM_GET_TAG, 16, out(r) + b.size()) == 1);
    return iv + r;
}
std::optional<Bytes> open(const Secret &k, const Bytes &b) {
    if (b.size() < 28)
        return {};
    auto c = own<EVP_CIPHER_CTX_free>(EVP_CIPHER_CTX_new());
    Bytes r(b.size() - 28, 0);
    int n, m;
    check(EVP_DecryptInit_ex(c.get(), EVP_aes_256_gcm(), nullptr, k.data, ptr(b)) == 1 &&
          EVP_DecryptUpdate(c.get(), out(r), &n, ptr(b) + 12, r.size()) == 1 &&
          EVP_CIPHER_CTX_ctrl(c.get(), EVP_CTRL_GCM_SET_TAG, 16,
                              const_cast<char *>(b.constData()) + b.size() - 16) == 1);
    if (EVP_DecryptFinal_ex(c.get(), out(r) + n, &m) != 1) {
        if (!r.isEmpty()) OPENSSL_cleanse(r.data(), r.size());
        return {};
    }
    return r;
}
} // namespace crypto
