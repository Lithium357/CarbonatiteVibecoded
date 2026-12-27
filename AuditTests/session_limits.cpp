#include "session.h"
#include <QCoreApplication>
#include <QtEndian>
#include <stdexcept>
#define REQUIRE(x) do { if (!(x)) qFatal("Failed: %s", #x); } while (false)

struct SessionAudit {
    static void run() {
        Session s;
        s.start(true);
        REQUIRE(s.state == Session::Waiting);
        // Isolate the post-handshake state. Use only loopback for ACKs.
        s.host = QHostAddress::LocalHost;
        s.port = s.socket.localPort();
        s.state = Session::Chat;
        s.tx.data[0] = 1;
        s.rx.data[0] = 2;
        int received = 0;
        QObject::connect(&s, &Session::received, [&](QByteArray data, bool file) {
            REQUIRE(!file && data == "a");
            ++received;
        });
        const auto data = crypto::seal(s.rx, QByteArray::fromHex("434231440000000000000001"),
            QByteArray::fromHex("0000000000000001000000010061"));
        s.process(data);
        s.process(data);
        REQUIRE(received == 1 && s.nextReceive == 2);
        const auto ping = crypto::seal(s.rx, QByteArray::fromHex("434231520000000000000002"), {});
        s.process(ping);
        REQUIRE(s.lastPing == 2);
        s.deadline = 123;
        s.process(ping);
        REQUIRE(s.deadline == 123);
        REQUIRE(!s.sendMessage({}, false));
        REQUIRE(!s.sendMessage(QByteArray(16385, 'a'), false));
        REQUIRE(!s.sendMessage(QByteArray(Session::Limit + 1, 'a'), true));
        REQUIRE(s.sendMessage(QByteArray(16384, 'a'), false));
        REQUIRE(!s.sendMessage("busy", false));
        s.pump();
        REQUIRE(!s.pending.isEmpty());
        auto saved = s.pending.first().packet;
        auto before = s.counter;
        s.pending.first().retry = 0;
        s.pump();
        REQUIRE(s.counter == before && s.pending.first().packet == saved);

        constexpr quint64 limit = 1ULL << 24;
        s.counter = limit - 1;
        auto last = s.packet('R');
        REQUIRE(qFromBigEndian<quint64>(last.constData() + 4) == limit);
        bool refused = false;
        try { s.packet('R'); }
        catch (const std::runtime_error &) { refused = true; }
        REQUIRE(refused && s.counter == limit);
        s.stop();
        REQUIRE(s.state == Session::Closed && !s.identity && !s.kem);
        REQUIRE(s.pending.isEmpty() && s.outgoing.isEmpty() && !s.timer.isActive());
        for (int i = 0; i < 32; ++i)
            REQUIRE(!s.tx.data[i] && !s.rx.data[i]);
    }
};

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    SessionAudit::run();
}