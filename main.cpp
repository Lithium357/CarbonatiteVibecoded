#include "session.h"
#include <QApplication>
#include <QClipboard>
#include <QFileDialog>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSaveFile>
#include <QStackedWidget>
#include <QVBoxLayout>

// Run two copies with --local to pair on one machine, without DNS or STUN.
int main(int argc, char **argv) {
    QApplication app(argc, argv);
    bool local = app.arguments().contains("--local");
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
    auto status = new QLabel(local ? "Local test" : "Discovering your public address…");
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
                           "address. This experimental protocol has not been audited.");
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
    auto save = new QPushButton("Save latest attachment…");
    save->hide();
    chat->addWidget(save);
    auto composer = new QHBoxLayout;
    chat->addLayout(composer);
    auto attach = new QPushButton("Attach");
    composer->addWidget(attach);
    auto input = new QLineEdit;
    input->setPlaceholderText("Write a message");
    input->setMaxLength(4096);
    composer->addWidget(input);
    auto send = new QPushButton("Send");
    send->setObjectName("primary");
    composer->addWidget(send);
    auto leave = new QPushButton("End session");
    root->addWidget(leave);
    Session session;
    QByteArray latest;
    auto clearFile = [&] {
        if (!latest.isEmpty())
            OPENSSL_cleanse(latest.data(), latest.size());
        latest.clear();
    };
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
        status->setText(local ? "Local test  /  Pair two copies on this device"
                              : "Ready to pair  /  Direct UDP");
    });
    QObject::connect(copy, &QPushButton::clicked, [&] {
        app.clipboard()->setText(mine->text());
        copy->setText("Copied");
    });
    QObject::connect(peer, &QLineEdit::returnPressed, pair, &QPushButton::click);
    QObject::connect(pair, &QPushButton::clicked, [&] {
        status->setText("Connecting and authenticating…");
        if (!session.pair(peer->text().trimmed().toLatin1())) {
            status->setText("Check the peer key and connection mode.");
            return;
        }
        pair->setEnabled(false);
        peer->setEnabled(false);
    });
    QObject::connect(&session, &Session::connected, [&] {
        clearCodes();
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
        auto path = QFileDialog::getOpenFileName(&window, "Attach media (up to 32 MiB)");
        if (path.isEmpty() || !pages->isVisible())
            return;
        QFile f(path);
        if (!f.open(QIODevice::ReadOnly) || f.size() < 1 || f.size() > Session::Limit - 13) {
            status->setText("Choose a readable file up to 32 MiB.");
            return;
        }
        auto data = f.read(Session::Limit + 1);
        auto ext = QFileInfo(path).suffix().toLower().toLatin1();
        if (ext.size() > 12)
            ext.clear();
        if (data.size() != f.size() || !session.sendMessage(ext + char(0) + data, true)) {
            status->setText("Could not send attachment.");
            return;
        }
        history->appendPlainText("You    " + QFileInfo(path).fileName());
        busy(true);
    });
    QObject::connect(&session, &Session::received, [&](QByteArray data, bool file) {
        if (file) {
            auto split = data.indexOf(char(0));
            if (split < 0 || split > 12)
                return;
            auto ext = data.left(split);
            clearFile();
            latest = data.mid(split + 1);
            save->setProperty("suffix",
                              QStringList{"jpg", "jpeg", "png", "webp", "gif", "mp4", "mov", "mkv",
                                          "webm", "wav", "ogg", "mp3", "m4a", "flac", "opus", "aac"}
                                      .contains(ext)
                                  ? ext
                                  : QByteArray("bin"));
            history->appendPlainText(QString("Peer    Attachment · %1 bytes").arg(data.size()));
            save->show();
        } else {
            auto text = QString::fromUtf8(data);
            text.replace('\n', ' ');
            text.replace('\r', ' ');
            history->appendPlainText("Peer    " + text);
        }
    });
    QObject::connect(save, &QPushButton::clicked, [&] {
        auto snapshot = latest;
        auto path = QFileDialog::getSaveFileName(
            &window, "Save attachment as", "attachment." + save->property("suffix").toString());
        if (path.isEmpty() || !pages->isVisible())
            return;
        QSaveFile f(path);
        if (!f.open(QIODevice::WriteOnly) || f.write(snapshot) != snapshot.size() || !f.commit())
            status->setText("Save failed.");
    });
    QObject::connect(&session, &Session::ended, [&](QString reason) {
        clearCodes();
        clearFile();
        history->clear();
        input->clear();
        pages->hide();
        status->setText(reason);
        leave->setText("Close");
    });
    QObject::connect(leave, &QPushButton::clicked, [&] {
        if (pages->isHidden())
            window.close();
        else
            session.stop();
    });
    QObject::connect(&app, &QApplication::aboutToQuit, [&] { session.stop(); });
    window.show();
    session.start(local);
    return app.exec();
}
