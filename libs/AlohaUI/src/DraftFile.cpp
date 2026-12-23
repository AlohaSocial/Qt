// SPDX-License-Identifier: GPL-3.0-or-later
#include "aloha/ui/DraftFile.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QUuid>
#include <algorithm>

namespace aloha::ui {
namespace {

constexpr int kFormat = 1;
/// A tombstone older than this is cleared from the folder, as the Apple app
/// does. A device away for longer brings its draft back: the safe way round.
constexpr int kTombstoneDays = 60;
/// Where this app keeps what only it knows. Other apps pass over it.
const QString kOwn = QStringLiteral("desktop");

QString time(const QDateTime& t) { return t.toUTC().toString(Qt::ISODateWithMs); }
QDateTime time(const QJsonValue& v) { return QDateTime::fromString(v.toString(), Qt::ISODateWithMs).toUTC(); }

QJsonObject object(const QString& json) { return QJsonDocument::fromJson(json.toUtf8()).object(); }
QJsonArray array(const QString& json) { return QJsonDocument::fromJson(json.toUtf8()).array(); }
QString text(const QJsonDocument& json) { return QString::fromUtf8(json.toJson(QJsonDocument::Compact)); }

void setOrDrop(QJsonObject& o, const QString& key, const QString& value)
{
    if (value.isEmpty()) {
        o.remove(key);
    } else {
        o[key] = value;
    }
}

/// Without what is empty or this app's own: two contents are compared by it.
QJsonObject bare(const QJsonObject& content)
{
    QJsonObject out;
    const bool poll = !content.value(u"pollOptions").toArray().isEmpty();
    for (auto it = content.begin(); it != content.end(); ++it) {
        const QJsonValue v = it.value();
        const bool empty = v.isNull() || (v.isString() && v.toString().isEmpty()) || (v.isBool() && !v.toBool())
                        || (v.isDouble() && v.toDouble() == 0) || (v.isArray() && v.toArray().isEmpty());
        if (empty || it.key() == kOwn || it.key() == QLatin1String("idempotencyKey")
            || (!poll && it.key().startsWith(QLatin1String("poll")))) {
            continue;
        }
        out[it.key()] = v;
    }
    return out;
}

}  // namespace

QString DraftFile::idFromName(const QString& name)
{
    if (!name.endsWith(QLatin1String(".json"), Qt::CaseInsensitive)) {
        return {};
    }
    const QUuid id = QUuid::fromString(name.chopped(5));
    return id.isNull() ? QString() : id.toString(QUuid::WithoutBraces);
}

QString DraftFile::name() const { return id.toUpper() + QStringLiteral(".json"); }

std::optional<DraftFile> DraftFile::read(const QByteArray& bytes)
{
    const QJsonObject o = QJsonDocument::fromJson(bytes).object();
    const int format = o.value(u"format").toInt();
    DraftFile f;
    f.id = QUuid::fromString(o.value(u"id").toString()).toString(QUuid::WithoutBraces);
    f.content = o.value(u"draft").toObject();
    const QDateTime deletedAt = time(o.value(u"deletedAt"));
    f.deleted = deletedAt.isValid() || !o.value(u"draft").isObject();
    f.stamp = deletedAt.isValid() ? deletedAt : time(o.value(u"updatedAt"));
    if (format < 1 || format > kFormat || QUuid::fromString(f.id).isNull() || !f.stamp.isValid()) {
        return std::nullopt;
    }
    return f;
}

std::optional<DraftFile> DraftFile::readEarlier(const QByteArray& bytes)
{
    const QJsonObject o = QJsonDocument::fromJson(bytes).object();
    if (o.contains(u"format") || !o.contains(u"body") || QUuid::fromString(o.value(u"id").toString()).isNull()) {
        return std::nullopt;
    }
    store::Draft d;
    d.id = QUuid::fromString(o.value(u"id").toString()).toString(QUuid::WithoutBraces);
    d.body = o.value(u"body").toString();
    d.spoilerText = o.value(u"spoiler_text").toString();
    d.visibility = o.value(u"visibility").toString(QStringLiteral("public"));
    d.inReplyToId = o.value(u"in_reply_to_id").toString();
    d.extra = o.value(u"extra").toObject();
    d.updatedAt = time(o.value(u"updated_at"));
    if (!d.updatedAt.isValid()) {
        d.updatedAt = QDateTime::currentDateTimeUtc();
    }
    return of(d, {});
}

QByteArray DraftFile::write() const
{
    QJsonObject o{{QStringLiteral("format"), kFormat},
                  {QStringLiteral("id"), id.toUpper()},
                  {QStringLiteral("updatedAt"), time(stamp)}};
    if (deleted) {
        o[u"deletedAt"] = time(stamp);
    } else {
        o[u"draft"] = content;
    }
    // Indented: it is the person's own file, and they may read it.
    return QJsonDocument(o).toJson(QJsonDocument::Indented);
}

DraftFile DraftFile::of(const store::Draft& d, const QJsonObject& known)
{
    DraftFile f;
    f.id = d.id.toLower();
    f.stamp = d.updatedAt;
    QJsonObject& c = f.content = known;
    c[u"text"] = d.body;
    c[u"spoilerText"] = d.spoilerText;
    c[u"visibility"] = d.visibility;
    c[u"sensitive"] = d.extra.value(u"sensitive").toBool();
    setOrDrop(c, QStringLiteral("language"), d.extra.value(u"language").toString());
    setOrDrop(c, QStringLiteral("inReplyToID"), d.inReplyToId);
    const QJsonArray media = array(d.mediaJson);
    QJsonArray ids;
    for (const QJsonValue& m : media) {
        ids.append(m.toObject().value(u"id"));
    }
    c[u"uploadedMediaIDs"] = ids;
    c[u"attachmentsLeftOnDevice"] = d.extra.value(u"attachmentsLeft").toInt();
    const QJsonObject poll = object(d.pollJson);
    c[u"pollOptions"] = poll.value(u"options").toArray();
    c[u"pollMultiple"] = poll.value(u"multiple").toBool();
    c[u"pollHideTotals"] = poll.value(u"hide_totals").toBool();
    if (poll.contains(u"expires_in")) {
        c[u"pollExpiresIn"] = poll.value(u"expires_in");
    } else {
        c.remove(u"pollExpiresIn");
    }
    setOrDrop(c, QStringLiteral("scheduledAt"), d.scheduledAt.isValid() ? time(d.scheduledAt) : QString());
    // Two devices sending it without one would each post a copy.
    c[u"idempotencyKey"] = d.idempotencyKey.isEmpty() ? d.id : d.idempotencyKey;
    c[u"threadSegments"] = d.extra.value(u"threadParts").toArray();
    c[u"isConflictCopy"] = d.extra.value(u"conflictCopy").toBool();
    for (const char* key : {"threadPosition", "threadIndex"}) {
        if (!c.contains(QLatin1String(key))) {
            c[QLatin1String(key)] = 0;
        }
    }
    if (!c.contains(u"marksAsAIGenerated")) {
        c[u"marksAsAIGenerated"] = false;
    }
    c[kOwn] = QJsonObject{{QStringLiteral("extra"), d.extra}, {QStringLiteral("media"), media}};
    return f;
}

store::Draft DraftFile::draft(const QString& accountId, const std::optional<store::Draft>& mine) const
{
    const QJsonObject own = content.value(kOwn).toObject();
    store::Draft d;
    d.id = id;
    d.accountId = accountId;
    d.updatedAt = stamp;
    d.body = content.value(u"text").toString();
    d.spoilerText = content.value(u"spoilerText").toString();
    d.visibility = content.value(u"visibility").toString(QStringLiteral("public"));
    // One this app does not know must not reach more people than was meant.
    if (!QStringList{QStringLiteral("public"), QStringLiteral("unlisted"), QStringLiteral("private"),
                     QStringLiteral("direct")}.contains(d.visibility)) {
        d.visibility = QStringLiteral("private");
    }
    d.inReplyToId = content.value(u"inReplyToID").toString();
    d.scheduledAt = time(content.value(u"scheduledAt"));
    d.idempotencyKey = content.value(u"idempotencyKey").toString();
    if (d.idempotencyKey.isEmpty()) {
        d.idempotencyKey = d.id;
    }

    QJsonObject details;
    for (const QJsonArray& list : {mine ? array(mine->mediaJson) : QJsonArray(), own.value(u"media").toArray()}) {
        for (const QJsonValue& m : list) {
            details[m.toObject().value(u"id").toString()] = m;
        }
    }
    QJsonArray media;
    for (const QJsonValue& m : content.value(u"uploadedMediaIDs").toArray()) {
        media.append(details.value(m.toString()).toObject({{QStringLiteral("id"), m}}));
    }
    d.mediaJson = text(QJsonDocument(media));

    const QJsonArray options = content.value(u"pollOptions").toArray();
    if (!options.isEmpty()) {
        QJsonObject poll{{QStringLiteral("options"), options},
                         {QStringLiteral("multiple"), content.value(u"pollMultiple").toBool()}};
        if (content.value(u"pollExpiresIn").isDouble()) {
            poll[u"expires_in"] = content.value(u"pollExpiresIn");
        }
        if (content.value(u"pollHideTotals").toBool()) {
            poll[u"hide_totals"] = true;
        }
        d.pollJson = text(QJsonDocument(poll));
    }

    // Written by this app elsewhere: all it knew. By another: what this one
    // knew before, corrected by what the file does say.
    d.extra = own.value(u"extra").toObject();
    if (d.extra.isEmpty() && mine && mine->inReplyToId == d.inReplyToId) {
        d.extra = mine->extra;
    }
    setOrDrop(d.extra, QStringLiteral("language"), content.value(u"language").toString());
    d.extra[u"sensitive"] = content.value(u"sensitive").toBool();
    d.extra[u"contentWarning"] = !d.spoilerText.isEmpty();
    d.extra[u"threadParts"] = content.value(u"threadSegments").toArray();
    for (const auto& [key, value] : {std::pair{QStringLiteral("conflictCopy"), content.value(u"isConflictCopy")},
                                     std::pair{QStringLiteral("attachmentsLeft"), content.value(u"attachmentsLeftOnDevice")}}) {
        if (value.toBool() || value.toInt() > 0) {
            d.extra[key] = value;
        } else {
            d.extra.remove(key);
        }
    }
    return d;
}

bool DraftFile::saysTheSameAs(const DraftFile& other) const { return bare(content) == bare(other.content); }

// -- The merge ---------------------------------------------------------------------

namespace {

using Kind = DraftStep::Kind;

DraftStep upload(DraftFile file, const QString& over)
{
    DraftStep s;
    s.kind = Kind::Upload;
    s.id = file.id;
    s.etag = over;
    s.file = std::move(file);
    return s;
}

DraftStep saveHere(const DraftFile& file, const QString& accountId, const std::optional<store::Draft>& mine,
                   const QString& etag)
{
    DraftStep s;
    s.kind = Kind::SaveHere;
    s.id = file.id;
    s.file = file;
    s.draft = file.draft(accountId, mine);
    s.expected = mine ? mine->updatedAt : QDateTime();
    s.etag = etag;
    return s;
}

DraftStep remember(const QString& id, std::optional<DraftAgreed> agreed)
{
    DraftStep s;
    s.kind = Kind::Remember;
    s.id = id;
    s.agreed = std::move(agreed);
    return s;
}

DraftStep removeThere(const DraftFile& file)
{
    DraftStep s;
    s.kind = Kind::RemoveThere;
    s.id = file.id;
    s.file = file;
    return s;
}

DraftSteps bothChanged(const store::Draft& mine, const DraftFile& incoming, const QJsonObject& known,
                       const QString& accountId, const QString& etag)
{
    const DraftFile local = DraftFile::of(mine, known);
    const bool mineIsNewer = local.stamp >= incoming.stamp;
    DraftSteps settle{mineIsNewer ? upload(local, etag) : saveHere(incoming, accountId, mine, etag)};
    if (local.saysTheSameAs(incoming)) {
        return settle;
    }
    // Different words. The newer keeps the draft; the older becomes a copy
    // beside it, here and there. Its own id and its own key: they are two
    // posts now, and with one key the server would swallow the second.
    DraftFile copy = mineIsNewer ? incoming : local;
    copy.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    copy.content[u"idempotencyKey"] = QUuid::createUuid().toString(QUuid::WithoutBraces);
    copy.content[u"isConflictCopy"] = true;
    DraftStep keep = saveHere(copy, accountId, mine, {});
    keep.expected = {};
    settle.prepend(upload(copy, {}));
    settle.prepend(keep);
    return settle;
}

DraftSteps decide(const QString& id, const std::optional<store::Draft>& mine, const DraftRemote* remote,
                  const DraftAgreed* base, const QString& accountId, const QDateTime& now)
{
    const QJsonObject known = base != nullptr ? base->content : QJsonObject();
    const bool changedHere = mine && (base == nullptr || base->deleted || mine->updatedAt != base->stamp);
    const auto expired = [&now](const QDateTime& at) { return at.addDays(kTombstoneDays) < now; };
    const auto tombstone = [&] {
        DraftFile f;
        f.id = id;
        f.stamp = now;
        f.deleted = true;
        return f;
    };

    if (remote == nullptr) {
        // New here; or a file somebody took away by hand, which is not
        // surely meant as a deletion.
        if (mine) {
            return {upload(DraftFile::of(*mine, known), {})};
        }
        return base == nullptr ? DraftSteps() : DraftSteps{remember(id, std::nullopt)};
    }

    if (!remote->file) {
        if (base == nullptr) {
            return {};
        }
        if (mine) {
            return changedHere ? DraftSteps{upload(DraftFile::of(*mine, known), remote->etag)} : DraftSteps();
        }
        DraftFile there;
        there.id = id;
        if (base->deleted) {
            return expired(base->stamp) ? DraftSteps{removeThere(there)} : DraftSteps();
        }
        // Gone here and untouched there: sent or deleted on this device.
        return {upload(tombstone(), remote->etag)};
    }

    const DraftFile& file = *remote->file;
    const bool changedThere = base == nullptr || base->deleted != file.deleted || base->stamp != file.stamp;
    const DraftAgreed agreed{file.stamp, file.deleted, remote->etag, file.content};
    if (file.deleted) {
        if (!mine) {
            return expired(file.stamp) ? DraftSteps{removeThere(file)} : DraftSteps{remember(id, agreed)};
        }
        if (changedHere) {
            return {upload(DraftFile::of(*mine, known), remote->etag)};
        }
        DraftStep s;
        s.kind = Kind::DeleteHere;
        s.id = id;
        s.expected = mine->updatedAt;
        s.file = file;
        s.etag = remote->etag;
        return {s};
    }
    if (!mine) {
        // Deleted here and untouched there is a deletion to pass on; new
        // there, or edited there since, it is a draft.
        return base != nullptr && !base->deleted && !changedThere
            ? DraftSteps{upload(tombstone(), remote->etag)}
            : DraftSteps{saveHere(file, accountId, std::nullopt, remote->etag)};
    }
    if (changedHere && changedThere) {
        return bothChanged(*mine, file, known, accountId, remote->etag);
    }
    if (changedHere) {
        return {upload(DraftFile::of(*mine, known), remote->etag)};
    }
    if (changedThere) {
        return {saveHere(file, accountId, mine, remote->etag)};
    }
    return {remember(id, agreed)};
}

}  // namespace

QList<DraftSteps> planDraftSync(const QList<store::Draft>& here, const QHash<QString, DraftRemote>& there,
                                const DraftLedger& ledger, const QString& accountId, const QDateTime& now)
{
    QHash<QString, store::Draft> mine;
    for (const store::Draft& d : here) {
        mine.insert(d.id.toLower(), d);
    }
    // Sorted, so the same things always make the same plan.
    QStringList ids = mine.keys() + there.keys() + ledger.keys();
    ids.sort();
    ids.removeDuplicates();
    QList<DraftSteps> out;
    for (const QString& id : std::as_const(ids)) {
        const auto local = mine.constFind(id);
        const auto remote = there.constFind(id);
        const auto base = ledger.constFind(id);
        const DraftSteps steps = decide(id, local != mine.cend() ? std::optional(*local) : std::nullopt,
                                        remote != there.cend() ? &*remote : nullptr,
                                        base != ledger.cend() ? &*base : nullptr, accountId, now);
        if (!steps.isEmpty()) {
            out.append(steps);
        }
    }
    return out;
}

}  // namespace aloha::ui
