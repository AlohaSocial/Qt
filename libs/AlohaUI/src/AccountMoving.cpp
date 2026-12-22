// SPDX-License-Identifier: GPL-3.0-or-later
#include "aloha/ui/AccountMoving.h"

#include "aloha/network/SocialEndpoints.h"
#include "aloha/ui/ServerPages.h"

#include <QFile>
#include <QFileInfo>
#include <QHash>

namespace aloha::ui {

namespace social = network::social;

namespace {

/// MigrationController's IMPORT_MAX_SIZE and LIST_MAX_SIZE.
constexpr qint64 kArchiveLimitMb = 100;
constexpr qint64 kListLimitMb = 10;
/// How much of what went wrong is worth reading here.
constexpr qsizetype kLinesShown = 5;

/// {handle: reason} or [text], as the importers report what failed.
QStringList linesOf(const QVariant& entries)
{
    QStringList out;
    if (entries.typeId() == QMetaType::QVariantMap) {
        const QVariantMap map = entries.toMap();
        for (auto it = map.cbegin(); it != map.cend(); ++it) {
            out << it.key() + QStringLiteral(": ") + it.value().toString();
        }
    } else {
        for (const QVariant& entry : entries.toList()) {
            if (const QString text = entry.toString(); !text.isEmpty()) {
                out << text;
            }
        }
    }
    return out;
}

}  // namespace

AccountMoving::AccountMoving(ServerPages* pages) : QObject(pages), pages_(pages) {}

QVariantList AccountMoving::kinds() const
{
    const QString lists = tr("CSV files (*.csv)") + QStringLiteral(";;") + tr("All files (*)");
    const QString archives = tr("ZIP archives (*.zip)") + QStringLiteral(";;") + tr("All files (*)");
    // Followers are not among them: they are other people's decision, and
    // come with the old server's move, not with a file.
    QVariantList out;
    const auto add = [&](const QString& kind, const QString& filter) {
        out.append(QVariantMap{{QStringLiteral("kind"), kind}, {QStringLiteral("title"), titleOf(kind)},
                               {QStringLiteral("filters"), filter.split(QStringLiteral(";;"))}});
    };
    add(QStringLiteral("archive"), archives);
    for (const char* kind : {"follows", "blocks", "mutes", "lists", "bookmarks", "domain_blocks"}) {
        add(QLatin1String(kind), lists);
    }
    add(QStringLiteral("posts"), tr("Archives (*.zip *.json)") + QStringLiteral(";;") + tr("All files (*)"));
    return out;
}

QString AccountMoving::titleOf(const QString& kind) const
{
    const QHash<QString, QString> titles{
        {QStringLiteral("archive"), tr("An archive made by Aloha Social")},
        {QStringLiteral("follows"), tr("People you follow")},
        {QStringLiteral("blocks"), tr("Blocked accounts")},
        {QStringLiteral("mutes"), tr("Muted accounts")},
        {QStringLiteral("lists"), tr("Your lists")},
        {QStringLiteral("bookmarks"), tr("Bookmarks")},
        {QStringLiteral("domain_blocks"), tr("Blocked servers")},
        {QStringLiteral("posts"), tr("Posts from another server's archive")},
        {QStringLiteral("move_in"), tr("Moving here")},
        {QStringLiteral("bluesky_follows"), tr("Following who a Bluesky account follows")}};
    return titles.value(kind, kind);
}

QObject* AccountMoving::bring(const QString& kind, const QUrl& file, bool fetchMedia)
{
    const bool archive = kind == QLatin1String("archive") || kind == QLatin1String("posts");
    const qint64 limit = archive ? kArchiveLimitMb : kListLimitMb;
    const QString path = file.toLocalFile();
    const QString unreadable = tr("That file couldn't be read.");
    const QString tooLarge = tr("Your server takes files of up to %1 MB here, and this one is larger.").arg(limit);
    return pages_->prepared([kind, path, fetchMedia, limit, unreadable, tooLarge]() -> std::expected<network::Endpoint, QString> {
        QFile in(path);
        if (path.isEmpty() || !in.open(QIODevice::ReadOnly)) {
            return std::unexpected(unreadable);
        }
        if (in.size() > limit * 1024 * 1024) {
            return std::unexpected(tooLarge);
        }
        const QByteArray content = in.readAll();
        if (in.error() != QFileDevice::NoError) {
            return std::unexpected(unreadable);
        }
        return social::importFile(kind, content, QFileInfo(path).fileName(), fetchMedia);
    });
}

QObject* AccountMoving::bringVideo(const QString& address, bool fetchMedia)
{
    return pages_->call(social::importVideo(address.trimmed(), fetchMedia));
}

QObject* AccountMoving::imports()
{
    return pages_->call(social::imports(), [this](const QVariant& answer) { return shapeImports(answer); });
}

QObject* AccountMoving::dismissImport(const QString& id)
{
    return pages_->call(social::dismissImport(id), [this](const QVariant& answer) { return shapeImports(answer); });
}

QVariant AccountMoving::shapeImports(const QVariant& answer) const
{
    QVariantList out;
    for (const QVariant& each : answer.toMap().value(QStringLiteral("imports")).toList()) {
        QVariantMap import = each.toMap();
        const QVariantMap report = import.value(QStringLiteral("report")).toMap();
        const QString status = import.value(QStringLiteral("status")).toString();
        QStringList lines;
        if (const QString why = reason(report.value(QStringLiteral("code")).toString(),
                                       report.value(QStringLiteral("error")).toString());
            !why.isEmpty()) {
            lines << why;
        }
        lines += linesOf(report.value(QStringLiteral("failed")));
        lines += linesOf(report.value(QStringLiteral("failures")));
        lines += linesOf(report.value(QStringLiteral("log")));
        const qsizetype more = lines.size() - kLinesShown;
        lines = lines.first(std::min(lines.size(), kLinesShown));
        if (more > 0) {
            lines << tr("…and %n more", nullptr, static_cast<int>(more));
        }
        import.insert(QStringLiteral("id"), import.value(QStringLiteral("id")).toString());
        import.insert(QStringLiteral("title"), titleOf(import.value(QStringLiteral("kind")).toString()));
        import.insert(QStringLiteral("active"), status == QLatin1String("queued") || status == QLatin1String("running"));
        import.insert(QStringLiteral("lines"), lines);
        out.append(import);
    }
    return out;
}

QString AccountMoving::reason(const QString& code, const QString& sentence)
{
    // The codes of docs/API.md, "Migration error codes", that a person can do
    // something about. The others keep the server's sentence.
    const QHash<QString, QString> words{
        {QStringLiteral("file-unreadable"), tr("Your server couldn't read that file. Pick it again.")},
        {QStringLiteral("no-file"), tr("The file didn't arrive whole. Pick it again.")},
        {QStringLiteral("archive-unreadable"), tr("That is not a ZIP archive. Pick the one the export made.")},
        {QStringLiteral("archive-not-social"), tr("That archive wasn't made by Aloha Social. Bring its posts with “Posts from another server's archive”.")},
        {QStringLiteral("import-running"), tr("One of these is running already. Wait for it to finish.")},
        {QStringLiteral("import-failed"), tr("Something went wrong on the server. Try again, or ask your administrator.")},
        {QStringLiteral("import-file-missing"), tr("The file was gone when its turn came. Pick it again.")},
        {QStringLiteral("export-unreadable"), tr("There are no posts in that file. Pick the archive the old server made.")},
        {QStringLiteral("export-not-posts"), tr("There are no posts in that archive. Pick the export of your posts.")},
        {QStringLiteral("export-instagram-html"), tr("Instagram made this as web pages. Ask it for the download in JSON format.")},
        {QStringLiteral("export-peertube-no-videos"), tr("The videos aren't in this PeerTube export. Ask for one with the video files.")},
        {QStringLiteral("video-address-invalid"), tr("That is not a video's address. Copy it from the page of the video.")},
        {QStringLiteral("video-here-already"), tr("That video is on your server already.")},
        {QStringLiteral("video-unreachable"), tr("That address couldn't be read. Check it, or try again later.")},
        {QStringLiteral("video-unsupported"), tr("That address is not a video that can be brought over.")}};
    return words.value(code, sentence);
}

}  // namespace aloha::ui
