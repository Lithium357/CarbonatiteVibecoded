#pragma once
#include "media.h"
#include <QDialog>
#include <QProcess>
#include <QTimer>
#include <functional>

#ifdef Q_OS_ANDROID
#include <aaudio/AAudio.h>
#endif
class QLabel;
namespace media {
enum class Capture { Unavailable, Failed, Requested };
Capture captureResult(bool applied, bool queried, quint32 flags);
Capture protect(QWidget &window);
QString protectionNote(Capture state);

// Sender-only conversion. Only raw pixels and mono samples enter CB1.
class Importer : public QObject {
    QProcess decoder;
    QTimer watchdog;
    QString path, demuxer;
    Source source;
    bool audioPass = false, active = false;
    int used = 0, limit = 0;
    std::function<void(const Source &, QString)> callback;
    void launch();
    void drain();
    void finished(int code, QProcess::ExitStatus status);
    void finish(const QString &error);
public:
    Importer();
    ~Importer() override;
    void start(QString file, int seconds, std::function<void(const Source &, QString)> done);
    void cancel();
};

class Viewer : public QDialog {
    Item &item;
    Plain frame;
    QElapsedTimer elapsed;
    QTimer timer;
    QLabel *notice;
#ifdef Q_OS_ANDROID
    AAudioStream *device = nullptr;
#else
    quint32 device = 0;
#endif
    int index = 0;
    void advance();
    void paintEvent(QPaintEvent *) override;
    void hideEvent(QHideEvent *) override;
    void changeEvent(QEvent *) override;
public:
    Viewer(QWidget *parent, Item &item);
    ~Viewer() override;
    bool play();
    void reset(bool discard = true);
    bool hasFrame() const { return !frame.bytes.isEmpty(); }
};
} // namespace media
