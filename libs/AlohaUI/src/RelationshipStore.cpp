// SPDX-License-Identifier: GPL-3.0-or-later
#include "aloha/ui/RelationshipStore.h"

#include <utility>

namespace aloha::ui {

RelationshipStore* RelationshipStore::forClient(network::ApiClient* client)
{
    if (!client) return nullptr;
    if (auto* existing = client->findChild<RelationshipStore*>(QString(), Qt::FindDirectChildrenOnly)) {
        return existing;
    }
    return new RelationshipStore(client);
}

RelationshipStore::RelationshipStore(network::ApiClient* client) : QObject(client), client_(client)
{
    connect(client, &network::ApiClient::accountContextChanged, this, &RelationshipStore::reset);
}

RelationshipStore::Value RelationshipStore::value(const QString& id) const
{
    const auto it = entries_.constFind(id);
    if (it == entries_.cend()) return {};
    Value result = it->confirmed;
    result.relationship.id = id;
    for (const Pending& pending : it->pending) {
        pending.change(result.relationship);
    }
    return result;
}

void RelationshipStore::acceptRead(const models::Relationship& relationship, quint64 snapshot)
{
    if (relationship.id.isEmpty() || snapshot < resetRevision_) return;
    Entry& entry = entries_[relationship.id];
    // A GET that predates a change must not undo the optimistic result or a
    // later authoritative mutation response, even if it arrives after that response.
    if (!entry.pending.isEmpty() || entry.revision > snapshot) return;
    entry.confirmed = {relationship, true};
    entry.revision = snapshot;
    Q_EMIT changed(relationship.id);
}

void RelationshipStore::mutate(const QString& id, const network::Endpoint& endpoint,
                               Change change, QObject* context, Finished finished,
                               bool expectRelationship)
{
    if (id.isEmpty() || !client_->hasToken()) return;
    Entry& entry = entries_[id];
    entry.confirmed.relationship.id = id;
    const bool start = entry.pending.isEmpty();
    entry.revision = ++revision_;
    entry.pending.append({endpoint, std::move(change), context, std::move(finished), expectRelationship});
    const quint64 scope = scope_;
    QPointer<RelationshipStore> self(this);
    Q_EMIT changed(id);
    if (self && scope == scope_ && start) sendNext(id);
}

void RelationshipStore::sendNext(const QString& id)
{
    const auto it = entries_.constFind(id);
    if (it == entries_.cend() || it->pending.isEmpty()) return;
    const quint64 scope = scope_;
    client_->send(it->pending.front().endpoint).then(this,
        [this, id, scope](const network::Result<network::Response>& result) {
            if (scope != scope_) return;
            auto current = entries_.find(id);
            if (current == entries_.end() || current->pending.isEmpty()) return;
            const Pending completed = current->pending.takeFirst();
            if (result) {
                if (const auto relationship = models::Relationship::fromJson(result->object());
                    completed.expectRelationship && relationship && relationship->id == id) {
                    current->confirmed = {*relationship, true};
                } else {
                    completed.change(current->confirmed.relationship);
                }
            }
            current->revision = ++revision_;
            const bool more = !current->pending.isEmpty();
            QPointer<RelationshipStore> self(this);
            Q_EMIT changed(id);
            if (!self || scope != scope_) return;
            if (completed.context && completed.finished) completed.finished(result);
            if (self && scope == scope_ && more) sendNext(id);
        });
}

void RelationshipStore::reset()
{
    ++scope_;
    resetRevision_ = ++revision_;
    const QStringList ids = entries_.keys();
    entries_.clear();
    QPointer<RelationshipStore> self(this);
    for (const QString& id : ids) {
        Q_EMIT changed(id);
        if (!self) break;
    }
}

} // namespace aloha::ui
