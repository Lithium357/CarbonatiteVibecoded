#include "crypto.h"
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QDebug>
#include <stdexcept>
#include <openssl/core_names.h>
using namespace crypto;

static QJsonObject fixture(const QDir &dir, QString name, Bytes digest, int group, int id) {
    QFile file(dir.filePath(name + ".json"));
    if (!file.open(QIODevice::ReadOnly))
        qFatal("Missing ACVP file");
    auto raw = file.readAll();
    if (QCryptographicHash::hash(raw, QCryptographicHash::Sha256).toHex() != digest)
        qFatal("ACVP input digest mismatch");
    for (auto g : QJsonDocument::fromJson(raw).object()["testGroups"].toArray())
        if (g.toObject()["tgId"].toInt() == group)
            for (auto t : g.toObject()["tests"].toArray())
                if (t.toObject()["tcId"].toInt() == id)
                    return t.toObject();
    qFatal("Missing test case %d", id);
}

static Bytes field(const QJsonObject &t, QString name) {
    if (!t[name].isString())
        qFatal("Missing hex field");
    return Bytes::fromHex(t[name].toString().toLatin1());
}

// Provider-only vectors. Fixed inputs never enter the application's RNG.
using Context = std::unique_ptr<EVP_PKEY_CTX, decltype(&EVP_PKEY_CTX_free)>;
static unsigned char *data(Bytes &b) {
    return reinterpret_cast<unsigned char *>(b.data());
}
static void keyGeneration(const QDir &dir, bool kem, int id) {
    auto t = kem ? fixture(dir, "ML-KEM-keyGen-FIPS203",
        "1708c2d54d17a53577cd56694c002ef7a6687baaf05d567a077fee770a56d713", 3, id)
        : fixture(dir, "ML-DSA-keyGen-FIPS204",
        "d4f2771fcb883f8cb77503b6e10416b0e2d4f7c20f5cd4998fa387a3b8ac9c8c", 3, id);
    auto seed = kem ? field(t, "d") + field(t, "z") : field(t, "seed");
    auto name = kem ? "ML-KEM-1024" : "ML-DSA-87";
    Context ctx(EVP_PKEY_CTX_new_from_name(nullptr, name, nullptr), EVP_PKEY_CTX_free);
    OSSL_PARAM params[] = {
        OSSL_PARAM_construct_octet_string("seed", seed.data(), seed.size()),
        OSSL_PARAM_construct_end()};
    EVP_PKEY *raw = nullptr;
    if (!ctx || EVP_PKEY_fromdata_init(ctx.get()) != 1 ||
        EVP_PKEY_fromdata(ctx.get(), &raw, EVP_PKEY_KEYPAIR, params) != 1)
        qFatal("Seed import failed for %s", name);
    Key key(raw, EVP_PKEY_free);
    auto pub = field(t, kem ? "ek" : "pk"), priv = field(t, kem ? "dk" : "sk");
    Bytes a(pub.size(), 0), b(priv.size(), 0);
    size_t n = a.size(), m = b.size();
    if (EVP_PKEY_get_raw_public_key(raw, data(a), &n) != 1 ||
        EVP_PKEY_get_raw_private_key(raw, data(b), &m) != 1 ||
        n != size_t(a.size()) || m != size_t(b.size()) || a != pub || b != priv)
        qFatal("Seed expansion mismatch for %s", name);
    qInfo() << name << "seed expansion passed";
}

static void encapsulation(const QDir &dir, int id) {
    auto t = fixture(dir, "ML-KEM-encapDecap-FIPS203",
        "42d4cf0816c9998fd43259ffd28773944be096a94dff2140346fa3f6de75f055", 3, id);
    auto pub = field(t, "ek"), m = field(t, "m");
    Key key(EVP_PKEY_new_raw_public_key_ex(nullptr, "ML-KEM-1024", nullptr,
        data(pub), pub.size()), EVP_PKEY_free);
    if (!key)
        qFatal("KEM public key import failed");
    Context ctx(EVP_PKEY_CTX_new(key.get(), nullptr), EVP_PKEY_CTX_free);
    OSSL_PARAM params[] = {
        OSSL_PARAM_construct_octet_string(OSSL_KEM_PARAM_IKME, m.data(), m.size()),
        OSSL_PARAM_construct_end()};
    Bytes ct(1568, 0), secret(32, 0);
    size_t n = ct.size(), k = secret.size();
    if (!ctx || EVP_PKEY_encapsulate_init(ctx.get(), params) != 1 ||
        EVP_PKEY_encapsulate(ctx.get(), data(ct), &n, data(secret), &k) != 1 ||
        n != 1568 || k != 32 || ct != field(t, "c") || secret != field(t, "k"))
        qFatal("Encapsulation mismatch");
    qInfo() << "ML-KEM encapsulation passed";
}

