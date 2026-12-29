#include "playback.h"
#include <QFileInfo>
#include <QHideEvent>
#include <QLabel>
#include <QOperatingSystemVersion>
#include <QPainter>
#include <QPushButton>
#include <QStandardPaths>
#include <QVBoxLayout>
#ifdef Q_OS_ANDROID
#include "android/platform.h"
#else
#define SDL_MAIN_HANDLED
#include <SDL.h>
#endif
#ifdef Q_OS_LINUX
#include <sys/prctl.h>
#include <sys/resource.h>
#include <unistd.h>
#endif
#ifdef Q_OS_WIN
#include <qt_windows.h>
#endif

namespace media {
Capture captureResult(bool applied, bool queried, quint32 flags) {
    return applied && queried && flags == 0x11 ? Capture::Requested : Capture::Failed;
}
Capture protect(QWidget &window) {
#ifdef Q_OS_ANDROID
    Q_UNUSED(window);
    return mobile::secureWindow() ? Capture::Requested : Capture::Failed;
#elif defined(Q_OS_WIN)
    if (!window.isWindow() || QOperatingSystemVersion::current() <
            QOperatingSystemVersion(QOperatingSystemVersion::Windows, 10, 0, 19041))
        return Capture::Unavailable;
    const auto handle = reinterpret_cast<HWND>(window.winId());
    constexpr DWORD exclude = 0x11; // WDA_EXCLUDEFROMCAPTURE, Windows 10 2004+
    DWORD actual = 0;
    bool applied = SetWindowDisplayAffinity(handle, exclude);
    bool queried = applied && GetWindowDisplayAffinity(handle, &actual);
    return captureResult(applied, queried, actual);
#else
    Q_UNUSED(window);
    return Capture::Unavailable;
#endif
}
QString protectionNote(Capture state) {
    switch (state) {
    case Capture::Requested: return "Screen exclusion requested. Capture is still possible.";
    case Capture::Failed: return "Capture exclusion failed. Screen capture is possible.";
    default: return "No capture exclusion on this platform.";
    }
}

Importer::Importer() {
#if defined(Q_OS_UNIX) && QT_VERSION >= QT_VERSION_CHECK(6, 6, 0)
    decoder.setUnixProcessParameters(QProcess::UnixProcessFlag::CloseFileDescriptors);
#endif
#ifdef Q_OS_LINUX
    decoder.setChildProcessModifier([] {
        // Only in the decoder child, before exec. Keep output on the pipe.
        const rlimit noFiles{0, 0}, cpu{20, 20}, addressSpace{1536ULL << 20, 1536ULL << 20};
        if (prctl(PR_SET_NO_NEW_PRIVS, 1, 0, 0, 0) ||
            setrlimit(RLIMIT_CORE, &noFiles) || setrlimit(RLIMIT_FSIZE, &noFiles) ||
            setrlimit(RLIMIT_CPU, &cpu) || setrlimit(RLIMIT_AS, &addressSpace))
            _exit(126);
    });
#endif
    watchdog.setSingleShot(true);
    connect(&watchdog, &QTimer::timeout, this, [this] { finish("Conversion timed out."); });
    connect(&decoder, &QProcess::readyReadStandardOutput, this, &Importer::drain);
    connect(&decoder, &QProcess::finished, this, &Importer::finished);
    connect(&decoder, &QProcess::errorOccurred, this, [this](auto error) {
        if (error == QProcess::FailedToStart)
            finish("Cannot start FFmpeg. Install FFmpeg 7 or later to send media.");
    });
}
Importer::~Importer() { cancel(); }
void Importer::cancel() {
    active = false;
    callback = {};
    watchdog.stop();
    if (decoder.state() != QProcess::NotRunning) {
        decoder.kill();
        decoder.waitForFinished(1500);
    }
    path.clear();
    source.clear();
}
void Importer::finish(const QString &error) {
    if (!active) return;
    active = false;
    auto done = std::move(callback);
    watchdog.stop();
    if (decoder.state() != QProcess::NotRunning) decoder.kill();
    done(source, error);
    source.clear();
    path.clear();
}
void Importer::start(QString file, int seconds,
                     std::function<void(const Source &, QString)> done) {
    cancel();
    active = true;
    callback = std::move(done);
#ifdef Q_OS_ANDROID
    source.format = {Kind::Image, seconds, false, 1};
    if (!source.format.valid() || !mobile::readPhoto(file, source))
        return finish("Choose a readable photo up to 32 MiB.");
    return finish({});
#endif
    QFileInfo info(file);
    if (!info.isFile() || !info.isReadable() || info.size() <= 0 || info.size() > MaxFile)
        return finish("Choose a readable local file up to 32 MiB.");
    path = info.absoluteFilePath();
    const auto ext = info.suffix().toLower();
    if (ext == "png" || ext == "jpg" || ext == "jpeg") {
        demuxer = ext == "png" ? "png_pipe" : "jpeg_pipe";
        source.format = {Kind::Image, seconds, false, 1};
    } else if (ext == "mp4" || ext == "mov" || ext == "webm") {
        demuxer = ext == "webm" ? "matroska" : "mov";
        source.format = {Kind::Clip, seconds, false, 1};
    } else if (ext == "mp3" || ext == "wav" || ext == "flac" || ext == "ogg") {
        demuxer = ext;
        source.format = {Kind::Sound, seconds, true, 1};
    } else {
        return finish("Unsupported media type.");
    }
    if (!source.format.valid()) return finish("Invalid viewing policy.");
    audioPass = source.format.kind == Kind::Sound;
    watchdog.start(30000);
    launch();
}

void Importer::launch() {
    // Resolve the executable independently of the selected source directory.
    auto program = QStandardPaths::findExecutable("ffmpeg");
    if (program.isEmpty()) return finish("Sending requires FFmpeg 7+ on PATH.");
    QStringList args{"-nostdin", "-v", "error", "-xerror", "-max_alloc", "67108864",
                     "-filter_threads", "1", "-threads", "1", "-protocol_whitelist", "fd",
                     "-f", demuxer};
    if (!audioPass) args << "-max_pixels" << "16777216";
    args << "-i" << "fd:" << "-map_metadata" << "-1" << "-sn" << "-dn";
    auto &f = source.format;
    if (audioPass) {
        limit = (f.kind == Kind::Sound ? 1800 : 180) * Audio;
        args << "-map" << "0:a:0" << "-vn" << "-ar" << "24000" << "-ac" << "1"
             << "-f" << "s16le";
    } else {
        bool image = f.kind == Kind::Image;
        limit = image ? Picture : 180 * Video;
        QString size = image ? "1024:768" : "320:180";
        auto filter = (image ? QString() : QString("fps=10,")) +
            "scale=" + size + ":force_original_aspect_ratio=decrease,pad=" + size +
            ":(ow-iw)/2:(oh-ih)/2:black,setsar=1";
        args << "-map" << "0:v:0" << "-an" << "-vf" << filter << "-threads" << "1"
             << "-pix_fmt" << "rgb24" << "-f" << "rawvideo";
    }
    args << "pipe:1";
    auto env = QProcessEnvironment::systemEnvironment();
    env.remove("FFREPORT");
    env.insert("OPENBLAS_NUM_THREADS", "1");
    decoder.setProcessEnvironment(env);
    decoder.setStandardInputFile(path);
    decoder.setStandardErrorFile(QProcess::nullDevice());
    used = 0;
    auto &out = audioPass ? source.samples.bytes : source.pixels.bytes;
    out.reserve(limit + 1);
    decoder.start(program, args, QIODevice::ReadOnly);
}
void Importer::drain() {
    if (!active) return;
    auto &out = audioPass ? source.samples.bytes : source.pixels.bytes;
    while (decoder.bytesAvailable() > 0) {
        int take = int(qMin<qint64>(decoder.bytesAvailable(), limit + 1 - used));
        out.resize(used + take);
        auto n = decoder.read(out.data() + used, take);
        if (n <= 0) return finish("Conversion failed.");
        used += int(n);
        out.resize(used);
        if (used > limit) return finish("Too long. Use video up to 18 s or audio up to 3 min.");
    }
}
void Importer::finished(int code, QProcess::ExitStatus status) {
    drain();
    if (!active) return;
    auto &f = source.format;
    // A clip without an audio stream is still playable as silent video.
    const bool silent = audioPass && f.kind == Kind::Clip && !used;
    if (status != QProcess::NormalExit || (!silent && (code || !used)))
        return finish("Cannot decode this file. Check its format and FFmpeg version.");
    if (!audioPass) {
        if (used % f.pixels()) return finish("Incomplete picture.");
        f.count = used / f.pixels();
        if (f.kind == Kind::Clip) {
            audioPass = true;
            launch();
            return;
        }
    } else if (!silent) {
        if (used % 2) return finish("Incomplete sound.");
        f.sound = true;
        if (f.kind == Kind::Sound) f.count = (used + Audio - 1) / Audio;
        int want = f.count * Audio;
        auto &bytes = source.samples.bytes;
        if (used > want) {
            OPENSSL_cleanse(bytes.data() + want, used - want);
            bytes.truncate(want);
        } else if (used < want) {
            bytes.append(want - used, char(0));
        }
    }
    finish(source.valid() ? QString() : QString("Invalid media size."));
}

Viewer::Viewer(QWidget *parent, Item &value) : QDialog(parent), item(value) {
    setWindowTitle("Private media");
    setWindowModality(Qt::WindowModal);
    resize(740, 560);
    setAcceptDrops(false);
    setContextMenuPolicy(Qt::NoContextMenu);
    auto layout = new QVBoxLayout(this);
    layout->addStretch();
    notice = new QLabel;
    notice->setWordWrap(true);
    layout->addWidget(notice);
    auto close = new QPushButton("Close and forget");
    layout->addWidget(close);
    connect(close, &QPushButton::clicked, this, &QDialog::reject);
    connect(&timer, &QTimer::timeout, this, &Viewer::advance);
}
Viewer::~Viewer() { reset(); }
void Viewer::reset(bool discard) {
    timer.stop();
    elapsed.invalidate();
    index = 0;
    frame.clear();
    if (discard) item.clear();
    if (device) {
#ifdef Q_OS_ANDROID
        AAudioStream_requestStop(device);
        AAudioStream_close(device);
        device = nullptr;
#else
        SDL_ClearQueuedAudio(device);
        SDL_CloseAudioDevice(device);
        device = 0;
        SDL_QuitSubSystem(SDL_INIT_AUDIO);
#endif
    }
    hide();
}
void Viewer::hideEvent(QHideEvent *event) {
    if (elapsed.isValid()) reset();
    QDialog::hideEvent(event);
}
void Viewer::changeEvent(QEvent *event) {
    QDialog::changeEvent(event);
    if (event->type() == QEvent::WindowStateChange && isMinimized() && elapsed.isValid())
        reset();
}
bool Viewer::play() {
    if (!item.begin()) return false;
    auto f = item.info();
#ifdef Q_OS_ANDROID
    AAudioStreamBuilder *builder = nullptr;
    if (f.sound && AAudio_createStreamBuilder(&builder) == AAUDIO_OK) {
        AAudioStreamBuilder_setFormat(builder, AAUDIO_FORMAT_PCM_I16);
        AAudioStreamBuilder_setSampleRate(builder, 24000);
        AAudioStreamBuilder_setChannelCount(builder, 1);
        if (AAudioStreamBuilder_openStream(builder, &device) == AAUDIO_OK &&
            AAudioStream_requestStart(device) != AAUDIO_OK) {
            AAudioStream_close(device);
            device = nullptr;
        }
        AAudioStreamBuilder_delete(builder);
    }
#else
    if (f.sound && SDL_InitSubSystem(SDL_INIT_AUDIO) == 0) {
        SDL_AudioSpec spec{};
        spec.freq = 24000;
        spec.format = AUDIO_S16LSB;
        spec.channels = 1;
        spec.samples = 512;
        const auto driver = SDL_GetCurrentAudioDriver();
        if (driver && QByteArray(driver) != "disk")
            device = SDL_OpenAudioDevice(nullptr, 0, &spec, nullptr, 0);
        if (device) SDL_PauseAudioDevice(device, 0);
        else SDL_QuitSubSystem(SDL_INIT_AUDIO);
    }
#endif
    if (!device && f.kind == Kind::Sound) { reset(); return false; }
    QString note = protectionNote(protect(*this));
    if (f.sound && !device) note += " Audio unavailable.";
    if (!item.locked()) note += " Key page lock unavailable.";
    notice->setText(note);
    elapsed.start();
    show();
    timer.start(20);
    advance();
    return elapsed.isValid();
}
void Viewer::advance() {
    if (!elapsed.isValid()) return;
    auto ms = elapsed.elapsed();
    if (!item.available() || item.expire(ms)) return reset();
    auto f = item.info();
    if (index >= f.count || ms < index * 100) return;
    try {
        if (!item.read(frame)) return reset();
    } catch (...) { return reset(); }
    if (device) {
        const auto pcm = frame.bytes.constData() + f.pixels();
#ifdef Q_OS_ANDROID
        if (AAudioStream_write(device, pcm, Audio / 2, 100000000) != Audio / 2) return reset();
#else
        if (SDL_GetQueuedAudioSize(device) > 2 * Audio ||
            SDL_QueueAudio(device, pcm, Audio) != 0) return reset();
#endif
        OPENSSL_cleanse(frame.bytes.data() + f.pixels(), Audio);
    }
    ++index;
    update();
}
void Viewer::paintEvent(QPaintEvent *) {
    QPainter painter(this);
    painter.fillRect(rect(), QColor("#111a1e"));
    auto f = item.info();
    if (!item.available() || frame.bytes.isEmpty()) return;
    QRect canvas = rect().adjusted(12, 12, -12, -118);
    if (f.kind == Kind::Sound) {
        painter.setPen(Qt::white);
        painter.drawText(canvas, Qt::AlignCenter, QString("Audio   %1 / %2 s")
                         .arg(index / 10.0, 0, 'f', 1).arg(f.count / 10.0, 0, 'f', 1));
        return;
    }
    int w = f.kind == Kind::Image ? 1024 : 320;
    int h = f.kind == Kind::Image ? 768 : 180;
    QImage raw(reinterpret_cast<const uchar *>(frame.bytes.constData()), w, h, w * 3,
               QImage::Format_RGB888);
    auto size = raw.size().scaled(canvas.size(), Qt::KeepAspectRatio);
    QRect target(QPoint(), size);
    target.moveCenter(canvas.center());
    painter.drawImage(target, raw);
}
} // namespace media
