#include "media.h"
#include <QtEndian>
#include <QDebug>
#include <new>
#include <stdexcept>
#ifdef Q_OS_WIN
#include <qt_windows.h>
#else
#include <sys/mman.h>
#include <unistd.h>
#endif

namespace media {
namespace {
const Bytes Magic = "CB1-EPHEMERAL-01"; // no legacy suffix terminator
constexpr int Header = 16 + 8 + 4 + 4 + 16, Manifest = 12 + 64 + 16;
template<class T> Bytes be(T v) {
    v = qToBigEndian(v);
    return Bytes(reinterpret_cast<const char *>(&v), sizeof v);
}
Bytes nonce(quint64 id, quint32 index) { return be(id) + be(index); }
}

// Isolate the media key on a dedicated page so unlock never affects another key.
class Page {
    crypto::Secret *value = nullptr;
    size_t length = 0;
public:
    bool pinned = false;
    Page() {
#ifdef Q_OS_WIN
        SYSTEM_INFO info;
        GetSystemInfo(&info);
        length = info.dwPageSize;
        void *p = VirtualAlloc(nullptr, length, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
        if (!p) throw std::bad_alloc();
        pinned = VirtualLock(p, length) != 0;
#else
        long n = sysconf(_SC_PAGESIZE);
        if (n <= 0) throw std::bad_alloc();
        length = size_t(n);
        void *p = mmap(nullptr, length, PROT_READ | PROT_WRITE,
                       MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
        if (p == MAP_FAILED) throw std::bad_alloc();
        pinned = mlock(p, length) == 0;
#ifdef MADV_DONTDUMP
        if (madvise(p, length, MADV_DONTDUMP) != 0)
            qWarning("Media key dump exclusion unavailable");
#endif
#endif
        if (!pinned) qWarning("Media key page could not be locked");
        value = new(p) crypto::Secret;
    }
    Page(const Page &) = delete;
    crypto::Secret &get() { return *value; }
    ~Page() {
        std::destroy_at(value);
        OPENSSL_cleanse(value, length);
#ifdef Q_OS_WIN
        if (pinned) VirtualUnlock(value, length);
        VirtualFree(value, 0, MEM_RELEASE);
#else
        if (pinned) munlock(value, length);
        munmap(value, length);
#endif
    }
};

void Plain::clear() {
    if (!bytes.isEmpty()) OPENSSL_cleanse(bytes.data(), size_t(bytes.size()));
    bytes.clear();
}
bool Format::valid() const {
    if (count < 1 || (seconds != 0 && seconds != 10 && seconds != 30)) return false;
    switch (kind) {
    case Kind::Image: return count == 1 && !sound;
    case Kind::Clip: return count <= 180;
    case Kind::Sound: return count <= 1800 && sound;
    }
    return false;
}
bool Source::valid() const {
    return format.valid() && pixels.bytes.size() == format.pixels() * format.count &&
        samples.bytes.size() == (format.sound ? Audio * format.count : 0);
}

Bytes encode(const crypto::Secret &root, quint64 id, const Source &src) {
    if (!id || !src.valid()) throw std::invalid_argument("Invalid media format");
    auto f = src.format;
    Bytes header = Magic + be(id) + char(f.kind) + char(f.seconds) + char(f.sound) +
                   char(0) + be(quint32(f.count)) + crypto::random(16);
    Page key;
    crypto::derive(root, header, "CB1 ephemeral media v1", key.get());
    Bytes body;
    body.reserve(f.count * (f.stride() + 28));
    for (int i = 0; i < f.count; ++i) {
        Plain block;
        block.bytes.reserve(f.stride());
        if (f.pixels())
            block.bytes.append(src.pixels.bytes.constData() + i * f.pixels(), f.pixels());
        if (f.sound)
            block.bytes.append(src.samples.bytes.constData() + i * Audio, Audio);
        body += crypto::seal(key.get(), nonce(id, i + 1), block.bytes);
    }
    // Index zero authenticates the complete ordered ciphertext before any display.
    return header + crypto::seal(key.get(), nonce(id, 0), crypto::hash(body)) + body;
}

Item::Item() = default;
Item::~Item() { clear(); }
bool Item::locked() const { return key && key->pinned; }
bool Item::accept(const crypto::Secret &root, quint64 &last, const Bytes &wire) {
    if (wire.size() < Header + Manifest || wire.size() > MaxFile || !wire.startsWith(Magic))
        return false;
    auto id = qFromBigEndian<quint64>(wire.constData() + 16);
    auto count = qFromBigEndian<quint32>(wire.constData() + 28);
    if (id <= last || count > 1800 || quint8(wire[26]) > 1 || wire[27] != 0) return false;
    Format f{Kind(quint8(wire[24])), quint8(wire[25]), bool(wire[26]), int(count)};
    if (!f.valid() || wire.size() != Header + Manifest + f.count * (f.stride() + 28))
        return false;
    auto candidate = std::make_unique<Page>();
    crypto::derive(root, wire.left(Header), "CB1 ephemeral media v1", candidate->get());
    auto proof = wire.mid(Header, Manifest);
    if (!proof.startsWith(nonce(id, 0))) return false;
    auto digest = crypto::open(candidate->get(), proof);
    auto payload = wire.mid(Header + Manifest);
    if (!digest || *digest != crypto::hash(payload)) return false;
    for (int i = 0; i < f.count; ++i)
        if (payload.mid(i * (f.stride() + 28), 12) != nonce(id, i + 1)) return false;
    clear();
    last = id;
    key = std::move(candidate);
    body = std::move(payload);
    format = f;
    return true;
}

bool Item::begin() {
    if (!key || opened.isValid()) return false;
    opened.start();
    return true;
}
bool Item::expire(qint64 ms) {
    if (!key || !opened.isValid()) return false;
    if ((format.seconds && ms >= format.seconds * 1000) ||
        (format.kind != Kind::Image && ms >= format.count * 100)) {
        clear();
        return true;
    }
    return false;
}
bool Item::read(Plain &out) {
    out.clear();
    if (!key || !opened.isValid() || expire(opened.elapsed()) || next >= format.count)
        return false;
    int size = format.stride() + 28;
    auto plain = crypto::open(key->get(), body.mid(next * size, size));
    if (!plain || plain->size() != format.stride()) { clear(); return false; }
    out.bytes = std::move(*plain);
    ++next;
    return true;
}
void Item::clear() {
    key.reset();
    body.clear();
    next = 0;
    opened.invalidate();
    format = {};
}
} // namespace media
