#include "platform.h"
#include <QBuffer>
#include <QCoreApplication>
#include <QVariant>
#include <QFile>
#include <QImageReader>
#include <QJniObject>
#include <QPainter>
#include <QScopeGuard>

namespace mobile {
using Android = QNativeInterface::QAndroidApplication;

bool secureWindow() {
    auto result = Android::runOnAndroidMainThread([]() -> QVariant {
        if (!Android::isActivityContext()) return false;
        QJniObject activity = Android::context();
        auto window = activity.callObjectMethod("getWindow", "()Landroid/view/Window;");
        if (!window.isValid()) return false;
        constexpr jint secure = 0x2000;
        window.callMethod<void>("addFlags", "(I)V", secure);
        auto params = window.callObjectMethod("getAttributes",
            "()Landroid/view/WindowManager$LayoutParams;");
        return params.isValid() && (params.getField<jint>("flags") & secure);
    });
    return result.result().toBool();
}

QHostAddress wifiAddress() {
    QJniObject context = Android::context();
    auto service = QJniObject::fromString("connectivity");
    auto manager = context.callObjectMethod("getSystemService",
        "(Ljava/lang/String;)Ljava/lang/Object;", service.object());
    if (!manager.isValid()) return {};
    auto network = manager.callObjectMethod("getActiveNetwork", "()Landroid/net/Network;");
    if (!network.isValid()) return {};
    auto caps = manager.callObjectMethod("getNetworkCapabilities",
        "(Landroid/net/Network;)Landroid/net/NetworkCapabilities;", network.object());
    if (!caps.isValid() || !caps.callMethod<jboolean>("hasTransport", "(I)Z", jint(1))) return {};
    auto links = manager.callObjectMethod("getLinkProperties",
        "(Landroid/net/Network;)Landroid/net/LinkProperties;", network.object());
    if (!links.isValid()) return {};
    auto addresses = links.callObjectMethod("getLinkAddresses", "()Ljava/util/List;");
    if (!addresses.isValid()) return {};
    const int count = addresses.callMethod<jint>("size", "()I");
    for (int i = 0; i < count; ++i) {
        auto link = addresses.callObjectMethod("get", "(I)Ljava/lang/Object;", jint(i));
        auto address = link.callObjectMethod("getAddress", "()Ljava/net/InetAddress;");
        QHostAddress ip(address.callObjectMethod("getHostAddress", "()Ljava/lang/String;").toString());
        if (ip.protocol() == QAbstractSocket::IPv4Protocol && ip.isPrivateUse()) return ip;
    }
    return {};
}

bool readPhoto(const QString &path, media::Source &source) {
    QFile file(path);
    if (!path.startsWith("content://") || !file.open(QIODevice::ReadOnly)) return false;
    auto data = file.read(media::MaxFile + 1);
    const auto wipe = qScopeGuard([&] { OPENSSL_cleanse(data.data(), data.size()); });
    if (data.isEmpty() || data.size() > media::MaxFile) return false;
    QBuffer buffer(&data);
    buffer.open(QIODevice::ReadOnly);
    QImageReader reader(&buffer);
    reader.setDecideFormatFromContent(true);
    reader.setAutoTransform(true);
    auto size = reader.size();
    if (!size.isValid() || size.isEmpty() || size.width() > 16384 || size.height() > 16384 ||
        qint64(size.width()) * size.height() > 64000000) return false;
    reader.setScaledSize(size.scaled(1024, 768, Qt::KeepAspectRatio).expandedTo({1, 1}));
    auto image = reader.read();
    if (image.isNull()) return false;
    const auto clearImage = qScopeGuard([&] { image.fill(0); });
    if (image.width() > 1024 || image.height() > 768) return false;
    source.pixels.bytes.fill(0, media::Picture);
    QImage canvas(reinterpret_cast<uchar *>(source.pixels.bytes.data()), 1024, 768,
                  QImage::Format_RGB888);
    QPainter painter(&canvas);
    painter.drawImage((1024 - image.width()) / 2, (768 - image.height()) / 2, image);
    painter.end();
    return source.valid();
}
}
