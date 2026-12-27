#pragma once
#include "crypto.h"
#include <QElapsedTimer>
#include <memory>

namespace media {
using crypto::Bytes;
constexpr int Picture = 1024 * 768 * 3, Video = 320 * 180 * 3, Audio = 2400 * 2;
constexpr int MaxFile = 32 * 1024 * 1024;
enum class Kind : unsigned char { Image = 1, Clip, Sound };
struct Format {
    Kind kind;
    int seconds; // 0 means one opening, no additional time limit
    bool sound;
    int count;
    int pixels() const { return kind == Kind::Image ? Picture : kind == Kind::Clip ? Video : 0; }
    int stride() const { return pixels() + (sound ? Audio : 0); }
    bool valid() const;
};

// Plain buffers are single-owner. Never expose an implicitly shared copy to Qt.
struct Plain {
    Bytes bytes;
    Plain() = default;
    Plain(const Plain &) = delete;
    ~Plain() { clear(); }
    void clear();
};
struct Source {
    Plain pixels, samples;
    Format format{};
    bool valid() const;
    void clear() { pixels.clear(); samples.clear(); format = {}; }
};

Bytes encode(const crypto::Secret &root, quint64 id, const Source &source);
class Page;
class Item {
    std::unique_ptr<Page> key;
    Bytes body;
    Format format{};
    QElapsedTimer opened;
    int next = 0;
public:
    Item();
    ~Item();
    bool accept(const crypto::Secret &root, quint64 &last, const Bytes &wire);
    bool available() const { return bool(key); }
    bool locked() const;
    Format info() const { return format; }
    bool begin();
    bool expire(qint64 elapsedMs);
    bool read(Plain &output);
    void clear();
};
} // namespace media
