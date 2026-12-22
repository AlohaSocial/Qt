// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// G19, G55 — 24-hour stories (Nextcloud Social's "shorts" of a day): the
// rail of people with stories, the player's story list per person, seen
// marking, and posting one's own from a file. 06 §6.

#include "aloha/network/ApiClient.h"
#include "aloha/network/MediaUploader.h"
#include "aloha/ui/StoryAnswers.h"

#include <QDateTime>
#include <QObject>
#include <QVariantList>

namespace aloha::ui {

class StoriesController : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool available READ available NOTIFY changed)
    /// [{accountId, name, avatar, initials, hue, own, unseen, stories: [{id,
    /// url, preview, video, caption, duration, seen, views, expires}]}] —
    /// the reader's own first, then in the order the server gave.
    Q_PROPERTY(QVariantList rail READ rail NOTIFY changed)
    Q_PROPERTY(bool loading READ loading NOTIFY changed)
    Q_PROPERTY(bool posting READ posting NOTIFY changed)
    /// Reactions, replies, and who watched one's own.
    Q_PROPERTY(StoryAnswers* answers READ answers CONSTANT)

public:
    explicit StoriesController(QObject* parent = nullptr);
    void configure(network::ApiClient*, network::MediaUploader*, bool available,
                   const QString& selfAccountId);

    [[nodiscard]] bool available() const { return available_; }
    [[nodiscard]] StoryAnswers* answers() { return &answers_; }
    [[nodiscard]] QVariantList rail() const { return rail_; }
    [[nodiscard]] bool loading() const { return loading_; }
    [[nodiscard]] bool posting() const { return posting_; }

    Q_INVOKABLE void refresh();
    Q_INVOKABLE void markSeen(const QString& storyId);
    /// Ends one's own story early (DELETE, falling back to self-expire).
    Q_INVOKABLE void remove(const QString& storyId);
    /// G55 — a picture or a video up to 30 s from a file; duration 3–30 s.
    /// `description` is for people who can't see it; the caption when empty.
    Q_INVOKABLE void post(const QUrl& localFile, const QString& caption, int durationSeconds,
                          const QString& description = {});

    /// The same for a picture drawn here (a QImage): words on a ground, or a
    /// photo with its stickers.
    Q_INVOKABLE void postPicture(const QVariant& image, const QString& caption, int durationSeconds,
                                 const QString& description);

    /// Pure: the carousel in either shape (a flat list of stories carrying
    /// their account, or Pixelfed's nodes) grouped by account, expired ones
    /// gone. Exposed for tests.
    [[nodiscard]] static QVariantList group(const QJsonValue& carousel, const QString& self,
                                            const QDateTime& now);

Q_SIGNALS:
    void changed();
    void message(const QString& text);
    /// The upload is over; false when it is not up.
    void posted(bool up);

private:
    network::ApiClient* client_ = nullptr;
    network::MediaUploader* uploader_ = nullptr;
    StoryAnswers answers_;
    QString self_;
    QVariantList rail_;
    bool available_ = false;
    bool loading_ = false;
    bool posting_ = false;
    int generation_ = 0;
};

}  // namespace aloha::ui
