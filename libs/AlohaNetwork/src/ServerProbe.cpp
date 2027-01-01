// SPDX-License-Identifier: GPL-3.0-or-later
#include "aloha/network/ServerProbe.h"

#include <QJsonArray>
#include <QJsonObject>
#include <QPointer>
#include <QPromise>
#include <QTimer>

#include <memory>

namespace aloha::network {
namespace {

QString hostPart(const QString& value)
{
    const qsizetype slash = value.indexOf(u'/');
    return slash < 0 ? value : value.first(slash);
}

QString pathPart(const QString& value)
{
    const qsizetype slash = value.indexOf(u'/');
    if (slash < 0) {
        return {};
    }
    QString path = value.sliced(slash);
    while (path.endsWith(u'/')) {
        path.chop(1);
    }
    return path;
}

}  // namespace

QString ServerProbe::normaliseInput(const QString& typed)
{
    QString value = typed.trimmed();
    if (value.isEmpty()) {
        return {};
    }
    // "@alice@cloud.example" — take the host.
    if (value.startsWith(u'@')) {
        const qsizetype at = value.lastIndexOf(u'@');
        value = at > 0 ? value.sliced(at + 1) : value.sliced(1);
    }
    // A bare "alice@cloud.example" is a handle too.
    if (const qsizetype at = value.lastIndexOf(u'@');
        at > 0 && !value.contains(QLatin1String("://"))) {
        value = value.sliced(at + 1);
    }
    value.replace(QLatin1String("http://"), QLatin1String(""), Qt::CaseInsensitive);
    value.replace(QLatin1String("https://"), QLatin1String(""), Qt::CaseInsensitive);
    while (value.endsWith(u'/')) {
        value.chop(1);
    }
    const QString host = hostPart(value).toLower();
    if (host.isEmpty() || !host.contains(u'.') || host.contains(u' ')) {
        return {};
    }
    return host + pathPart(value);
}

QList<QUrl> ServerProbe::candidatesFor(const QString& typed)
{
    const QString normalised = normaliseInput(typed);
    if (normalised.isEmpty()) {
        return {};
    }
    const QString host = hostPart(normalised);
    const QString path = pathPart(normalised);

    QList<QUrl> out;
    const auto add = [&out](const QString& url) {
        const QUrl candidate(url);
        if (candidate.isValid() && !out.contains(candidate)) {
            out.append(candidate);
        }
    };

    // 1 — root. Real Mastodon, and Nextcloud Social with the rewrite rules.
    add(QStringLiteral("https://%1/").arg(host));
    // 2 — Nextcloud Social, no rewrite.
    add(QStringLiteral("https://%1/index.php/apps/social/").arg(host));
    // 3 — Nextcloud with pretty URLs and no rewrite.
    add(QStringLiteral("https://%1/apps/social/").arg(host));
    if (!path.isEmpty()) {
        // 4 and 5 — a Nextcloud in a subdirectory.
        add(QStringLiteral("https://%1%2/").arg(host, path));
        add(QStringLiteral("https://%1%2/index.php/apps/social/").arg(host, path));
    }
    return out;
}

ServerProbe::ServerProbe(QNetworkAccessManager* nam, QObject* parent)
    : QObject(parent), nam_(nam)
{
}

QFuture<Result<ServerProbe::Outcome>> ServerProbe::discover(const QString& typed)
{
    auto promise = std::make_shared<QPromise<Result<Outcome>>>();
    promise->start();
    QFuture<Result<Outcome>> future = promise->future();

    const QList<QUrl> candidates = candidatesFor(typed);
    if (candidates.isEmpty()) {
        promise->addResult(std::unexpected(ApiError::transport(
            QStringLiteral("That doesn't look like a server address."))));
        promise->finish();
        return future;
    }

    // Shared across the concurrent probes. The lowest-numbered success wins,
    // so every probe is awaited rather than the first answer taken.
    struct State {
        QList<QUrl> candidates;
        QList<std::optional<models::Instance>> results;
        int outstanding = 0;
        bool settled = false;
    };
    auto state = std::make_shared<State>();
    state->candidates = candidates;
    state->results.resize(candidates.size());
    state->outstanding = static_cast<int>(candidates.size());

    QPointer<ServerProbe> self(this);

    const auto settle = [promise, state, self] {
        if (state->settled) {
            return;
        }
        state->settled = true;

        Outcome outcome;
        for (const QUrl& c : state->candidates) {
            outcome.attempted.append(c.toString());
        }
        for (int i = 0; i < state->results.size(); ++i) {
            if (!state->results[i].has_value()) {
                continue;
            }
            outcome.apiBase  = state->candidates.at(i);
            outcome.instance = *state->results[i];
            outcome.capabilities =
                models::ServerCapabilities::fromInstance(outcome.instance,
                                                          outcome.apiBase);
            promise->addResult(outcome);
            promise->finish();
            return;
        }
        // 03 §2 — a genuine outcome for a self-hoster, and it must not read
        // like a crash. The UI shows what was tried and offers the setup
        // snippet.
        ApiError error = ApiError::transport(
            QStringLiteral("No Mastodon API answered at that address."));
        promise->addResult(std::unexpected(std::move(error)));
        promise->finish();
    };

    for (int i = 0; i < candidates.size(); ++i) {
        auto* client = new ApiClient(this);
        client->setNetworkAccessManager(nam_);
        client->setApiBase(candidates.at(i));

        client->instance().then(this, [state, settle, i, client](
                                          const Result<models::Instance>& r) {
            // A candidate qualifies only when the payload decodes as an
            // Instance with a non-empty domain — a login page that answers
            // 200 with HTML is not a Mastodon API.
            if (r && !(r->domain.isEmpty() && r->title.isEmpty())) {
                state->results[i] = *r;
            }
            client->deleteLater();
            if (--state->outstanding == 0) {
                settle();
            }
        });
    }

    // The total budget is 10 s however many candidates are outstanding.
    QTimer::singleShot(kTotalBudgetMs, this, [settle] { settle(); });
    return future;
}

QFuture<Result<models::ServerCapabilities>>
ServerProbe::detectCapabilities(const QUrl& apiBase, const models::Instance& instance)
{
    auto promise = std::make_shared<QPromise<Result<models::ServerCapabilities>>>();
    promise->start();
    QFuture<Result<models::ServerCapabilities>> future = promise->future();

    auto caps = std::make_shared<models::ServerCapabilities>(
        models::ServerCapabilities::fromInstance(instance, apiBase));

    auto* client = new ApiClient(this);
    client->setNetworkAccessManager(nam_);
    client->setApiBase(apiBase);

    struct Pending {
        int outstanding = 0;
    };
    auto pending = std::make_shared<Pending>();

    const auto finishIfDone = [promise, caps, pending, client] {
        if (--pending->outstanding > 0) {
            return;
        }
        // 02 §3 — the governing rule: a capability that cannot be determined
        // is treated as absent, and the app must be fully usable with every
        // flag false. Nothing below sets a flag on a failed probe.
        client->deleteLater();
        promise->addResult(*caps);
        promise->finish();
    };

    // 1 — nodeinfo, at the true domain root even when the API is not.
    QUrl nodeinfo = apiBase;
    nodeinfo.setPath(QStringLiteral("/.well-known/nodeinfo/2.1"));
    nodeinfo.setQuery(QString());
    ++pending->outstanding;
    client->get(nodeinfo).then(this, [caps, finishIfDone](const Result<Response>& r) {
        if (r) {
            const QJsonObject software = r->object().value(u"software").toObject();
            caps->softwareName = software.value(u"name").toString().toLower();
            caps->softwareVersion = software.value(u"version").toString();
        }
        finishIfDone();
    });

    // 3 — cheap probes for the extension routes that have no announcement.
    // 200 → available; 404 → absent; 401 → available but unauthorised, which
    // is treated as available.
    const auto probeRoute = [&](const Endpoint& endpoint, bool models::ServerCapabilities::*flag) {
        ++pending->outstanding;
        client->send(endpoint).then(this, [caps, flag, finishIfDone](
                                              const Result<Response>& r) {
            if (r || r.error().httpStatus == 401) {
                (*caps).*flag = true;
            }
            finishIfDone();
        });
    };
    probeRoute(Endpoint::statusExtras::continueWatching(),
               &models::ServerCapabilities::watchPositions);

    Endpoint stories;
    stories.path = QStringLiteral("api/v1/stories/carousel");
    probeRoute(stories, &models::ServerCapabilities::stories);

    Endpoint collections;
    collections.path = QStringLiteral("api/v1/collections");
    probeRoute(collections, &models::ServerCapabilities::collections);

    // Aloha's /api/v2/config explicitly advertises its Shorts classification
    // and limits. A successful timeline request alone is no proof: generic
    // Mastodon servers may silently ignore unknown filters.
    Endpoint shortConfig;
    shortConfig.path = QStringLiteral("api/v2/config");
    ++pending->outstanding;
    client->send(shortConfig).then(this, [caps, finishIfDone](const Result<Response>& r) {
        if (r) {
            caps->onlyShortFilter = models::ServerCapabilities::advertisesShortFilter(r->object());
        }
        finishIfDone();
    });

    // 4 — the media narrowings. Mastodon accepts unknown query parameters
    // silently, so absence of a 422 is not proof; the flag is additionally
    // gated on the software name, which nodeinfo supplies above.
    ++pending->outstanding;
    Endpoint narrow = Endpoint::timelines::pub(false, {.onlyVideo = true});
    narrow.paged(1);
    client->send(narrow).then(this, [caps, finishIfDone](const Result<Response>& r) {
        const bool refused = !r && r.error().httpStatus == 422;
        const bool isNextcloud =
            caps->softwareName.contains(QStringLiteral("nextcloud"));
        if (!refused && isNextcloud) {
            caps->onlyVideoFilter = true;
            caps->onlyNewsFilter  = true;
            caps->onlyMediaFilter = true;
        }
        finishIfDone();
    });

    // 02 §3 addition — streaming is probed rather than trusted, because a
    // server advertising a URL its own reverse proxy will not upgrade is
    // common enough in self-hosting that believing it strands people on a
    // dead socket.
    if (caps->streamingUrl.has_value()) {
        QUrl health = *caps->streamingUrl;
        health.setScheme(health.scheme() == QLatin1String("wss")
                             ? QStringLiteral("https")
                             : QStringLiteral("http"));
        health.setPath(QStringLiteral("/api/v1/streaming/health"));
        ++pending->outstanding;
        client->get(health).then(this, [caps, finishIfDone](const Result<Response>& r) {
            if (!r) {
                caps->streamingUrl.reset();
            }
            finishIfDone();
        });
    }

    if (pending->outstanding == 0) {
        promise->addResult(*caps);
        promise->finish();
    }
    return future;
}

}  // namespace aloha::network
