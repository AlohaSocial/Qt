// SPDX-License-Identifier: GPL-3.0-or-later
#include "aloha/ui/AccountMoving.h"

#include "aloha/network/SocialEndpoints.h"
#include "aloha/ui/ApiCall.h"
#include "aloha/ui/ServerPages.h"

#include <QDateTime>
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
    return sent(file, archive ? kArchiveLimitMb : kListLimitMb, [kind, fetchMedia](const QByteArray& content, const QString& name) {
        return social::importFile(kind, content, name, fetchMedia);
    });
}

ApiCall* AccountMoving::sent(const QUrl& file, qint64 limit,
                             std::function<network::Endpoint(const QByteArray&, const QString&)> request,
                             ApiCall::Shape shape)
{
    const QString path = file.toLocalFile();
    const QString unreadable = tr("That file couldn't be read.");
    const QString tooLarge = tr("Your server takes files of up to %1 MB here, and this one is larger.").arg(limit);
    return pages_->prepared([path, limit, unreadable, tooLarge,
                             request = std::move(request)]() -> std::expected<network::Endpoint, QString> {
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
        return request(content, QFileInfo(path).fileName());
    }, std::move(shape));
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

// -- Moving here ------------------------------------------------------------------------------

QObject* AccountMoving::inspect(const QString& handle)
{
    return pages_->call(social::inspectOldAccount(handle.trimmed()),
                        [](const QVariant& answer) { return answer.toMap().value(QStringLiteral("account")); });
}

QObject* AccountMoving::moveHere(const QString& handle, bool follows, bool posts, bool fetchMedia)
{
    return pages_->call(social::moveIn(handle, follows, posts, fetchMedia));
}

QObject* AccountMoving::finishMoveHere(const QString& handle)
{
    return pages_->call(social::finishMoveIn(handle),
                        [](const QVariant& answer) { return answer.toMap().value(QStringLiteral("authorize_url")); });
}

QObject* AccountMoving::finishStatus() { return pages_->call(social::finishMoveInStatus()); }

// -- Aliases, and moving away -------------------------------------------------------------------

QObject* AccountMoving::aliases()
{
    return pages_->call(social::aliases(), ServerPages::listUnder(QStringLiteral("aliases")));
}
QObject* AccountMoving::addAlias(const QString& alias)
{
    return pages_->call(social::addAlias(alias.trimmed()), ServerPages::listUnder(QStringLiteral("aliases")));
}
QObject* AccountMoving::removeAlias(const QString& alias)
{
    return pages_->call(social::removeAlias(alias), ServerPages::listUnder(QStringLiteral("aliases")));
}

QVariant AccountMoving::shapeMoveStatus(const QVariant& answer)
{
    const QVariantMap status = answer.toMap();
    const auto when = [&status](const char* key) {
        const qint64 seconds = status.value(QLatin1String(key)).toLongLong();
        return seconds > 0 ? QDateTime::fromSecsSinceEpoch(seconds) : QDateTime();
    };
    const QDateTime mayMoveAt = when("can_move_at");
    return QVariantMap{{QStringLiteral("movedTo"), status.value(QStringLiteral("moved_to")).toString()},
                       {QStringLiteral("movedAt"), when("moved_at")},
                       {QStringLiteral("mayMoveAt"), mayMoveAt},
                       {QStringLiteral("mayMove"), !mayMoveAt.isValid() || mayMoveAt <= QDateTime::currentDateTime()}};
}

QObject* AccountMoving::moveStatus() { return pages_->call(social::moveStatus(), &AccountMoving::shapeMoveStatus); }

QObject* AccountMoving::moveAway(const QString& target, const QString& confirm, const QString& bluesky,
                                 const QString& password)
{
    ApiCall* c = pages_->call(social::moveAway(target.trimmed(), confirm.trimmed(), bluesky, password),
                              &AccountMoving::shapeMoveStatus);
    connect(c, &ApiCall::finished, pages_, [pages = pages_](bool ok) { if (ok) Q_EMIT pages->ownProfileChanged(); });
    return c;
}

QObject* AccountMoving::undoMove(const QString& password)
{
    ApiCall* c = pages_->call(social::undoMove(password), &AccountMoving::shapeMoveStatus);
    connect(c, &ApiCall::finished, pages_, [pages = pages_](bool ok) { if (ok) Q_EMIT pages->ownProfileChanged(); });
    return c;
}

QObject* AccountMoving::ownHandle()
{
    return pages_->call(social::announcement(), [](const QVariant& answer) -> QVariant {
        const QString handle = answer.toMap().value(QStringLiteral("handle")).toString();
        return handle.startsWith(u'@') ? handle.sliced(1) : handle;
    });
}

QObject* AccountMoving::deleteAccount(const QString& confirm)
{
    // Not among the calls that are dropped with the account they are for: an
    // account deleted there and kept here could do nothing but fail.
    auto* c = ServerPages::forQml(new ApiCall(pages_->client_, social::deleteAccount(confirm.trimmed()), pages_));
    connect(c, &ApiCall::finished, pages_, [pages = pages_, id = pages_->accountId_](bool ok) {
        if (ok) {
            Q_EMIT pages->accountDeleted(id);
        }
    });
    return c;
}

bool AccountMoving::isHandle(const QString& typed, const QString& handle)
{
    QString name = typed.trimmed();
    if (name.startsWith(u'@')) {
        name.remove(0, 1);
    }
    return !handle.isEmpty() && name.compare(handle, Qt::CaseInsensitive) == 0;
}

// -- People from an Instagram archive -----------------------------------------------------------

QObject* AccountMoving::peopleIn(const QUrl& file)
{
    return sent(file, kArchiveLimitMb, &social::peopleInArchive, ServerPages::listUnder(QStringLiteral("handles")));
}

QObject* AccountMoving::findPeople(const QStringList& handles) { return pages_->call(social::findPeople(handles)); }

QObject* AccountMoving::follow(const QStringList& handles)
{
    // A Mastodon follows export with one column.
    QByteArray csv = "Account address\n";
    for (const QString& handle : handles) {
        if (!handle.contains(u',') && !handle.contains(u'"') && !handle.contains(u'\n')) {
            csv += handle.toUtf8() + '\n';
        }
    }
    return pages_->call(social::importFile(QStringLiteral("follows"), csv, QStringLiteral("people.csv"), false));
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
        {QStringLiteral("account-address-invalid"), tr("That is not an address. Write it as name@server.")},
        {QStringLiteral("account-not-found"), tr("Nobody answers at that address. Check it.")},
        {QStringLiteral("account-not-verifiable"), tr("That server only answers servers it can check, and couldn't check yours. Ask your administrator.")},
        {QStringLiteral("alias-self"), tr("That is this account itself. Name the other one.")},
        {QStringLiteral("alias-missing"), tr("The new account doesn't name this one yet. Add this account as an alias there first.")},
        {QStringLiteral("confirm-handle"), tr("Type this account's own handle to confirm.")},
        {QStringLiteral("move-onto-self"), tr("That is this account itself. Name the new one.")},
        {QStringLiteral("move-target-refused"), tr("Your server doesn't deal with that account or its server. Ask your administrator.")},
        {QStringLiteral("move-confirm-expired"), tr("The move wasn't confirmed on the old server in time. Start it again.")},
        {QStringLiteral("move-failed"), tr("Something went wrong on the way. Try again.")},
        {QStringLiteral("finish-not-possible"), tr("The old server isn't an Aloha Social. Finish the move there, with its own button.")},
        {QStringLiteral("old-server-refused"), tr("The old server refused. Try again later, or finish the move there.")},
        {QStringLiteral("video-address-invalid"), tr("That is not a video's address. Copy it from the page of the video.")},
        {QStringLiteral("video-here-already"), tr("That video is on your server already.")},
        {QStringLiteral("video-unreachable"), tr("That address couldn't be read. Check it, or try again later.")},
        {QStringLiteral("video-unsupported"), tr("That address is not a video that can be brought over.")}};
    return words.value(code, sentence);
}

}  // namespace aloha::ui
