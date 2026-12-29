#include "session.h"
#include <QApplication>
#include <QClipboard>
#include <QFileDialog>
#include <QFileInfo>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include "playback.h"
#include <QComboBox>
#include <QNetworkInterface>
#ifdef Q_OS_LINUX
#include <sys/resource.h>
#endif
#include <QStackedWidget>
#include <QVBoxLayout>

// Run two copies with --local to pair on one machine, without DNS or STUN.
static int chatWindow(QApplication &app, bool useArgs);

int main(int argc, char **argv) {
#ifdef Q_OS_LINUX
    // Only lower this process's core limit. Piped crash handlers may ignore it.
    const rlimit noCore{0, 0};
    if (setrlimit(RLIMIT_CORE, &noCore) != 0)
        qWarning("Could not disable core files");
#endif
    QApplication app(argc, argv);
    int result = chatWindow(app, true);
    while (result == 42) result = chatWindow(app, false);
    return result;
}

static int chatWindow(QApplication &app, bool useArgs) {
    bool local = useArgs && app.arguments().contains("--local");
    QHostAddress lan;
    QWidget window;
    window.setWindowTitle("Carbonatite");
    window.resize(640, 530);
    window.setStyleSheet(R"(
 QWidget {background:#111a1e;color:#ecf3f1;font-size:15px;}
 QLabel#title {font-size:30px;font-weight:700;}
 QLabel#status {color:#8ce1c2;}
 QLabel#hint {color:#abc0c7;}
 QLineEdit,QPlainTextEdit {background:#19272d;border:1px solid #35474e;border-radius:8px;padding:11px;selection-background-color:#316455;}
 QLineEdit:focus {border-color:#8ce1c2;}
 QPushButton {background:#294049;border-radius:8px;padding:12px 17px;font-weight:600;}
 QPushButton:hover {background:#385661;}
 QPushButton#primary {background:#8ce1c2;color:#102621;}
 QPushButton#primary:hover {background:#aff3d8;}
 QPushButton:disabled {color:#64777a;background:#213138;}
 )");
    auto root = new QVBoxLayout(&window);
    root->setContentsMargins(28, 24, 28, 24);
    root->setSpacing(14);
    auto title = new QLabel("Carbonatite");
    title->setObjectName("title");
    root->addWidget(title);
    auto status = new QLabel("Where is the other person?");
    status->setObjectName("status");
    status->setWordWrap(true);
    root->addWidget(status);
    auto pages = new QStackedWidget;
    root->addWidget(pages, 1);
    auto page = [&]() {
        auto w = new QWidget;
        pages->addWidget(w);
        auto l = new QVBoxLayout(w);
        l->setContentsMargins(0, 8, 0, 8);
        l->setSpacing(12);
        return l;
    };
    auto pairing = page();
    auto hint = new QLabel("Exchange both keys over a trusted channel. Your peer will see your IP "
                           "address. Experimental protocol. No independent audit. A peer can still record media.");
    hint->setObjectName("hint");
    hint->setWordWrap(true);
    pairing->addWidget(hint);
    pairing->addSpacing(8);
    pairing->addWidget(new QLabel("Your address key"));
    auto row = new QHBoxLayout;
    pairing->addLayout(row);
    auto mine = new QLineEdit;
    mine->setReadOnly(true);
    row->addWidget(mine);
    auto copy = new QPushButton("Copy");
    row->addWidget(copy);
    copy->setEnabled(false);
    pairing->addWidget(new QLabel("Peer address key"));
    auto peer = new QLineEdit;
    peer->setPlaceholderText("Paste a CB1- key");
    peer->setMaxLength(160);
    pairing->addWidget(peer);
    auto pair = new QPushButton("Connect directly");
    pair->setObjectName("primary");
    pairing->addWidget(pair);
    pair->setEnabled(false);
    pairing->addStretch();
    auto chat = page();
    auto history = new QPlainTextEdit;
    history->setReadOnly(true);
    history->setUndoRedoEnabled(false);
    history->setMaximumBlockCount(500);
    chat->addWidget(history);
    auto view = new QPushButton;
    view->hide();
    chat->addWidget(view);
    auto policy = new QComboBox;
    policy->addItem("View once · until closed or playback ends", 0);
    policy->addItem("View once · 10 seconds from opening", 10);
    policy->addItem("View once · 30 seconds from opening", 30);
    chat->addWidget(policy);
    auto privacy = new QLabel("Metadata stripped. Only the latest item is kept. "
                              "Peers can still record. " + media::protectionNote(media::protect(window)));
    privacy->setWordWrap(true);
    chat->addWidget(privacy);
    auto composer = new QHBoxLayout;
    chat->addLayout(composer);
    auto attach = new QPushButton("Send media");
    composer->addWidget(attach);
    auto input = new QLineEdit;
    input->setPlaceholderText("Write a message");
    input->setMaxLength(4096);
    composer->addWidget(input);
    auto send = new QPushButton("Send");
    send->setObjectName("primary");
    composer->addWidget(send);
    auto modes = page();
    auto intro = new QLabel("Choose the same option on both devices. Then exchange fresh keys privately and click Connect on both sides.");
    intro->setWordWrap(true);
    modes->addWidget(intro);
    auto same = new QPushButton("This computer  ·  Two windows");
    auto network = new QPushButton("Same Wi-Fi / LAN");
    network->setObjectName("primary");
    auto adapter = new QComboBox;
    for (const auto &iface : QNetworkInterface::allInterfaces()) {
        if (!(iface.flags() & QNetworkInterface::IsUp) || iface.flags() & QNetworkInterface::IsLoopBack)
            continue;
        for (const auto &entry : iface.addressEntries()) {
            auto ip = entry.ip();
            if (ip.protocol() != QAbstractSocket::IPv4Protocol || ip.isLoopback() ||
                ip.isNull() || entry.prefixLength() <= 0) continue;
            int pos = iface.type() == QNetworkInterface::Wifi ? 0 : adapter->count();
            adapter->insertItem(pos, iface.humanReadableName() + "  ·  " + ip.toString(), ip.toString());
        }
    }
    adapter->setCurrentIndex(0);
    network->setEnabled(adapter->count() > 0);
    if (!adapter->count()) adapter->addItem("No active IPv4 adapter");
    auto internet = new QPushButton("Internet  ·  Different networks");
    modes->addWidget(same);
    modes->addWidget(adapter);
    modes->addWidget(network);
    modes->addSpacing(8);
    modes->addWidget(internet);
    auto note = new QLabel("Only Internet mode contacts Cloudflare to find your public address. For LAN, choose the adapter connected to your shared network.");
    note->setWordWrap(true);
    modes->addWidget(note);
    modes->addStretch();
    pages->setCurrentIndex(2);
    auto leave = new QPushButton("Close");
    root->addWidget(leave);
    Session session;
    media::Viewer viewer(&window, session.latestMedia());
    media::Importer importer;
    auto busy = [&](bool active) {
        send->setEnabled(!active);
        attach->setEnabled(!active);
        status->setText(active ? "Sending…" : "Connected  /  End-to-end encrypted");
    };
    auto clearCodes = [&] {
        if (!mine->text().isEmpty() && app.clipboard()->text() == mine->text())
            app.clipboard()->clear();
        mine->clear();
        peer->clear();
    };
    QObject::connect(&session, &Session::address, [&](QByteArray key) {
        mine->setText(key);
        mine->setCursorPosition(0);
        copy->setText("Copy");
        copy->setEnabled(true);
        pair->setEnabled(true);
        status->setText(local ? "This computer  /  Pair two windows"
                              : lan.isNull() ? QString("Internet  /  Direct UDP")
                                             : "Same Wi-Fi / LAN  /  " + lan.toString());
    });
    QObject::connect(copy, &QPushButton::clicked, [&] {
        app.clipboard()->setText(mine->text());
        copy->setText("Copied");
    });
    QObject::connect(peer, &QLineEdit::returnPressed, pair, &QPushButton::click);
    QObject::connect(pair, &QPushButton::clicked, [&] {
        status->setText("Connecting and authenticating…");
        if (!session.pair(peer->text().trimmed().toLatin1())) {
            status->setText(lan.isNull() ? "Paste the other window’s fresh key. Choose the same mode on both sides."
                                        : "Use a fresh LAN key on the same IPv4 subnet. Check both adapter selections.");
            return;
        }
        pair->setEnabled(false);
        peer->setEnabled(false);
    });
    QObject::connect(&session, &Session::connected, [&] {
        clearCodes();
        leave->setText("End session");
        pages->setCurrentIndex(1);
        busy(false);
        input->setFocus();
    });
    QObject::connect(&session, &Session::delivered, [&] { busy(false); });
    QObject::connect(input, &QLineEdit::returnPressed, send, &QPushButton::click);
    QObject::connect(send, &QPushButton::clicked, [&] {
        if (session.sendMessage(input->text().toUtf8(), false)) {
            history->appendPlainText("You    " + input->text());
            input->clear();
            busy(true);
        }
    });
    QObject::connect(attach, &QPushButton::clicked, [&] {
        auto path = QFileDialog::getOpenFileName(&window,
            "Send once · 32 MiB max · clips up to 18 s · audio up to 3 min", {},
            "Media (*.jpg *.jpeg *.png *.mp4 *.mov *.webm *.mp3 *.wav *.ogg *.flac)");
        if (path.isEmpty() || !pages->isVisible()) return;
        busy(true);
        status->setText("Preparing media and removing metadata…");
        importer.start(path, policy->currentData().toInt(),
            [&](const media::Source &source, QString error) {
                if (!error.isEmpty() || !session.sendMedia(source)) {
                    busy(false);
                    status->setText(error.isEmpty() ? "Could not send media." : error);
                    return;
                }
                status->setText("Sending encrypted media…");
                history->appendPlainText("You    Private media · view once");
            });
    });
    QObject::connect(&session, &Session::mediaReady, [&] {
        viewer.reset(false); // the previous key has already been replaced
        auto f = session.latestMedia().info();
        QString type = f.kind == media::Kind::Image ? "Image" :
                       f.kind == media::Kind::Clip ? (f.sound ? "Video" : "Silent video") : "Audio";
        QString rule = f.seconds ? QString(" · %1 s from opening").arg(f.seconds)
                                 : QString(" · until closed or playback ends");
        history->appendPlainText("Peer    " + type + " · view once");
        view->setText("Open " + type.toLower() + " once" + rule);
        view->show();
    });
    QObject::connect(view, &QPushButton::clicked, [&] {
        view->hide();
        if (!viewer.play())
            status->setText("Media unavailable. Check your playback device.");
    });
    QObject::connect(&session, &Session::received, [&](QByteArray data, bool file) {
        if (file) {
            status->setText("Rejected invalid or legacy media. Both peers need ephemeral media support.");
        } else {
            auto text = QString::fromUtf8(data);
            text.replace('\n', ' ');
            text.replace('\r', ' ');
            history->appendPlainText("Peer    " + text);
        }
    });
    QObject::connect(&session, &Session::ended, [&](QString reason) {
        clearCodes();
        importer.cancel();
        viewer.reset();
        view->hide();
        history->clear();
        input->clear();
        pages->hide();
        status->setText(reason);
        leave->setText("Start again");
    });
    QObject::connect(leave, &QPushButton::clicked, [&] {
        if (pages->currentIndex() == 2 && !pages->isHidden()) window.close();
        else if (pages->isHidden() || pages->currentIndex() == 0) app.exit(42);
        else session.stop();
    });
    QObject::connect(&app, &QApplication::aboutToQuit, &window, [&] { session.stop(); });
    auto begin = [&] {
        pages->setCurrentIndex(0);
        leave->setText("Change connection mode");
        status->setText(local || !lan.isNull() ? "Creating key…" : "Discovering your public address…");
        session.start(local, lan);
    };
    QObject::connect(same, &QPushButton::clicked, [&] { local = true; begin(); });
    QObject::connect(network, &QPushButton::clicked, [&] {
        lan = QHostAddress(adapter->currentData().toString());
        if (!lan.isNull()) begin();
    });
    QObject::connect(internet, &QPushButton::clicked, begin);
    window.show();
    if (local) begin();
    else if (useArgs && app.arguments().contains("--internet")) internet->click();
    return app.exec();
}
