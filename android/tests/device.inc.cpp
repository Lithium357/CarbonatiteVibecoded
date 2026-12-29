// Compiled into the dedicated emulator build only.
    Session remote;
    bool acknowledged = false;
    QObject::connect(&remote, &Session::address, [&](QByteArray key) {
        if (!remote.pair(mine->text().toLatin1())) qFatal("Peer pairing failed");
        peer->setText(key);
        pair->click();
    });
    QObject::connect(&remote, &Session::connected, [&] {
        if (!remote.sendMessage("From test peer", false)) qFatal("Peer send failed");
    });
    QObject::connect(&session, &Session::received, [&](QByteArray data, bool file) {
        if (file || data != "From test peer" || !history->toPlainText().contains("From test peer") ||
            !mobile::secureWindow()) qFatal("Receive or secure window check failed");
        input->setText("From Android ✓");
        send->click();
    });
    QObject::connect(&remote, &Session::received, [&](QByteArray data, bool file) {
        if (file || data != "From Android ✓") qFatal("Message mismatch");
        acknowledged = true;
    });
    QObject::connect(&session, &Session::delivered, [&] {
        if (!acknowledged || !send->isEnabled()) qFatal("Delivery failed");
        remote.stop();
    });
    QObject::connect(&session, &Session::ended, [&] {
        if (!acknowledged || !pages->isHidden() || !history->toPlainText().isEmpty() ||
            !input->text().isEmpty()) qFatal("Cleanup failed");
        qInfo("CB1_DEVICE_PASS");
        app.quit();
    });
    QTimer::singleShot(30000, [] { qFatal("Android test timeout"); });
    QTimer::singleShot(0, [&] {
        session.start(true);
        remote.start(true);
    });
