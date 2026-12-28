#include "session.h"
#include <QCoreApplication>
#include <iostream>

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    Session desktop;
    bool gotText=false, gotMedia=false, delivered=false;
    auto done=[&] { if(gotText && gotMedia && delivered) app.exit(0); };
    QObject::connect(&desktop,&Session::address,[&](QByteArray key){
        std::cout << key.constData() << std::endl;
    });
    QObject::connect(&desktop,&Session::received,[&](QByteArray data,bool file){
        if(file || data!=QByteArray("hello ☕").repeated(900)) qFatal("Text mismatch");
        gotText=true;
        done();
    });
    QObject::connect(&desktop,&Session::mediaReady,[&]{
        auto &item=desktop.latestMedia();
        media::Plain frame;
        if(!item.begin() || item.info().seconds!=30 || !item.read(frame) ||
           frame.bytes!=QByteArray(media::Audio,42)) qFatal("Media mismatch");
        gotMedia=true;
        media::Source response;
        response.format={media::Kind::Sound,10,true,3};
        response.samples.bytes=QByteArray(media::Audio*3,13);
        if(!desktop.sendMedia(response)) qFatal("Could not send audio");
        done();
    });
    QObject::connect(&desktop,&Session::delivered,[&]{
        if(gotMedia) delivered=true;
        done();
    });
    QObject::connect(&desktop,&Session::connected,[&]{
        if(!desktop.sendMessage("desktop ✓",false)) qFatal("Cannot send");
    });
    QObject::connect(&desktop,&Session::ended,[&](QString){app.exit(2);});
    desktop.start(true);
    std::string peer;
    if(!(std::cin>>peer) || !desktop.pair(QByteArray::fromStdString(peer))) return 3;
    QTimer::singleShot(15000,&app,[&]{app.exit(4);});
    return app.exec();
}
