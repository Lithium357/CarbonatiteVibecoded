#pragma once
#include <QByteArray>
#include <memory>
#include <openssl/evp.h>
#include <optional>
namespace crypto {
using Bytes = QByteArray;
using Key = std::unique_ptr<EVP_PKEY, decltype(&EVP_PKEY_free)>;
struct Secret {
    unsigned char data[32]{};
    Secret() = default;
    Secret(const Secret &) = delete;
    ~Secret() { OPENSSL_cleanse(data, sizeof data); }
};
Bytes random(int n);
Bytes hash(const Bytes &);
Key generate(const char *);
Bytes publicKey(const Key &);
Bytes sign(const Key &, const Bytes &);
void verify(const Bytes &pub, const Bytes &signature, const Bytes &message);
Bytes encapsulate(const Bytes &pub, Secret &);
void decapsulate(const Key &, const Bytes &, Secret &);
void derive(const Secret &, const Bytes &transcript, const char *label, Secret &);
Bytes seal(const Secret &, const Bytes &nonce, const Bytes &plain);
std::optional<Bytes> open(const Secret &, const Bytes &frame);
} // namespace crypto
