#include "session.h"
#include <QCoreApplication>
#include <QDebug>
#include <QEventLoop>
#define CHECK(x)                                                                                   \
    do {                                                                                           \
        if (!(x))                                                                                  \
            qFatal("Failed: %s", #x);                                                              \
    } while (0)
int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    auto request = QByteArray::fromHex("000100002112a442000102030405060708090a0b");
    auto response = QByteArray::fromHex(
        "010100142112a442000102030405060708090a0b802200014100000000200008000121135e12a443");
    CHECK(mappedAddress(response, request).toHex() == "7f0000010001");
    response[8] = 1;
    CHECK(mappedAddress(response, request).isEmpty());
    crypto::Secret key;
    auto frame = crypto::seal(key, QByteArray(12, 0), "message");
    CHECK(crypto::open(key, frame).value() == "message");
    frame[12] ^= 1;
    CHECK(!crypto::open(key, frame));
    for (bool mismatch : {false, true}) {
        Session a, b;
        QByteArray x, y;
        QEventLoop loop;
        int ready = 0, delivered = 0, received = 0;
        bool rejected = false;
        auto data = crypto::random(256 * 1024);
        QObject::connect(&a, &Session::address, [&](auto code) { x = code; });
        QObject::connect(&b, &Session::address, [&](auto code) { y = code; });
        for (auto s : {&a, &b}) {
            QObject::connect(s, &Session::ended, [&](QString reason) {
                qInfo() << reason;
                rejected = reason.contains("authentication");
                loop.quit();
            });
            QObject::connect(s, &Session::connected, [&] {
                if (++ready == 2) {
                    CHECK(a.sendMessage(data, true));
                    CHECK(b.sendMessage("hello", false));
                }
            });
            QObject::connect(s, &Session::delivered, [&] {
                if (++delivered == 3)
                    loop.quit();
            });
        }
        QObject::connect(&b, &Session::received, [&](auto bytes, bool file) {
            CHECK(file && bytes == data);
            ++received;
        });
        QObject::connect(&a, &Session::received, [&](auto bytes, bool file) {
            CHECK(!file && bytes == "hello");
            ++received;
        });
        bool sent = false;
        QObject::connect(&b, &Session::delivered, [&] {
            if (sent) return;
            sent = true;
            media::Source sound;
            sound.format = {media::Kind::Sound, 30, true, 2};
            sound.samples.bytes = QByteArray(2 * media::Audio, 42);
            CHECK(b.sendMedia(sound));
        });
        QObject::connect(&a, &Session::mediaReady, [&] {
            auto &item = a.latestMedia();
            CHECK(item.info().seconds == 30 && item.begin());
            media::Plain part;
            CHECK(item.read(part) && part.bytes == QByteArray(media::Audio, 42));
            ++received;
        });
        a.start(true);
        b.start(true);
        CHECK(!x.isEmpty() && !y.isEmpty());
        CHECK(!a.pair(x));
        CHECK(!a.pair("bad"));
        if (mismatch)
            x[45] = x[45] == 'a' ? 'b' : 'a';
        CHECK(a.pair(y));
        CHECK(b.pair(x));
        QTimer::singleShot(7000, &loop, &QEventLoop::quit);
        loop.exec();
        if (mismatch)
            CHECK(!ready && rejected);
        else
            CHECK(received == 3 && delivered == 3 && a.latestMedia().available());
        a.stop();
        CHECK(!a.latestMedia().available());
        b.stop();
    }
}
