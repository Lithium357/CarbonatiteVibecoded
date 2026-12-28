#include "session.h"
#include <QCoreApplication>
#include <QtEndian>
#include <stdexcept>
#define REQUIRE(x) do { if (!(x)) qFatal("Failed: %s", #x); } while (false)

struct SessionAudit {
    static void discovery() {
        // Replace the external service with a local socket, without DNS.
        QUdpSocket server;
        REQUIRE(server.bind(QHostAddress::LocalHost, 0));
        Session s;
        s.start(true);
        s.state = Session::Discovery;
        s.host = QHostAddress::LocalHost;
        s.port = server.localPort();
        s.stun = QByteArray::fromHex("000100002112a442000102030405060708090a0b");
        // Advance only the scheduler, keeping real UDP on loopback.
        auto request = s.stun;
        for (qint64 at : {0, 500, 1500, 3500, 7500, 15500, 31500}) {
            if (at) {
                s.tickAt(at - 1);
                REQUIRE(!server.hasPendingDatagrams());
            }
            s.tickAt(at);
            REQUIRE(server.hasPendingDatagrams() || server.waitForReadyRead(2000));
            QByteArray wire(20, 0);
            REQUIRE(server.readDatagram(wire.data(), wire.size()) == 20);
            REQUIRE(wire == request);
        }
        s.tickAt(39499);
        REQUIRE(s.state == Session::Discovery && !server.hasPendingDatagrams());
        QString reason;
        QObject::connect(&s, &Session::ended, [&](QString value) { reason = value; });
        auto deliver = [&](const QByteArray &payload) {
            REQUIRE(server.writeDatagram(payload, s.host, s.socket.localPort()) == payload.size());
            REQUIRE(s.socket.waitForReadyRead(2000));
        };
        auto reply = QByteArray::fromHex(
            "010100102112a442000102030405060708090a0b00200008000121135e12a44320ff0000");
        auto unrelated = reply;
        unrelated[8] ^= 1;
        deliver(unrelated);
        REQUIRE(s.state == Session::Discovery);
        deliver(reply.left(25));
        REQUIRE(s.state == Session::Discovery);
        deliver(reply);
        REQUIRE(s.state == Session::Closed && reason.contains("STUN"));

        Session timeout;
        timeout.start(true);
        timeout.state = Session::Discovery;
        timeout.host = QHostAddress::LocalHost;
        timeout.port = server.localPort();
        timeout.stun = request;
        for (qint64 at : {0, 500, 1500, 3500, 7500, 15500, 31500, 39500})
            timeout.tickAt(at);
        REQUIRE(timeout.state == Session::Closed && !timeout.socket.isOpen());
    }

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
        s.mediaTx.data[0] = 3;
        s.mediaRx.data[0] = 4;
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
        REQUIRE(s.pending.size() == 4);
        auto saved = s.pending.first().packet;
        auto before = s.counter;
        s.pending.first().retry = 0;
        s.pump();
        REQUIRE(s.counter == before && s.pending.first().packet == saved);
        REQUIRE(s.transfer.sendWindow == 1 && s.transfer.rto == 2000);
        s.pending.first().retry = 0;
        s.pump();
        REQUIRE(s.transfer.rto == 4000 && s.counter == before);
        auto ack = crypto::seal(s.rx, QByteArray::fromHex("434231410000000000000003"),
                                QByteArray::fromHex("0000000000000001"));
        s.process(ack);
        REQUIRE(s.pending.size() == 3 && s.transfer.sendWindow == 2 && s.transfer.rto == 4000);
        s.process(ack);
        REQUIRE(s.pending.size() == 3 && s.transfer.sendWindow == 2);
        auto cleanAck = crypto::seal(s.rx, QByteArray::fromHex("434231410000000000000004"),
                                     QByteArray::fromHex("0000000000000002"));
        s.process(cleanAck);
        REQUIRE(s.transfer.smoothed >= 1 && s.transfer.rto >= 1000);

        constexpr quint64 limit = 1ULL << 24;
        s.counter = limit - 1;
        auto last = s.packet('R');
        REQUIRE(qFromBigEndian<quint64>(last.constData() + 4) == limit);
        bool refused = false;
        try { s.packet('R'); }
        catch (const std::runtime_error &) { refused = true; }
        REQUIRE(refused && s.counter == limit);
        QString reason;
        QObject::connect(&s, &Session::ended, [&](QString value) { reason = value; });
        s.deadline = s.clock.elapsed() + 10000;
        s.nextPing = 0;
        REQUIRE(QMetaObject::invokeMethod(&s.timer, "timeout", Qt::DirectConnection));
        REQUIRE(reason.contains("Packet limit"));
        REQUIRE(s.state == Session::Closed && !s.identity && !s.kem);
        REQUIRE(s.pending.isEmpty() && s.outgoing.isEmpty() && !s.timer.isActive());
        for (int i = 0; i < 32; ++i)
            REQUIRE(!s.tx.data[i] && !s.rx.data[i] && !s.mediaTx.data[i] && !s.mediaRx.data[i]);
    }
};

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    SessionAudit::run();
    SessionAudit::discovery();
}