static void deterministicSignature(const QJsonObject &t) {
    auto sk = field(t, "sk"), msg = field(t, "message");
    Key key(EVP_PKEY_new_raw_private_key_ex(nullptr, "ML-DSA-87", nullptr,
        data(sk), sk.size()), EVP_PKEY_free);
    std::unique_ptr<EVP_MD_CTX, decltype(&EVP_MD_CTX_free)> ctx(EVP_MD_CTX_new(), EVP_MD_CTX_free);
    int enabled = 1;
    OSSL_PARAM params[] = {
        OSSL_PARAM_construct_int(OSSL_SIGNATURE_PARAM_DETERMINISTIC, &enabled),
        OSSL_PARAM_construct_end()};
    Bytes sig(4627, 0);
    size_t n = sig.size();
    if (!key || !ctx || EVP_DigestSignInit_ex(ctx.get(), nullptr, nullptr, nullptr,
        nullptr, key.get(), params) != 1 ||
        EVP_DigestSign(ctx.get(), data(sig), &n, data(msg), msg.size()) != 1 ||
        n != 4627 || sig != field(t, "signature"))
        qFatal("Deterministic signature mismatch");
    qInfo() << "ML-DSA deterministic signing passed";
}

int main(int argc, char **argv) {
    if (argc != 2)
        qFatal("Pass the ACVP fixture directory");
    QDir dir(argv[1]);
    for (int id = 51; id <= 75; ++id) {
        keyGeneration(dir, true, id);
        keyGeneration(dir, false, id);
        encapsulation(dir, id);
    }
    for (int id = 96; id <= 105; ++id) {
        auto t = fixture(dir, "ML-KEM-encapDecap-FIPS203",
            "42d4cf0816c9998fd43259ffd28773944be096a94dff2140346fa3f6de75f055", 6, id);
        auto dk = field(t, "dk"), expected = field(t, "k");
        Key key(EVP_PKEY_new_raw_private_key_ex(nullptr, "ML-KEM-1024", nullptr,
            reinterpret_cast<const unsigned char *>(dk.constData()), dk.size()), EVP_PKEY_free);
        if (!key || expected.size() != 32)
            qFatal("Cannot import ML-KEM fixture %d", id);
        Secret result;
        decapsulate(key, field(t, "c"), result);
        if (CRYPTO_memcmp(result.data, expected.constData(), 32))
            qFatal("ML-KEM result mismatch %d", id);
        qInfo() << "ML-KEM passed" << id;
    }
    for (int id : {66, 247, 72}) {
        const bool valid = id != 72;
        auto t = valid ? fixture(dir, "ML-DSA-sigGen-FIPS204",
            "ba88872cab864233a00a440bd8702fc6592ab28c46f556d608c82e36a6b0d3b6",
            id == 66 ? 5 : 17, id) : fixture(dir, "ML-DSA-sigVer-FIPS204",
            "4854f7925098fab1a5d934ad9d18c7173588257fded326749977630d5fe9173a", 5, id);
        if (id == 66)
            deterministicSignature(t);
        auto pk = field(t, "pk");
        Key key(EVP_PKEY_new_raw_public_key_ex(nullptr, "ML-DSA-87", nullptr,
            reinterpret_cast<const unsigned char *>(pk.constData()), pk.size()), EVP_PKEY_free);
        if (!key || !field(t, "context").isEmpty())
            qFatal("Cannot import ML-DSA fixture %d", id);
        auto der = publicKey(key);
        bool accepted = true;
        try { verify(der, field(t, "signature"), field(t, "message")); }
        catch (const std::runtime_error &) { accepted = false; }
        if (accepted != valid)
            qFatal("ML-DSA result mismatch %d", id);
        qInfo() << "ML-DSA passed" << id;
    }
}
