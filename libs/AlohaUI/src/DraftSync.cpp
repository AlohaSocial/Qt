// SPDX-License-Identifier: GPL-3.0-or-later
#include "aloha/ui/DraftSync.h"

#include <QGuiApplication>
#include <QJsonDocument>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QScopedValueRollback>
#include <QSettings>
#include <QSet>
#include <QXmlStreamReader>
#include <deque>

namespace aloha::ui {
namespace {

const QString kParent = QStringLiteral("Aloha Social");
const QString kFolder = QStringLiteral("Aloha Social/Drafts");
/// Coming back to the window twice in a minute need not ask twice.
constexpr int kOftenEnoughSecs = 60;

QString ledgerKey(const QString& accountId) { return QStringLiteral("accounts/%1/draftSync").arg(accountId); }

DraftLedger readLedger(const QString& accountId)
{
    DraftLedger out;
    const QJsonObject o = QJsonDocument::fromJson(QSettings().value(ledgerKey(accountId)).toByteArray()).object();
    for (auto it = o.begin(); it != o.end(); ++it) {
        const QJsonObject e = it.value().toObject();
        out.insert(it.key(), {QDateTime::fromString(e.value(u"stamp").toString(), Qt::ISODateWithMs),
                              e.value(u"deleted").toBool(), e.value(u"etag").toString(),
                              e.value(u"content").toObject()});
    }
    return out;
}

/// Name and etag of each file in a PROPFIND answer.
QHash<QString, QString> readFolder(const QByteArray& xml)
{
    QHash<QString, QString> out;
    QXmlStreamReader reader(xml);
    QString href;
    QString etag;
    while (!reader.atEnd()) {
        reader.readNext();
        if (reader.isStartElement() && reader.name() == QLatin1String("href")) {
            href = QUrl::fromPercentEncoding(reader.readElementText().toUtf8());
        } else if (reader.isStartElement() && reader.name() == QLatin1String("getetag")) {
            etag = reader.readElementText().trimmed();
        } else if (reader.isEndElement() && reader.name() == QLatin1String("response")) {
            if (!href.endsWith(u'/')) {
                out.insert(href.section(u'/', -1), etag);
            }
            href.clear();
            etag.clear();
        }
    }
    return out;
}

}  // namespace

struct DraftSync::Run {
    /// Everything a run waits for hangs on this: it goes with the run.
    QObject context;
    struct File {
        QString id;
        QString name;
        QString etag;
    };
    std::deque<File> toRead;
    QHash<QString, DraftRemote> there;
    QSet<QString> leaveAlone;
    /// Files in this app's earlier format, removed once written anew.
    QHash<QString, QString> earlier;
    std::deque<DraftSteps> steps;
    int failures = 0;
};

DraftSync::DraftSync(QNetworkAccessManager* nam, QObject* parent) : QObject(parent), nam_(nam)
{
    soon_.setSingleShot(true);
    soon_.setInterval(3000);
    connect(&soon_, &QTimer::timeout, this, &DraftSync::sync);
    if (auto* app = qobject_cast<QGuiApplication*>(QCoreApplication::instance())) {
        connect(app, &QGuiApplication::applicationStateChanged, this, [this](Qt::ApplicationState state) {
            if (state == Qt::ApplicationActive
                && (!lastSynced_.isValid() || lastSynced_.secsTo(QDateTime::currentDateTimeUtc()) > kOftenEnoughSecs)) {
                sync();
            }
        });
    }
}

DraftSync::~DraftSync() = default;

void DraftSync::setAccount(const QString& accountId, store::DraftRepository* drafts, const Request& request)
{
    soon_.stop();
    run_.reset();
    again_ = false;
    if (drafts_ != nullptr) {
        disconnect(drafts_, nullptr, this, nullptr);
    }
    accountId_ = accountId;
    drafts_ = accountId.isEmpty() ? nullptr : drafts;
    request_ = request;
    ledger_ = accountId.isEmpty() ? DraftLedger() : readLedger(accountId);
    error_.clear();
    lastSynced_ = {};
    if (drafts_ != nullptr) {
        connect(drafts_, &store::DraftRepository::changed, this, [this](const QString& account) {
            if (account != accountId_ || writing_) {
                return;
            }
            if (run_ != nullptr) {
                again_ = true;
            } else {
                soon_.start();
            }
        });
    }
    Q_EMIT changed();
    sync();
}

void DraftSync::forget(const QString& accountId) { QSettings().remove(ledgerKey(accountId)); }

void DraftSync::storeLedger() const
{
    QJsonObject o;
    for (auto it = ledger_.cbegin(); it != ledger_.cend(); ++it) {
        o[it.key()] = QJsonObject{{QStringLiteral("stamp"), it->stamp.toUTC().toString(Qt::ISODateWithMs)},
                                  {QStringLiteral("deleted"), it->deleted},
                                  {QStringLiteral("etag"), it->etag},
                                  {QStringLiteral("content"), it->content}};
    }
    QSettings().setValue(ledgerKey(accountId_), QJsonDocument(o).toJson(QJsonDocument::Compact));
}

void DraftSync::send(const QByteArray& verb, const QString& path, const QByteArray& body,
                     const QList<std::pair<QByteArray, QByteArray>>& headers, const Then& then)
{
    QNetworkRequest request = request_(path);
    for (const auto& [name, value] : headers) {
        request.setRawHeader(name, value);
    }
    if (!body.isEmpty()) {
        request.setHeader(QNetworkRequest::ContentTypeHeader,
                          verb == "PUT" ? QStringLiteral("application/json") : QStringLiteral("application/xml"));
    }
    QNetworkReply* reply = verb == "GET"      ? nam_->get(request)
                         : verb == "PUT"      ? nam_->put(request, body)
                         : verb == "DELETE"   ? nam_->deleteResource(request)
                                              : nam_->sendCustomRequest(request, verb, body);
    connect(reply, &QNetworkReply::finished, reply, &QObject::deleteLater);
    connect(reply, &QNetworkReply::finished, &run_->context, [reply, then] {
        then(reply, reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt());
    });
}

void DraftSync::sync()
{
    if (drafts_ == nullptr || accountId_.isEmpty()) {
        return;
    }
    if (run_ != nullptr) {
        again_ = true;
        return;
    }
    soon_.stop();
    run_ = std::make_unique<Run>();
    Q_EMIT changed();
    list(false);
}

void DraftSync::list(bool folderMade)
{
    send("PROPFIND", kFolder,
         "<?xml version=\"1.0\"?><d:propfind xmlns:d=\"DAV:\"><d:prop><d:getetag/></d:prop></d:propfind>",
         {{"Depth", "1"}}, [this, folderMade](QNetworkReply* reply, int status) {
        if (status == 404 && !folderMade) {
            send("MKCOL", kParent, {}, {}, [this](QNetworkReply*, int) {
                send("MKCOL", kFolder, {}, {}, [this](QNetworkReply*, int) { list(true); });
            });
            return;
        }
        if (status != 207) {
            // Not an empty folder: taken for one, every draft would look
            // as if it had been removed there.
            finish(status == 401 ? tr("Your Nextcloud connection has expired. Reconnect it in Settings.")
                                 : tr("Drafts couldn't be synced with your Nextcloud. They'll be tried again."));
            return;
        }
        const QHash<QString, QString> files = readFolder(reply->readAll());
        for (auto it = files.cbegin(); it != files.cend(); ++it) {
            // Anything else in the folder is not this app's to touch.
            const QString id = DraftFile::idFromName(it.key());
            if (id.isEmpty()) {
                continue;
            }
            const auto known = ledger_.constFind(id);
            const bool canonical = it.key() == id.toUpper() + QStringLiteral(".json");
            if (canonical && known != ledger_.cend() && !it->isEmpty() && known->etag == *it) {
                run_->there.insert(id, {*it, std::nullopt});
            } else {
                run_->toRead.push_back({id, it.key(), *it});
            }
        }
        readNext();
    });
}

void DraftSync::readNext()
{
    if (run_->toRead.empty()) {
        carryOut();
        return;
    }
    const Run::File file = run_->toRead.front();
    run_->toRead.pop_front();
    send("GET", kFolder + u'/' + file.name, {}, {}, [this, file](QNetworkReply* reply, int status) {
        if (status == 404) {
            // Gone since the listing; the next run sees what became of it.
            run_->leaveAlone.insert(file.id);
        } else if (status != 200) {
            finish(tr("Drafts couldn't be synced with your Nextcloud. They'll be tried again."));
            return;
        } else {
            const QByteArray bytes = reply->readAll();
            const auto draft = DraftFile::read(bytes);
            const auto earlier = draft ? std::nullopt : DraftFile::readEarlier(bytes);
            if (draft && draft->id == file.id) {
                run_->there.insert(file.id, {file.etag, draft});
            } else if (earlier && earlier->id == file.id) {
                run_->earlier.insert(file.id, file.name);
                if (!drafts_->get(file.id) && !ledger_.contains(file.id)) {
                    const QScopedValueRollback guard(writing_, true);
                    drafts_->saveSynced(earlier->draft(accountId_, std::nullopt), {});
                }
            } else {
                run_->leaveAlone.insert(file.id);
            }
        }
        readNext();
    });
}

void DraftSync::carryOut()
{
    if (openDraft_) {
        const QString open = openDraft_().toLower();
        if (!open.isEmpty()) {
            run_->leaveAlone.insert(open);
        }
    }
    QList<store::Draft> here = drafts_->drafts(accountId_);
    DraftLedger ledger = ledger_;
    for (const QString& id : std::as_const(run_->leaveAlone)) {
        here.removeIf([&id](const store::Draft& d) { return d.id.toLower() == id; });
        run_->there.remove(id);
        ledger.remove(id);
    }
    const QList<DraftSteps> plan = planDraftSync(here, run_->there, ledger, accountId_, QDateTime::currentDateTimeUtc());
    run_->steps.assign(plan.cbegin(), plan.cend());
    next();
}

void DraftSync::agree(const QString& id, const std::optional<DraftAgreed>& agreed)
{
    if (agreed) {
        ledger_.insert(id, *agreed);
    } else {
        ledger_.remove(id);
    }
}

void DraftSync::next()
{
    while (!run_->steps.empty() && run_->steps.front().isEmpty()) {
        run_->steps.pop_front();
    }
    if (run_->steps.empty()) {
        finish(run_->failures > 0 ? tr("Some drafts couldn't be synced. They'll be tried again.") : QString());
        return;
    }
    const DraftStep step = run_->steps.front().takeFirst();
    // What could not be done ends this draft's steps and is tried again
    // next time: the ledger only ever says what really happened.
    const auto failed = [this] {
        ++run_->failures;
        run_->steps.pop_front();
        next();
    };
    const DraftAgreed agreed{step.file.stamp, step.file.deleted, step.etag, step.file.content};
    const QScopedValueRollback guard(writing_, true);
    switch (step.kind) {
    case DraftStep::Kind::SaveHere:
        if (!drafts_->saveSynced(step.draft, step.expected)) {
            failed();
            return;
        }
        agree(step.id, agreed);
        next();
        return;
    case DraftStep::Kind::DeleteHere:
        if (!drafts_->removeSynced(step.id, step.expected)) {
            failed();
            return;
        }
        agree(step.id, agreed);
        next();
        return;
    case DraftStep::Kind::Remember:
        agree(step.id, step.agreed);
        next();
        return;
    case DraftStep::Kind::RemoveThere:
        send("DELETE", kFolder + u'/' + step.file.name(), {}, {}, [this, step, failed](QNetworkReply*, int status) {
            if (status != 204 && status != 200 && status != 404) {
                failed();
                return;
            }
            agree(step.id, std::nullopt);
            next();
        });
        return;
    case DraftStep::Kind::Upload: {
        // Only over the file this was decided on: another device may have
        // written a newer one while this run was under way.
        const std::pair<QByteArray, QByteArray> over =
            step.etag.isEmpty() ? std::pair<QByteArray, QByteArray>{"If-None-Match", "*"}
                                : std::pair<QByteArray, QByteArray>{"If-Match", step.etag.toUtf8()};
        send("PUT", kFolder + u'/' + step.file.name(), step.file.write(), {over},
             [this, step, agreed, failed](QNetworkReply* reply, int status) {
            if (status < 200 || status >= 300) {
                failed();
                return;
            }
            DraftAgreed now = agreed;
            now.etag = QString::fromUtf8(reply->rawHeader("ETag"));
            agree(step.id, now);
            const QString old = run_->earlier.take(step.id);
            if (!old.isEmpty() && old != step.file.name()) {
                send("DELETE", kFolder + u'/' + old, {}, {}, [this](QNetworkReply*, int) { next(); });
                return;
            }
            next();
        });
        return;
    }
    }
}

void DraftSync::finish(const QString& error)
{
    storeLedger();
    error_ = error;
    if (error.isEmpty()) {
        lastSynced_ = QDateTime::currentDateTimeUtc();
    }
    // Not under its own feet: this runs inside one of the run's answers.
    QTimer::singleShot(0, &run_->context, [this] {
        run_.reset();
        if (std::exchange(again_, false)) {
            soon_.start();
        }
        Q_EMIT changed();
    });
}

}  // namespace aloha::ui
