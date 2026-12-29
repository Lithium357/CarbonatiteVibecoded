#include "session.h"
#include <QHostInfo>
#include <QNetworkDatagram>
#include <QNetworkInterface>
#include <QtEndian>
#include <stdexcept>
using namespace crypto;
namespace {
template <class T> Bytes encode(T n) {
    n = qToBigEndian(n);
    return Bytes(reinterpret_cast<const char *>(&n), sizeof n);
}
template <class T> T get(const Bytes &b, int i = 0) { return qFromBigEndian<T>(b.constData() + i); }
void wipe(Bytes &b) {
    if (!b.isEmpty())
        OPENSSL_cleanse(b.data(), b.size());
    b.clear();
}
constexpr quint64 PacketLimit = 1ULL << 24;
constexpr int Chunk = 1024, Window = TransferTiming::MaxWindow;
const Bytes prefix = "CB1-";
// Empty endpoint means ignore the datagram. A matching, well-formed
// success response with no usable mapping fails the transaction instead.
struct BindingResult {
    Bytes endpoint;
    bool failed = false;
};
BindingResult bindingResult(const Bytes &b, const Bytes &request) {
    if (request.size() != 20 || b.size() < 20 || get<quint16>(b) != 0x101 ||
        get<quint16>(b, 2) != b.size() - 20 || b.mid(4, 16) != request.mid(4))
        return {};
    Bytes result;
    bool unsupported = false;
    for (int i = 20; i < b.size();) {
        if (i + 4 > b.size())
            return {};
        int type = get<quint16>(b, i), len = get<quint16>(b, i + 2);
        i += 4;
        int padded = (len + 3) & ~3;
        if (i + padded > b.size())
            return {};
        // RFC 8489 §6.3.3: discard success responses with unsupported
        // comprehension-required attributes. Only XOR-MAPPED-ADDRESS is used.
        if (type < 0x8000 && type != 0x20)
            unsupported = true;
        if (type == 0x20 && len == 8 && b[i + 1] == 1 && result.isEmpty())
            result = encode<quint32>(get<quint32>(b, i + 4) ^ 0x2112a442) +
                     encode<quint16>(get<quint16>(b, i + 2) ^ 0x2112);
        i += padded;
    }
    if (unsupported || result.isEmpty())
        return {{}, true};
    return {result, false};
}
} // namespace

