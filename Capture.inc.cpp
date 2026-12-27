// Included only in the release smoke test, inside main().
    Session other;
    QByteArray remote;
    QObject::connect(&other, &Session::address, [&](QByteArray key){ remote = key; });
    other.start(true);
#ifdef Q_OS_WIN
    const QString platform = "Windows";
#else
    const QString platform = "Linux";
#endif
    auto capture = [&](QString name) {
        QString path = "dist/" + platform + "-" + name + ".png";
        if (!window.grab().save(path)) qFatal("Screenshot failed");
        QFile image(path);
        if (!image.open(QIODevice::ReadOnly)) qFatal("Cannot read screenshot");
        auto bytes = image.readAll().toBase64();
        for (int i=0; i<bytes.size(); i+=1024)
            qInfo("PNG-%s-%d:%s",qPrintable(name),i,bytes.mid(i,1024).constData());
    };
    QObject::connect(&other, &Session::received, [&](QByteArray, bool){
        other.sendMessage("Loud and clear. Sending the field recording now.", false);
    });
    bool sent = false;
    QObject::connect(&other, &Session::delivered, [&]{
        if (sent) return;
        sent = true;
        media::Source sound;
        sound.format = {media::Kind::Sound, 0, true, 10};
        sound.samples.bytes = QByteArray(10 * media::Audio, 0);
        if (!other.sendMedia(sound)) qFatal("Cannot send private media");
    });
    QObject::connect(&session, &Session::connected, [&]{
        input->setText("Can you hear me from the other side?");
        send->click();
    });
    QObject::connect(&session, &Session::mediaReady, [&]{
        QTimer::singleShot(300,&app,[&]{
            capture("chat");
            leave->click();
            if(!pages->isHidden()) qFatal("Session still active");
            app.quit();
        });
    });
    QTimer::singleShot(300,&app,[&]{
        peer->setText(remote);
        capture("pairing");
        if(!other.pair(mine->text().toLatin1())) qFatal("Cannot pair");
        pair->click();
    });
    QTimer::singleShot(12000,&app,[]{qFatal("GUI test timed out");});
    return app.exec();

