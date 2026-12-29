#include <QCoreApplication>
#include <QCryptographicHash>
#include <cerrno>
#include <QDirIterator>
#include <QFile>
#include <QMap>
#include <QProcess>
#include <QRegularExpression>
#include <QTemporaryDir>
#include <sys/inotify.h>
#include <unistd.h>

static void run(QProcess &child, const QString &program, const QStringList &args, int timeout) {
    child.start(program, args);
    if (!child.waitForFinished(timeout) || child.exitStatus() != QProcess::NormalExit || child.exitCode())
        qFatal("Failed: %s", qPrintable(program));
}

static void trace(const QString &driver) {
    QProcess child;
    child.setProcessChannelMode(QProcess::ForwardedOutputChannel);
    run(child, "strace", {"-f", "-qq", "-s", "1", "-e", "trace=sendmsg,sendto,connect,sendmmsg",
                          "--", driver}, 30000);
    int count = 0;
    for (const auto &line : child.readAllStandardError().split('\n')) {
        if (!line.contains("AF_INET")) continue;
        if (line.count("AF_INET") != 1 || !line.contains("inet_addr(\"127.0.0.1\")"))
            qFatal("Unexpected or ambiguous IP destination");
        if (line.contains("sendmsg(") || line.contains("sendto(")) ++count;
    }
    if (!count) qFatal("No IP sends observed");
    qInfo("%d explicit IPv4 sends to 127.0.0.1", count);
}

static QMap<QString, QByteArray> snapshot(const QString &root, int watch = -1) {
    QMap<QString, QByteArray> hashes;
    QDirIterator entries(root, QDir::AllEntries | QDir::Hidden | QDir::NoDotAndDotDot,
                         QDirIterator::Subdirectories);
    auto addWatch = [&](const QString &directory) {
        if (watch >= 0 && inotify_add_watch(watch, QFile::encodeName(directory),
                                           IN_CREATE | IN_MOVED_TO | IN_MODIFY) < 0)
            qFatal("inotify_add_watch failed");
    };
    addWatch(root);
    while (entries.hasNext()) {
        auto path = entries.next();
        if (entries.fileInfo().isDir()) {
            addWatch(path);
        } else if (entries.fileInfo().isFile()) {
            QFile file(path);
            QCryptographicHash hash(QCryptographicHash::Sha256);
            if (!file.open(QIODevice::ReadOnly) || !hash.addData(&file)) qFatal("Snapshot failed");
            hashes.insert(path, hash.result());
        }
    }
    return hashes;
}

static void viewer(const QString &driver) {
    QTemporaryDir folder;
    if (!folder.isValid()) qFatal("Cannot create fixture directory");
    QProcess child;
    child.setWorkingDirectory(folder.path());
    child.setProcessChannelMode(QProcess::ForwardedChannels);
    auto fixture = [&](QString name, QStringList args) {
        run(child, "ffmpeg", QStringList{"-v", "error", "-nostdin"} + args +
            QStringList{"-metadata", "title=TEST-PRIVATE-METADATA", "-threads", "1", name}, 20000);
    };
    fixture("photo.png", {"-f", "lavfi", "-i", "color=blue:s=128x72", "-frames:v", "1"});
    QStringList sound{"-f", "lavfi", "-i", "anullsrc=r=24000:cl=mono"};
    fixture("sound.wav", sound + QStringList{"-t", "0.4"});
    fixture("long.wav", sound + QStringList{"-t", "181"});
    fixture("clip.mp4", QStringList{"-f", "lavfi", "-i", "testsrc2=size=128x72:rate=10"} +
            sound + QStringList{"-t", "0.4", "-c:v", "mpeg4", "-c:a", "aac"});
    QFile bad(folder.filePath("bad.png")), large(folder.filePath("large.wav"));
    if (!bad.open(QIODevice::WriteOnly) || bad.write("not a picture") != 13 ||
        !large.open(QIODevice::WriteOnly) || !large.resize(32 * 1024 * 1024 + 1))
        qFatal("Cannot write invalid fixtures");
    bad.close();
    large.close();
    QFile audio(folder.filePath("sound.wav"));
    if (!audio.open(QIODevice::ReadOnly) || !audio.readAll().contains("TEST-PRIVATE-METADATA"))
        qFatal("Missing test metadata");
    auto env = QProcessEnvironment::systemEnvironment();
    for (const auto *name : {"TMPDIR", "HOME", "XDG_CACHE_HOME", "XDG_RUNTIME_DIR",
                             "XDG_CONFIG_HOME", "XDG_DATA_HOME"})
        env.insert(name, folder.path());
    env.insert("QT_QPA_PLATFORM", "offscreen");
    env.insert("SDL_AUDIODRIVER", "dummy");
    child.setProcessEnvironment(env);
    run(child, driver, {"--baseline"}, 10000);
    int fd = inotify_init1(IN_NONBLOCK | IN_CLOEXEC);
    if (fd < 0) qFatal("inotify_init1 failed");
    auto before = snapshot(folder.path(), fd);
    run(child, driver, {}, 60000);
    char events[65536];
    auto result = read(fd, events, sizeof events);
    if (result >= 0 || errno != EAGAIN) qFatal("Unexpected file activity or watch failure");
    close(fd);
    if (before != snapshot(folder.path())) qFatal("Persistent file changes during playback");
    qInfo("No persistent files added or changed in monitored directories");
}

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    if (argc != 3) qFatal("Usage: harness trace|viewer driver");
    auto driver = QFileInfo(argv[2]).canonicalFilePath();
    if (driver.isEmpty()) qFatal("Missing driver");
    if (QByteArray(argv[1]) == "trace") trace(driver);
    else if (QByteArray(argv[1]) == "viewer") viewer(driver);
    else qFatal("Unknown check");
}
