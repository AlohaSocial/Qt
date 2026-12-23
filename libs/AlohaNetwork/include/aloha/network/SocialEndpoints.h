// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// The routes only Nextcloud Social has, for the pages that read and write a
// few fields each (ServerPages). Declared once here, like Endpoint's own —
// 01 §3 — and each with the controller it was read from (nextcloud/social,
// lib/Controller), because their answers and who may call them are the
// server's to say and have been guessed wrong before.
//
// Most take the Social token. Those marked "Nextcloud login" are plain
// Nextcloud routes: a bearer is refused there (401 or 403), and they are sent
// with the app password of "Connect your Nextcloud" (docs/03 §4).

#include "aloha/network/Endpoint.h"

#include <QJsonArray>
#include <QVariantMap>

namespace aloha::network::social {

// -- For you. InterestsController.php ----------------------------------------------
[[nodiscard]] Endpoint interests();                                      // :56
[[nodiscard]] Endpoint resetInterests();                                 // :64
/// learning, paused, languages, noticeAcknowledged: only what is named changes.
[[nodiscard]] Endpoint setInterestSettings(const QVariantMap& changes);  // :75
[[nodiscard]] Endpoint interestSignals(const QJsonArray& events);        // :101
[[nodiscard]] Endpoint lessLikeThis(const QString& statusId);            // :124
[[nodiscard]] Endpoint undoLessLikeThis(const QString& statusId);        // :136

// -- Bluesky. Nextcloud login, all of it. AtprotoAccountController.php,
//    AtprotoFeedsController.php, BlueskyFollowFromController.php ------------
[[nodiscard]] Endpoint blueskyIdentity();                                // Account :81
[[nodiscard]] Endpoint setBlueskyActive(bool active);                    // Account :107
[[nodiscard]] Endpoint setBlueskyPublishBlocks(bool publish);            // Account :133
/// `password`: the person's own Nextcloud password. The route asks for it to
/// be confirmed, which an app password does not do.
[[nodiscard]] Endpoint setBlueskyHandle(const QString& handle, const QString& password);  // Account :254
[[nodiscard]] Endpoint removeBlueskyHandle();                            // Account :276
[[nodiscard]] Endpoint blueskyFollowFrom(const QString& account);        // FollowFrom :50
[[nodiscard]] Endpoint blueskyFeeds();                                   // Feeds :58
[[nodiscard]] Endpoint blueskySuggestedFeeds();                          // Feeds :89
[[nodiscard]] Endpoint saveBlueskyFeed(const QString& feed);             // Feeds :67
[[nodiscard]] Endpoint removeBlueskyFeed(const QString& uri);            // Feeds :76
/// Pages by `max_id`: the answer carries no Link header.
[[nodiscard]] Endpoint blueskyTimeline(const QString& feed);             // Feeds :99
[[nodiscard]] Endpoint blueskyStarterPack(const QString& pack);          // Feeds :119
[[nodiscard]] Endpoint followBlueskyStarterPack(const QString& pack, const QStringList& dids, bool feeds);  // Feeds :131
[[nodiscard]] Endpoint blueskyTrends();                                  // Feeds :140
[[nodiscard]] Endpoint blueskySuggestions();                             // Feeds :149

// -- Discover. DiscoveryController.php. No route makes a starter pack. -----------
/// kind: "image" or "video". Pages by `offset`.
[[nodiscard]] Endpoint popularMedia(const QString& kind, int offset);    // :331
[[nodiscard]] Endpoint starterPacks();                                   // :358
/// {id, name, description, source, curator, url, topic, language, size,
/// accounts: [Account], unresolved: [handle]}
[[nodiscard]] Endpoint starterPack(const QString& slug);                 // :373
/// Answers {followed: [handle]}.
[[nodiscard]] Endpoint followStarterPack(const QString& slug);           // :391

// -- The top of one's profile. DiscoveryController.php. ---------------------------
/// [{id, name, url, statuses_count, last_status_at}], ten at most.
[[nodiscard]] Endpoint featuredTags();                                   // :463
/// A 422 for what is not a hashtag, and for an eleventh.
[[nodiscard]] Endpoint featureTag(const QString& name);                  // :482
[[nodiscard]] Endpoint unfeatureTag(const QString& id);                  // :498
[[nodiscard]] Endpoint featuredTagSuggestions();                         // :518

// -- Collections. CollectionController.php. ---------------------------------------
/// Those of an account the reader may see: [{id, title, description,
/// visibility, size, account, posts: the first few}].
[[nodiscard]] Endpoint collectionsOf(const QString& accountId);          // :221
/// In the owner's order, so it pages by `offset`.
[[nodiscard]] Endpoint collectionItems(const QString& id);               // :157

// -- Bringing things here. MigrationController.php. --------------------------------
/// kind: "archive" (:204), "follows" (:222), "blocks" (:532), "bookmarks"
/// (:542), "domain_blocks" (:552), "mutes" (:562), "lists" (:576) or "posts"
/// (:744). The file is the multipart part `file`; an archive or posts may be
/// 100 MB, a list 10. Answers 202 {import}; 409 while one of its kind runs.
[[nodiscard]] Endpoint importFile(const QString& kind, const QByteArray& content, const QString& name,
                                  bool fetchMedia);
[[nodiscard]] Endpoint importVideo(const QString& url, bool fetchMedia);  // :713
/// {imports: [{id, kind, status, total, done, skipped, failed, report, …}]}
[[nodiscard]] Endpoint imports();                                         // :437
[[nodiscard]] Endpoint dismissImport(const QString& id);                  // :449

// -- Moving. MigrationController.php. ----------------------------------------------
/// {account: {id, acct, name, url, avatar, following: {total, readable},
/// posts: {total, readable}, finishable}}
[[nodiscard]] Endpoint inspectOldAccount(const QString& handle);         // :236
/// Names the old account as an alias and queues the rest: 202 {import}.
[[nodiscard]] Endpoint moveIn(const QString& handle, bool follows, bool posts, bool fetchMedia);  // :260
/// {authorize_url}: where the person tells the old server to move.
[[nodiscard]] Endpoint finishMoveIn(const QString& handle);              // :296
/// {status: none|pending|done|failed, acct, at, code, error}
[[nodiscard]] Endpoint finishMoveInStatus();                             // :316
/// {moved_to, moved_at, can_move_at}, in seconds. Nextcloud login.
[[nodiscard]] Endpoint moveStatus();                                     // :349
/// Tells every follower's server. bluesky: "deactivate" or "keep". Takes the
/// Nextcloud login and the password confirmed.
[[nodiscard]] Endpoint moveAway(const QString& target, const QString& confirm, const QString& bluesky,
                                const QString& password);                // :376
[[nodiscard]] Endpoint undoMove(const QString& password);                // :410, likewise
/// {aliases: [address]}, as do the two after it. Nextcloud login.
[[nodiscard]] Endpoint aliases();                                        // :763
[[nodiscard]] Endpoint addAlias(const QString& alias);                   // :770
[[nodiscard]] Endpoint removeAlias(const QString& alias);                // :779
/// {handles: [handle]}: names to try, from an Instagram archive. Nextcloud login.
[[nodiscard]] Endpoint peopleInArchive(const QByteArray& content, const QString& name);  // :475
/// Up to 25 of them: {checked, found: [{handle, name, url, avatar}]}.
[[nodiscard]] Endpoint findPeople(const QStringList& handles);           // :493
/// {handle, url, text}: this account's own full handle. Nextcloud login.
[[nodiscard]] Endpoint announcement();                                   // :512

/// Deletes the Social account; `confirm` is its handle, not a password.
/// LocalController.php:417, the Nextcloud login. Answers {result: {deleted}}.
[[nodiscard]] Endpoint deleteAccount(const QString& confirm);

// -- About one post -----------------------------------------------------------------
/// Pages by `max_id`, without a Link header.
[[nodiscard]] Endpoint placeTimeline(const QString& placeId);            // PlaceController :84
/// The whole list each time. Answers {tagged_people: [Account]}.
[[nodiscard]] Endpoint tagPeople(const QString& statusId, const QStringList& accounts);  // PixelfedController :321
[[nodiscard]] Endpoint takeMyNameOff(const QString& statusId);           // PixelfedController :343
/// A reply in a conversation the person began, put away or shown again.
[[nodiscard]] Endpoint setReplyHidden(const QString& statusId, bool hidden);  // StatusApiController :1029
/// field: reply_policy (everyone, followers, following, mentioned, nobody) or
/// quote_approval_policy (public, followers, nobody). Answers the post.
[[nodiscard]] Endpoint setInteractionPolicy(const QString& statusId, const QString& field, const QString& value);  // StatusApiController :1130

// -- Held posts. Nextcloud login. ReviewController.php --------------------------
[[nodiscard]] Endpoint heldPosts();                                      // :46
[[nodiscard]] Endpoint withdrawHeldPost(const QString& id);              // :78

// -- An event into the calendar. Nextcloud login. CalendarEventController.php ---
[[nodiscard]] Endpoint importEvent(const QString& statusId);             // :83

// -- The account's own switches ---------------------------------------------------
[[nodiscard]] Endpoint aiContent();                                      // FilterController :73
[[nodiscard]] Endpoint setHideAiContent(bool hide);                      // FilterController :93
[[nodiscard]] Endpoint filesComments();                                  // FileCommentsController :44
[[nodiscard]] Endpoint setFilesComments(bool enabled);                   // FileCommentsController :58
/// from: "all", "following" or "none".
[[nodiscard]] Endpoint directMessages();                                 // DirectMessageSettingsController :44
[[nodiscard]] Endpoint setDirectMessages(const QString& from);           // DirectMessageSettingsController :61
[[nodiscard]] Endpoint notificationDelivery();                           // NotificationController :373
[[nodiscard]] Endpoint setNotificationDelivery(const QVariantMap& changes);  // NotificationController :391
/// Whom the notification policy always lets through: [Account].
[[nodiscard]] Endpoint allowedSenders();                                 // NotificationController :505
[[nodiscard]] Endpoint stopAllowing(const QString& accountId);           // NotificationController :528

// -- Apps with access. Listing takes the token; revoking another app takes
//    the Nextcloud login. AuthorizedAppsController.php ---------------------------
[[nodiscard]] Endpoint authorizedApps();                                 // :49
[[nodiscard]] Endpoint revokeApp(const QString& id);                     // :90

// -- Video channels. There is no route to delete one. ChannelController.php -----
[[nodiscard]] Endpoint channels();                                       // :53
[[nodiscard]] Endpoint createChannel(const QString& handle, const QString& name, const QString& description);  // :69
[[nodiscard]] Endpoint updateChannel(const QString& id, const QString& name, const QString& description);  // :84

// -- Your data out. MigrationController.php -------------------------------------
[[nodiscard]] Endpoint exportAccount();                                  // :96, a ZIP
[[nodiscard]] Endpoint writeArchive();                                   // :132
[[nodiscard]] Endpoint archiveState();                                   // :156
/// kind: following, followers, blocks, mutes, lists, bookmarks, domain_blocks.
[[nodiscard]] Endpoint exportList(const QString& kind);                  // :590, a CSV

// -- Looking back -----------------------------------------------------------------
[[nodiscard]] Endpoint delivery(const QString& statusId);                // StatusApiController :818
/// days: 0 (everything), 30, 90 or 365.
[[nodiscard]] Endpoint statistics(int days, bool fresh = false);         // StatisticsController :62
[[nodiscard]] Endpoint exportStatistics(int days);                       // StatisticsController :102
[[nodiscard]] Endpoint annualReports();                                  // AnnualReportApiController :72
[[nodiscard]] Endpoint markAnnualReportRead(int year);                   // AnnualReportApiController :138
[[nodiscard]] Endpoint onThisDay();                                      // MemoriesController :58
[[nodiscard]] Endpoint recap();                                          // MemoriesController :89
[[nodiscard]] Endpoint setRecap(bool enabled);                           // MemoriesController :114

}  // namespace aloha::network::social
