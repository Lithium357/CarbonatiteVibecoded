#include "session.h"
#include <QCoreApplication>
#include <QProcess>

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    if (argc != 2) return 1;
    bool roles[2]{};
    for (int attempt = 0; attempt < 40 && !(roles[0] && roles[1]); ++attempt) {
        QProcess desktop;
        desktop.setProcessChannelMode(QProcess::ForwardedErrorChannel);
        Session peer;
        QByteArray mine;
        QObject::connect(&peer, &Session::address, [&](QByteArray code) { mine = code; });
        // Windows may allocate sequential ports. Alternate which peer binds first.
        if (attempt % 2) peer.start(true);
        desktop.start(argv[1], {});
        if (!desktop.waitForReadyRead(5000)) return 2;
        auto key = desktop.readLine().trimmed();
        if (!(attempt % 2)) peer.start(true);
        auto decode = [](const QByteArray &code) {
            return QByteArray::fromBase64(code.mid(4), QByteArray::Base64UrlEncoding);
        };
        int role = decode(mine) < decode(key) ? 0 : 1;
        if (roles[role]) {
            desktop.kill();
            desktop.waitForFinished();
            continue;
        }
        bool text = false, mediaReceived = false, sent = false;
        int delivered = 0;
        auto check = [&] {
            if (text && delivered == 1 && !sent) {
                sent = true;
                media::Source audio;
                audio.format = {media::Kind::Sound, 30, true, 3};
                audio.samples.bytes.fill(42, media::Audio * 3);
                if (!peer.sendMedia(audio)) qFatal("Audio send failed");
            }
            if (text && mediaReceived && delivered == 2) app.exit(0);
        };
        QObject::connect(&peer, &Session::connected, [&] {
            if (!peer.sendMessage(QByteArray("hello ☕").repeated(900), false)) qFatal("Send failed");
        });
        QObject::connect(&peer, &Session::received, [&](QByteArray data, bool file) {
            if (file || data != "desktop ✓") qFatal("Text mismatch");
            text = true;
            check();
        });
        QObject::connect(&peer, &Session::mediaReady, [&] {
            auto &item = peer.latestMedia();
            media::Plain frame;
            if (item.info().seconds != 10 || !item.begin() || !item.read(frame) ||
                frame.bytes != QByteArray(media::Audio, 13) || item.begin() || !item.expire(300))
                qFatal("Playback mismatch");
            mediaReceived = true;
            check();
        });
        QObject::connect(&peer, &Session::delivered, [&] { ++delivered; check(); });
        QObject::connect(&peer, &Session::ended, [&](QString) { app.exit(3); });
        QTimer timeout;
        QObject::connect(&timeout, &QTimer::timeout, [&] { app.exit(4); });
        timeout.start(18000);
        desktop.write(mine + '\n');
        if (!peer.pair(key) || app.exec() || !desktop.waitForFinished(3000) ||
            desktop.exitStatus() != QProcess::NormalExit || desktop.exitCode()) return 5;
        roles[role] = true;
        qInfo("Two-process exchange passed, role %d", role);
    }
    return roles[0] && roles[1] ? 0 : 6;
}
