#pragma once
#include "media.h"
#include <QElapsedTimer>
#include <QMap>
#include <QTimer>
#include <QUdpSocket>

QByteArray mappedAddress(const QByteArray &response, const QByteArray &request);
// Per-peer millisecond timers. No network or wall clock is required to test them.
struct TransferTiming {
    static constexpr int MaxWindow = 32;
    int sendWindow = 4, growth = 0;
    qint64 rto = 1000, smoothed = 0, deviation = 0;
    void loss();
    void acknowledge(qint64 elapsed, bool retried);
};

struct BindingTiming {
    static constexpr int Requests = 7;
    int attempts = 0;
    qint64 next = 0;
    bool due(qint64 now);
    bool expired(qint64 now) const { return attempts == Requests && now >= next; }
};

class Session : public QObject {
    Q_OBJECT
  public:
    static constexpr int Limit = 32 * 1024 * 1024 + 13;
    void start(bool local, QHostAddress lan = {});
    bool pair(QByteArray code);
    bool sendMessage(QByteArray data, bool file);
    bool sendMedia(const media::Source &source);
    media::Item &latestMedia() { return latest; }
    void stop(QString reason = "Session ended");
  signals:
    void address(QByteArray code);
    void connected();
    void received(QByteArray data, bool file);
    void mediaReady();
    void delivered();
    void ended(QString reason);

  private:
    friend struct SessionAudit;
    using Bytes = QByteArray;
    enum State { Discovery, Waiting, Handshake, Confirm, Chat, Closed } state = Discovery;
    QUdpSocket socket;
    QTimer timer;
    QElapsedTimer clock;
    QHostAddress host, lanAddress;
    int lanPrefix = -1;
    quint16 port = 3478;
    bool localOnly = false, first = false;
    Bytes stun, mine, peer, context, flight, pieces[12];
    crypto::Key identity{nullptr, EVP_PKEY_free}, kem{nullptr, EVP_PKEY_free};
    crypto::Secret tx, rx, mediaTx, mediaRx;
    quint64 sentMedia = 0, receivedMedia = 0;
    media::Item latest;
    qint64 deadline = 0, nextRetry = 0, nextPing = 0, lastProgress = 0;
    quint64 counter = 0, lastPing = 0, nextSend = 1, nextReceive = 1;
    BindingTiming binding;
    TransferTiming transfer;
    struct Pending {
        Bytes packet;
        qint64 retry, sent = -1;
        bool retried = false;
    };
    QMap<quint64, Pending> pending;
    QMap<quint64, Bytes> reorder;
    Bytes outgoing, incoming;
    int offset = 0;
    void send(const Bytes &);
    void publish(Bytes endpoint);
    void tick();
    void tickAt(qint64 now);
    void read();
    void handshake(Bytes);
    void prepareFlight(const Bytes &);
    void process(const Bytes &);
    void pump();
    Bytes packet(char kind, const Bytes &payload = {});
};
