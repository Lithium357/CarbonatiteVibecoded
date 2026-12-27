#include "playback.h"
#include <QApplication>
#include <QEventLoop>
#include <QFileInfo>
#include <QDebug>
using namespace media;
#define CHECK(x) do { if (!(x)) qFatal("Failed: %s", #x); } while (false)

int main(int argc, char **argv) {
    QApplication app(argc, argv);
    CHECK(app.platformName() == "offscreen");
    Importer importer;
    Item item;
    QWidget host;
    Viewer viewer(&host, item);
    crypto::Secret root;
    quint64 last = 0;
    if (app.arguments().contains("--baseline")) {
        // Initialize the same Qt font and window stack without media.
        viewer.show();
        app.processEvents();
        viewer.hide();
        return 0;
    }
    auto run = [&](QString name, bool valid, Kind kind) {
        bool complete = false;
        QEventLoop loop;
        importer.start(name, 10, [&](const Source &s, QString error) {
            if (valid && !error.isEmpty()) qWarning() << name << error;
            CHECK(valid == error.isEmpty());
            if (valid) {
                CHECK(s.valid() && s.format.kind == kind);
                CHECK(!s.pixels.bytes.contains("TEST-PRIVATE-METADATA"));
                CHECK(!s.samples.bytes.contains("TEST-PRIVATE-METADATA"));
                if (kind == Kind::Clip) CHECK(s.format.sound && s.format.count == 4);
                auto wire = encode(root, last + 1, s);
                CHECK(item.accept(root, last, wire));
            }
            complete = true;
            loop.quit();
        });
        if (!complete) loop.exec();
        if (!valid) return;
        CHECK(viewer.play() && viewer.hasFrame());
        CHECK(!viewer.play());
        if (kind == Kind::Image) {
            viewer.reject();
        } else {
            QTimer::singleShot(850, &loop, &QEventLoop::quit);
            loop.exec();
        }
        CHECK(!viewer.hasFrame() && !item.available() && !viewer.isVisible());
    };
    run("photo.png", true, Kind::Image);
    run("sound.wav", true, Kind::Sound);
    run("clip.mp4", true, Kind::Clip);
    run("bad.png", false, Kind::Image);
    run("large.wav", false, Kind::Sound);
    run("long.wav", false, Kind::Sound);
    qInfo() << "Sender conversion and internal playback passed";
}
