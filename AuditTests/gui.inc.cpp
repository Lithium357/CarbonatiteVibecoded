// Injected into an offscreen-only copy of main.cpp by CMake.
#define REQUIRE(x) do { if (!(x)) qFatal("Failed: %s", #x); } while (false)
    REQUIRE(local && app.platformName() == "offscreen");
    REQUIRE(mine->text().startsWith("CB1-"));
    copy->click();
    REQUIRE(app.clipboard()->text() == mine->text());
    peer->setText("example");
    session.connected();
    REQUIRE(app.clipboard()->text().isEmpty());
    REQUIRE(mine->text().isEmpty() && peer->text().isEmpty());
    app.clipboard()->setText("unrelated");
    session.received("one\ntwo\rthree", false);
    REQUIRE(history->toPlainText().contains("one two three"));
    session.received("no delimiter", true);
    session.received(QByteArray(13, 'x') + char(0) + "data", true);
    REQUIRE(latest.isEmpty() && save->isHidden());
    session.received(QByteArray("exe") + char(0) + "example", true);
    REQUIRE(latest == "example" && save->property("suffix").toString() == "bin");
    session.received(QByteArray("png") + char(0) + "bytes", true);
    REQUIRE(latest == "bytes" && save->property("suffix").toString() == "png");
    input->setText("unsent");
    leave->click();
    REQUIRE(pages->isHidden() && latest.isEmpty());
    REQUIRE(history->toPlainText().isEmpty() && input->text().isEmpty());
    REQUIRE(app.clipboard()->text() == "unrelated");
    return 0;