Bytes mappedAddress(const Bytes &b, const Bytes &request) {
    return bindingResult(b, request).endpoint;
}
void Session::start(bool local, QHostAddress lan) {
    if (clock.isValid() || state == Closed)
        return;
    if (!lan.isNull()) {
        for (const auto &iface : QNetworkInterface::allInterfaces()) {
            if (!(iface.flags() & QNetworkInterface::IsUp)) continue;
            for (const auto &entry : iface.addressEntries())
                if (entry.ip() == lan && entry.prefixLength() > 0)
                    lanPrefix = entry.prefixLength();
        }
        if (local || lanPrefix < 1 || lan.isLoopback() || lan.protocol() != QAbstractSocket::IPv4Protocol) {
            stop("Network address unavailable. Choose a connected Wi-Fi or Ethernet adapter.");
            return;
        }
        lanAddress = lan;
    }
    localOnly = local;
    clock.start();
    deadline = 12000;
    connect(&socket, &QUdpSocket::readyRead, this, [this] {
        try {
            read();
        } catch (...) {
            stop(counter >= PacketLimit ? "Packet limit reached. Start a new session." : "Peer authentication or packet validation failed.");
        }
    });
    connect(&timer, &QTimer::timeout, this, [this] {
        try {
            tick();
        } catch (...) {
            stop(counter >= PacketLimit ? "Packet limit reached. Start a new session." : "Session failed.");
        }
    });
    const QHostAddress bindTo = lan.isNull()
        ? QHostAddress(local ? QHostAddress::LocalHost : QHostAddress::AnyIPv4) : lan;
    if (!socket.bind(bindTo, 0)) {
        stop("UDP bind failed.");
        return;
    }
    timer.start(15);
    try {
        identity = generate("ML-DSA-87");
        if (local || !lanAddress.isNull()) {
            publish(encode<quint32>(socket.localAddress().toIPv4Address()) + encode(socket.localPort()));
            return;
        }
        stun = Bytes::fromHex("000100002112a442") + crypto::random(12);
        QHostInfo::lookupHost("stun.cloudflare.com", this, [this](const QHostInfo &info) {
            if (state != Discovery)
                return;
            for (auto a : info.addresses())
                if (a.protocol() == QAbstractSocket::IPv4Protocol) {
                    host = a;
                    return;
                }
            stop("Cannot resolve Cloudflare STUN.");
        });
    } catch (...) {
        stop("OpenSSL 3.5 with post-quantum support is required.");
    }
}
void Session::publish(Bytes endpoint) {
    nextRetry = clock.elapsed() + 15000;
    state = Waiting;
    mine = endpoint + hash(publicKey(identity));
    emit address(prefix + mine.toBase64(Bytes::Base64UrlEncoding | Bytes::OmitTrailingEquals));
}
bool Session::pair(Bytes code) {
    if (state != Waiting || code.size() != 98 || !code.startsWith(prefix))
        return false;
    peer = Bytes::fromBase64(code.mid(4),
                             Bytes::Base64UrlEncoding | Bytes::AbortOnBase64DecodingErrors);
    if (peer.size() != 70 || peer.mid(6) == mine.mid(6) || !get<quint16>(peer, 4))
        return false;
    QHostAddress target(get<quint32>(peer));
    if (target.isLoopback() != localOnly || target.isMulticast() ||
        target == QHostAddress::Broadcast || !get<quint32>(peer))
        return false;
    if (!lanAddress.isNull() && !target.isInSubnet(lanAddress, lanPrefix))
        return false;
    host = target;
    port = get<quint16>(peer, 4);
    first = mine < peer;
    context = prefix + (first ? mine + peer : peer + mine);
    state = Handshake;
    deadline = clock.elapsed() + 30000;
    nextRetry = 0;
    try {
        if (first) {
            kem = generate("ML-KEM-1024");
            prepareFlight(publicKey(kem));
        }
    } catch (...) {
        stop("Cannot create session keys.");
    }
    return true;
}
void Session::send(const Bytes &b) { socket.writeDatagram(b, host, port); }
void Session::prepareFlight(const Bytes &body) {
    auto pub = publicKey(identity);
    flight = encode<quint16>(pub.size()) + pub + body + sign(identity, context + body);
    context += hash(flight);
    nextRetry = 0;
}
void Session::handshake(Bytes b) {
    // One signed flight per peer, split below typical IPv4 path MTUs.
    if (b.size() < 4 || b.size() > Chunk + 3)
        return;
    int i = quint8(b[1]), count = quint8(b[2]);
    if (count > 12 || i >= count)
        return;
    pieces[i] = b.mid(3);
    Bytes full;
    for (int j = 0; j < count; j++) {
        if (pieces[j].isEmpty())
            return;
        full += pieces[j];
    }
    constexpr int signatureSize = 4627;
    if (full.size() < signatureSize + 3)
        return;
    int n = get<quint16>(full);
    if (n + 2 + signatureSize >= full.size())
        return;
    auto pub = full.mid(2, n), body = full.mid(n + 2, full.size() - n - 2 - signatureSize);
    if (hash(pub) != peer.mid(6))
        throw std::runtime_error("Unexpected peer");
    verify(pub, full.right(signatureSize), context + body);
    context += hash(full);
    Secret shared;
    if (first) {
        decapsulate(kem, body, shared);
        flight.clear();
    } else
        prepareFlight(encapsulate(body, shared));
    derive(shared, context, "CB1 A to B", first ? tx : rx);
    derive(shared, context, "CB1 B to A", first ? rx : tx);
    derive(shared, context, "CB1 media A to B", first ? mediaTx : mediaRx);
    derive(shared, context, "CB1 media B to A", first ? mediaRx : mediaTx);
    identity.reset();
    kem.reset();
    state = Confirm;
}
Bytes Session::packet(char kind, const Bytes &payload) {
    // Local CB1 usage policy per directional key, including control packets.
    // A retry sends the stored ciphertext and does not consume another IV.
    if (counter >= PacketLimit)
        throw std::runtime_error("Session packet limit reached");
    return seal(tx, Bytes("CB1") + kind + encode(++counter), payload);
}
// RFC 8489 section 6.2.1. The final wait is 16 initial RTOs.
bool BindingTiming::due(qint64 now) {
    if (attempts >= Requests || now < next)
        return false;
    ++attempts;
    next = now + (attempts == Requests ? 8000 : 500 * (1 << (attempts - 1)));
    return true;
}

