#include "playback.h"
#include <QCoreApplication>
#include <QtEndian>
#include <QDebug>
using namespace media;
#define CHECK(x) do { if (!(x)) qFatal("Failed: %s", #x); } while (false)

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    CHECK(captureResult(false, true, 0x11) == Capture::Failed);
    CHECK(captureResult(true, false, 0x11) == Capture::Failed);
    CHECK(captureResult(true, true, 1) == Capture::Failed);
    CHECK(captureResult(true, true, 0x11) == Capture::Requested);
    CHECK(protectionNote(Capture::Failed).contains("failed"));
    CHECK(protectionNote(Capture::Unavailable).contains("No capture"));

    crypto::Secret root, other;
    other.data[0] = 1;
    Source s;
    s.format = {Kind::Clip, 10, true, 2};
    s.pixels.bytes = Bytes(Video, 'A') + Bytes(Video, 'B');
    s.samples.bytes = Bytes(Audio, 'C') + Bytes(Audio, 'D');
    auto first = encode(root, 1, s);
    auto second = encode(root, 2, s);
    constexpr int header = 48, body = header + 92, stride = Video + Audio + 28;
    CHECK(first.size() == body + 2 * stride);
    CHECK(!first.contains(Bytes(128, 'A')));
    CHECK(first.mid(header, 12) != second.mid(header, 12));
    CHECK(first.mid(body, 12) != first.mid(body + stride, 12));
    CHECK(first.mid(body, 12) != first.mid(header, 12));
    crypto::Secret a, b;
    crypto::derive(root, first.left(header), "CB1 ephemeral media v1", a);
    crypto::derive(root, second.left(header), "CB1 ephemeral media v1", b);
    CHECK(CRYPTO_memcmp(a.data, b.data, 32) != 0);
    CHECK(!crypto::open(b, first.mid(body, stride)));
    CHECK(crypto::open(a, first.mid(body, stride)).has_value());

    Item item;
    quint64 last = 0;
    CHECK(!item.accept(other, last, first));
    for (int i : {0, 23, 24, 25, 26, 27, 31, 32, header, header + 12, body - 1,
                  body, body + 12, body + stride, body + 2 * stride - 1}) {
        auto changed = first;
        changed[i] ^= 1;
        CHECK(!item.accept(root, last, changed));
    }
    auto reordered = first.left(body) + first.right(stride) + first.mid(body, stride);
    CHECK(!item.accept(root, last, reordered));
    CHECK(!item.accept(root, last, first.left(first.size() - 1)));
    CHECK(!item.accept(root, last, first + "x"));
    CHECK(!item.accept(root, last, Bytes(MaxFile + 1, 0)));
    CHECK(!item.accept(root, last, Bytes("png\0old", 7)));
    CHECK(!last && !item.available());
    CHECK(item.accept(root, last, first));
    Plain out;
    CHECK(!item.read(out));
    CHECK(item.begin() && !item.begin());
    CHECK(item.read(out) && out.bytes == Bytes(Video, 'A') + Bytes(Audio, 'C'));
    CHECK(item.read(out) && out.bytes == Bytes(Video, 'B') + Bytes(Audio, 'D'));
    CHECK(!item.read(out) && out.bytes.isEmpty());
    CHECK(item.expire(200) && !item.available());
    CHECK(!item.accept(root, last, first));
    CHECK(item.accept(root, last, second));
    item.clear();
    CHECK(!item.begin() && !item.locked());
    s.clear();
    CHECK(s.pixels.bytes.isEmpty() && s.samples.bytes.isEmpty());

    s.format = {Kind::Image, 10, false, 1};
    s.pixels.bytes = Bytes(Picture, 21);
    CHECK(item.accept(root, last, encode(root, 3, s)));
    CHECK(!item.expire(10000)); // first open starts the deadline
    CHECK(item.begin() && !item.expire(9999) && item.expire(10000));
    CHECK(!item.available() && !item.read(out));
    s.format.seconds = 0;
    CHECK(item.accept(root, last, encode(root, 4, s)));
    CHECK(item.begin() && !item.expire(60000));
    item.clear();
    CHECK(!item.read(out));
    s.format = {Kind::Sound, 0, true, 1801};
    CHECK(!s.format.valid());
    s.format = {Kind::Clip, 0, true, 181};
    CHECK(!s.format.valid());
    s.format = {Kind::Image, 5, false, 1};
    CHECK(!s.format.valid());
    s.format = {Kind::Image, 0, false, 1};
    s.pixels.bytes.chop(1);
    CHECK(!s.valid());
    qInfo() << "Media authentication, replay, lifecycle, limits and capture results passed";
}
