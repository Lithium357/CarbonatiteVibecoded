// Only run ldd on a trusted local Debian build.
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMap>
#include <QProcess>
#include <QRegularExpression>
#include <QSet>
#include <QTextStream>
#include <set>

static QByteArray readFile(const QString &path) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) qFatal("Cannot open %s", qPrintable(path));
    auto data = file.readAll();
    if (file.error()) qFatal("Read failed");
    return data;
}

static QString run(const QString &program, const QStringList &args, bool *comparison = nullptr) {
    QProcess process;
    process.setProcessChannelMode(QProcess::ForwardedErrorChannel);
    process.start(program, args);
    if (!process.waitForFinished(60000) || process.exitStatus() != QProcess::NormalExit ||
        process.exitCode() > (comparison ? 1 : 0))
        qFatal("%s failed", qPrintable(program));
    if (comparison) *comparison = process.exitCode() == 0;
    return QString::fromUtf8(process.readAllStandardOutput());
}

static QStringList lines(const QString &text) {
    return text.split('\n', Qt::SkipEmptyParts);
}

static std::set<QString> inventory(const QString &binary) {
    auto listing = run("ldd", {binary});
    if (listing.contains("not found")) qFatal("Unresolved runtime library");
    QRegularExpression path(R"((?:=> |^\s*)(/\S+))");
    QMap<QString, QString> owners;
    for (const auto &line : lines(listing)) {
        auto match = path.match(line);
        if (!match.hasMatch()) continue;
        auto canonical = QFileInfo(match.captured(1)).canonicalFilePath();
        if (canonical.isEmpty()) qFatal("Missing library");
        owners.insert(canonical, {});
    }
    if (owners.isEmpty()) qFatal("No dynamic libraries found");
    for (const auto &line : lines(run("dpkg-query", QStringList{"-S"} + owners.keys()))) {
        auto split = line.indexOf(": ");
        if (split < 1) qFatal("Invalid package ownership");
        owners[line.mid(split + 2)] = line.left(split);
    }
    QStringList names = owners.values();
    names.removeDuplicates();
    const QString format = "-f=${binary:Package}\\t${Version}\\t${source:Package}\\t${source:Version}\\n";
    QMap<QString, QStringList> packages;
    for (const auto &line : lines(run("dpkg-query", QStringList{"-W", format} + names))) {
        auto fields = line.split('\t');
        if (fields.size() != 4 || fields.contains("")) qFatal("Invalid package metadata");
        packages.insert(fields.first(), fields);
    }
    std::set<QString> rows;
    for (auto it = owners.cbegin(); it != owners.cend(); ++it) {
        const auto fields = packages.value(it.value());
        if (fields.isEmpty()) qFatal("Missing package metadata");
        auto hash = QCryptographicHash::hash(readFile(it.key()), QCryptographicHash::Sha256);
        rows.insert(QFileInfo(it.key()).fileName() + ',' + QString::fromLatin1(hash.toHex()) +
                    ',' + fields.join(','));
    }
    return rows;
}

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    if (argc < 2 || argc > 4) qFatal("Usage: debian trusted-binary [tracker.json [debian-updates.txt]]");
    auto rows = inventory(argv[1]);
    QTextStream output(stdout), report(stderr);
    output << "library,sha256,package,version,source,source_version\n";
    std::set<std::pair<QString, QString>> sources;
    for (const auto &row : rows) {
        output << row << '\n';
        sources.emplace(row.section(',', 4, 4), row.section(',', 5, 5));
    }
    output.flush();
    if (output.status() != QTextStream::Ok) return 1;
    if (argc == 2) return 0;
    auto raw = readFile(argv[2]);
    report << "Tracker SHA256 " << QCryptographicHash::hash(raw, QCryptographicHash::Sha256).toHex() << '\n';
    auto data = QJsonDocument::fromJson(raw).object();
    if (data.isEmpty()) qFatal("Invalid tracker");
    QMap<QString, QString> updates;
    if (argc == 4) {
        for (const auto &line : lines(QString::fromUtf8(readFile(argv[3])))) {
            auto fields = line.simplified().split(' ');
            if (fields.size() != 4) qFatal("Invalid update");
            QSet<QString> matches;
            for (const auto &row : rows)
                if (row.section(',', 2, 2).section(':', 0, 0) == fields[0])
                    matches.insert(row.section(',', 4, 4));
            if (matches.size() != 1) qFatal("Unmatched package %s", qPrintable(fields[0]));
            updates[*matches.begin()] = fields[1];
        }
        report << "Projected review using pinned Debian source versions\n";
    }
    int count = 0;
    for (const auto &[source, installed] : sources) {
        auto version = updates.value(source, installed);
        if (!data.contains(source)) report << source << " no tracker records\n";
        auto records = data[source].toObject();
        for (const auto &advisory : records.keys()) {
            auto release = records.value(advisory).toObject().value("releases").toObject()
                                .value("trixie").toObject();
            if (release.isEmpty()) continue;
            auto status = release["status"].toString();
            if (status.isEmpty()) qFatal("Missing status");
            auto fix = release["fixed_version"].toString();
            if (status == "resolved" && !fix.isEmpty()) {
                bool current;
                run("dpkg", {"--compare-versions", version, "ge", fix}, &current);
                if (current) continue;
                status = "below fixed version";
            }
            report << source << ' ' << version << ' ' << advisory << ' ' << status
                   << ' ' << (fix.isEmpty() ? "-" : fix) << '\n';
            ++count;
        }
    }
    report << count << " records require review\n";
    return count ? 2 : 0;
}
