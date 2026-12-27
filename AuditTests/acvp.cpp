#include "crypto.h"
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QDebug>
#include <stdexcept>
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

int main(int argc, char **argv) {
    if (argc != 2)
        qFatal("Pass the ACVP fixture directory");
    QDir dir(argv[1]);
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