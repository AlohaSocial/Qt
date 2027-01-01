// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "aloha/models/Relationship.h"
#include "aloha/network/ApiClient.h"

#include <QHash>
#include <QPointer>
#include <functional>
#include <optional>

namespace aloha::ui {

/// The relationship to a person belongs to the signed-in viewer, not to the
/// profile or list displaying them. One store lives with the API client.
class RelationshipStore : public QObject {
    Q_OBJECT
public:
    using Change = std::function<void(models::Relationship&)>;
    using Finished = std::function<void(const network::Result<network::Response>&)>;
    struct Value {
        models::Relationship relationship;
        bool known = false;
    };

    static RelationshipStore* forClient(network::ApiClient*);
    [[nodiscard]] Value value(const QString& id) const;
    /// Sequence each read at dispatch, not at arrival.
    [[nodiscard]] quint64 snapshot() { return ++revision_; }
    void acceptRead(const models::Relationship&, quint64 snapshot);
    void mutate(const QString& id, const network::Endpoint&, Change, QObject* context,
                Finished, bool expectRelationship = true);

Q_SIGNALS:
    void changed(const QString& id);

private:
    struct Pending {
        network::Endpoint endpoint;
        Change change;
        QPointer<QObject> context;
        Finished finished;
        bool expectRelationship;
    };
    struct Entry {
        Value confirmed;
        QList<Pending> pending;
        quint64 revision = 0;
    };
    explicit RelationshipStore(network::ApiClient*);
    void sendNext(const QString& id);
    void reset();
    network::ApiClient* client_;
    QHash<QString, Entry> entries_;
    quint64 revision_ = 0;
    quint64 scope_ = 0;
    quint64 resetRevision_ = 0;
};

} // namespace aloha::ui