void TransferTiming::loss() {
    sendWindow = 1;
    growth = 0;
    rto = qMin<qint64>(60000, 2 * rto);
}

void TransferTiming::acknowledge(qint64 elapsed, bool retried) {
    if (++growth >= sendWindow) {
        growth = 0;
        sendWindow = qMin(MaxWindow, sendWindow + 1);
    }
    // Karn's rule: only a unique transmission can supply a timing sample.
    if (retried)
        return;
    const qint64 sample = qMax<qint64>(1, elapsed);
    if (!smoothed) {
        smoothed = sample;
        deviation = sample / 2;
    } else {
        deviation = (3 * deviation + qAbs(smoothed - sample)) / 4;
        smoothed = (7 * smoothed + sample) / 8;
    }
    rto = qBound(qint64(1000), smoothed + qMax<qint64>(15, 4 * deviation), qint64(60000));
}

void Session::tick() { tickAt(clock.elapsed()); }
void Session::tickAt(qint64 now) {
    if (state == Closed)
        return;
    if (state == Waiting) {
        if (!localOnly && lanAddress.isNull() && now >= nextRetry) {
            stun.replace(8, 12, crypto::random(12));
            send(stun);
            nextRetry = now + 15000;
        }
        return;
    }
    if (state == Discovery) {
        if ((!binding.attempts && now >= deadline) || binding.expired(now))
            stop("STUN timed out.");
        else if (!host.isNull() && binding.due(now))
            send(stun);
        return;
    }
    if (now >= deadline) {
        stop(localOnly ? "Timed out. Choose This computer in both windows and click Connect in both."
             : !lanAddress.isNull() ? "LAN timed out. Check both adapters, connect on both devices and check private-network firewall permissions or Wi-Fi client isolation."
             : "Internet pairing timed out. On one network choose Same Wi-Fi / LAN. On one PC choose This computer. Some routers block direct UDP.");
        return;
    }
    if ((state == Handshake || state == Confirm) && now >= nextRetry) {
        nextRetry = now + 400;
        if (state == Handshake && !first)
            send("P");
        int count = (flight.size() + Chunk - 1) / Chunk;
        for (int i = 0; i < count; i++)
            send(Bytes("H") + char(i) + char(count) + flight.mid(i * Chunk, Chunk));
    }
    if (state == Chat || state == Confirm) {
        if (now >= nextPing) {
            send(packet('R'));
            nextPing = now + (state == Confirm ? 350 : 3000);
        }
        if (!outgoing.isEmpty() && now - lastProgress > 20000) {
            stop("Delivery timed out.");
            return;
        }
        pump();
    }
}
void Session::read() {
    for (int budget = 128; budget > 0 && socket.hasPendingDatagrams(); --budget) {
        auto d = socket.receiveDatagram(65536);
        if (d.senderAddress() != host || d.senderPort() != port)
            continue;
        auto b = d.data();
        if (state == Discovery || state == Waiting) {
            const auto reply = bindingResult(b, stun);
            if (reply.failed) {
                stop("STUN binding failed. No usable mapping.");
                return;
            }
            if (!reply.endpoint.isEmpty() && reply.endpoint != mine.left(6))
                publish(reply.endpoint);
        } else if (state == Handshake && b.startsWith('H'))
            handshake(b);
        else if ((state == Confirm || state == Chat) && b.size() <= 1100 && b.startsWith("CB1"))
            process(b);
        if (state == Closed)
            return;
    }
    if (socket.hasPendingDatagrams())
        QTimer::singleShot(0, this, [this] {
            if (state != Closed)
                try {
                    read();
                } catch (...) {
                    stop("Protocol error.");
                }
        });
}
bool Session::sendMedia(const media::Source &source) {
    if (state != Chat || !outgoing.isEmpty() || !source.valid() || sentMedia >= PacketLimit)
        return false;
    try {
        return sendMessage(media::encode(mediaTx, ++sentMedia, source), true);
    } catch (const std::exception &) {
        return false;
    }
}
bool Session::sendMessage(Bytes data, bool file) {
    if (state != Chat || !outgoing.isEmpty() || data.size() > (file ? Limit : 16384) ||
        data.isEmpty())
        return false;
    outgoing = encode<quint32>(data.size()) + char(file) + data;
    offset = 0;
    lastProgress = clock.elapsed();
    return true;
}
void Session::pump() {
    if (outgoing.isEmpty())
        return;
    auto now = clock.elapsed();
    // Only retransmit the oldest outstanding frame on a timeout.
    if (!pending.isEmpty() && now >= pending.first().retry) {
        auto &oldest = pending.first();
        transfer.loss();
        oldest.retried = true;
        oldest.retry = now + transfer.rto;
        send(oldest.packet);
        return;
    }
    while (offset < outgoing.size() && pending.size() < transfer.sendWindow &&
           (pending.isEmpty() || nextSend - pending.firstKey() < Window)) {
        auto id = nextSend++;
        auto frame = packet('D', encode(id) + outgoing.mid(offset, Chunk));
        pending.insert(id, {frame, now + transfer.rto, now});
        send(frame);
        offset += Chunk;
    }
}
void Session::process(const Bytes &b) {
    auto decoded = crypto::open(rx, b);
    if (!decoded)
        return;
    auto &p = *decoded;
    char kind = b[3];
    if (kind == 'X') {
        stop("Peer left.");
        return;
    }
    if (kind == 'R') {
        auto id = get<quint64>(b, 4);
        if (id <= lastPing)
            return;
        lastPing = id;
        deadline = clock.elapsed() + 18000;
        if (state == Confirm) {
            state = Chat;
            flight.clear();
            send(packet('R'));
            emit connected();
        }
        return;
    }
    if (state != Chat || p.size() < 8)
        return;
    auto id = get<quint64>(p);
    if (kind == 'A' && pending.contains(id)) {
        const auto frame = pending.take(id);
        lastProgress = clock.elapsed();
        transfer.acknowledge(lastProgress - frame.sent, frame.retried);
        if (pending.isEmpty() && offset >= outgoing.size()) {
            wipe(outgoing);
            emit delivered();
        }
    }
    if (kind != 'D' || id >= nextReceive + Window)
        return;
    send(packet('A', p.left(8)));
    if (id < nextReceive)
        return;
    reorder.insert(id, p.mid(8));
    while (reorder.contains(nextReceive)) {
        incoming += reorder.take(nextReceive++);
        if (incoming.size() < 5)
            continue;
        auto len = get<quint32>(incoming);
        if (!len || (!incoming[4] && len > 16384) || len > Limit || incoming.size() > len + 5 ||
            quint8(incoming[4]) > 1)
            throw std::runtime_error("Bad length");
        if (incoming.size() == len + 5) {
            auto data = incoming.mid(5);
            if (incoming[4] && latest.accept(mediaRx, receivedMedia, data))
                emit mediaReady();
            else
                emit received(data, incoming[4] != 0);
            wipe(incoming);
        }
    }
}
void Session::stop(QString reason) {
    if (state == Closed)
        return;
    if (state == Chat)
        try {
            send(packet('X'));
        } catch (...) {
        }
    state = Closed;
    timer.stop();
    socket.close();
    identity.reset();
    kem.reset();
    OPENSSL_cleanse(tx.data, 32);
    OPENSSL_cleanse(rx.data, 32);
    OPENSSL_cleanse(mediaTx.data, 32);
    OPENSSL_cleanse(mediaRx.data, 32);
    latest.clear();
    wipe(outgoing);
    wipe(incoming);
    for (auto &p : reorder)
        wipe(p);
    reorder.clear();
    pending.clear();
    emit ended(reason);
}
