// SPDX-License-Identifier: GPL-3.0-or-later
#include "aloha/platform/Icons.h"

#include <QPainter>

namespace aloha::platform {

const QList<IconSpec>& iconTable()
{
    // Fluent codepoints from learn.microsoft.com "Segoe Fluent Icons font"
    // (December 2026). Theme names exist in adwaita-icon-theme and/or
    // breeze-icons; Qt's lookup also strips trailing "-symbolic" parts.
    static const QList<IconSpec> table{
        {QStringLiteral("home"), QStringLiteral("house"), 0xE80F,
         {QStringLiteral("go-home-symbolic"), QStringLiteral("go-home")}, QStringLiteral("⌂")},
        {QStringLiteral("activities"), QStringLiteral("bell"), 0xEA8F,
         {QStringLiteral("preferences-system-notifications-symbolic"), QStringLiteral("notifications"),
          QStringLiteral("notification-symbolic")}, QStringLiteral("⚑")},
        {QStringLiteral("photos"), QStringLiteral("photo"), 0xEB9F,
         {QStringLiteral("image-x-generic-symbolic"), QStringLiteral("image-x-generic")}, QStringLiteral("▣")},
        {QStringLiteral("videos"), QStringLiteral("play.rectangle"), 0xE714,
         {QStringLiteral("video-x-generic-symbolic"), QStringLiteral("video-x-generic")}, QStringLiteral("▶")},
        {QStringLiteral("shorts"), QStringLiteral("play.square.stack"), 0xE786,
         {QStringLiteral("camera-video-symbolic"), QStringLiteral("camera-video")}, QStringLiteral("↓")},
        {QStringLiteral("audio"), QStringLiteral("music.note"), 0xEC4F,
         {QStringLiteral("audio-x-generic-symbolic"), QStringLiteral("audio-x-generic")}, QStringLiteral("♪")},
        {QStringLiteral("search"), QStringLiteral("magnifyingglass"), 0xE721,
         {QStringLiteral("system-search-symbolic"), QStringLiteral("edit-find-symbolic"), QStringLiteral("search")},
         QStringLiteral("⌕")},
        {QStringLiteral("messages"), QStringLiteral("envelope"), 0xE715,
         {QStringLiteral("mail-unread-symbolic"), QStringLiteral("mail-message")}, QStringLiteral("✉")},
        {QStringLiteral("lists"), QStringLiteral("list.bullet"), 0xE8FD,
         {QStringLiteral("view-list-bullet-symbolic"), QStringLiteral("view-list-symbolic"),
          QStringLiteral("view-list-details")}, QStringLiteral("☰")},
        {QStringLiteral("news"), QStringLiteral("newspaper"), 0xE8A5,
         {QStringLiteral("x-office-document-symbolic"), QStringLiteral("view-readermode")}, QStringLiteral("▤")},
        {QStringLiteral("settings"), QStringLiteral("gearshape"), 0xE713,
         {QStringLiteral("emblem-system-symbolic"), QStringLiteral("preferences-system-symbolic"),
          QStringLiteral("configure")}, QStringLiteral("⚙")},
        {QStringLiteral("reply"), QStringLiteral("arrowshape.turn.up.left"), 0xE8CA,
         {QStringLiteral("mail-reply-sender-symbolic"), QStringLiteral("mail-reply-sender")}, QStringLiteral("↩")},
        {QStringLiteral("boost"), QStringLiteral("arrow.2.squarepath"), 0xE8EE,
         {QStringLiteral("media-playlist-repeat-symbolic"), QStringLiteral("media-playlist-repeat")},
         QStringLiteral("↻")},
        {QStringLiteral("like"), QStringLiteral("star"), 0xE734,
         {QStringLiteral("non-starred-symbolic"), QStringLiteral("rating-unrated")}, QStringLiteral("☆")},
        {QStringLiteral("like-filled"), QStringLiteral("star.fill"), 0xE735,
         {QStringLiteral("starred-symbolic"), QStringLiteral("rating")}, QStringLiteral("★")},
        {QStringLiteral("bookmark"), QStringLiteral("bookmark"), 0xE8A4,
         {QStringLiteral("bookmark-new-symbolic"), QStringLiteral("bookmark-new")}, QStringLiteral("⚑")},
        {QStringLiteral("bookmark-filled"), QStringLiteral("bookmark.fill"), 0xE8A4,
         {QStringLiteral("user-bookmarks-symbolic"), QStringLiteral("bookmarks")}, QStringLiteral("⚑")},
        {QStringLiteral("more"), QStringLiteral("ellipsis"), 0xE712,
         {QStringLiteral("view-more-horizontal-symbolic"), QStringLiteral("view-more-symbolic"),
          QStringLiteral("overflow-menu")}, QStringLiteral("⋯")},
        {QStringLiteral("sleep"), QStringLiteral("moon.zzz.fill"), 0xE708,
         {QStringLiteral("weather-clear-night-symbolic"), QStringLiteral("weather-clear-night")},
         QStringLiteral("☾")},
        {QStringLiteral("close"), QStringLiteral("xmark"), 0xE711,
         {QStringLiteral("window-close-symbolic"), QStringLiteral("window-close")}, QStringLiteral("✕")},
        {QStringLiteral("check"), QStringLiteral("checkmark"), 0xE73E,
         {QStringLiteral("object-select-symbolic"), QStringLiteral("dialog-ok")}, QStringLiteral("✓")},
        {QStringLiteral("back"), QStringLiteral("chevron.left"), 0xE76B,
         {QStringLiteral("go-previous-symbolic"), QStringLiteral("go-previous")}, QStringLiteral("‹")},
        {QStringLiteral("forward"), QStringLiteral("chevron.right"), 0xE76C,
         {QStringLiteral("go-next-symbolic"), QStringLiteral("go-next")}, QStringLiteral("›")},
        {QStringLiteral("add"), QStringLiteral("plus"), 0xE710,
         {QStringLiteral("list-add-symbolic"), QStringLiteral("list-add")}, QStringLiteral("+")},
        {QStringLiteral("edit"), QStringLiteral("pencil"), 0xE70F,
         {QStringLiteral("document-edit-symbolic"), QStringLiteral("document-edit")}, QStringLiteral("✎")},
        {QStringLiteral("warning"), QStringLiteral("exclamationmark.triangle"), 0xE7BA,
         {QStringLiteral("dialog-warning-symbolic"), QStringLiteral("dialog-warning")}, QStringLiteral("⚠")},
        {QStringLiteral("info"), QStringLiteral("info.circle"), 0xE946,
         {QStringLiteral("dialog-information-symbolic"), QStringLiteral("dialog-information")},
         QStringLiteral("ⓘ")},
        {QStringLiteral("lock"), QStringLiteral("lock"), 0xE72E,
         {QStringLiteral("changes-prevent-symbolic"), QStringLiteral("object-locked")}, QStringLiteral("⚿")},
        {QStringLiteral("copy"), QStringLiteral("doc.on.doc"), 0xE8C8,
         {QStringLiteral("edit-copy-symbolic"), QStringLiteral("edit-copy")}, QStringLiteral("⧉")},
        {QStringLiteral("refresh"), QStringLiteral("arrow.clockwise"), 0xE72C,
         {QStringLiteral("view-refresh-symbolic"), QStringLiteral("view-refresh")}, QStringLiteral("⟳")},
        {QStringLiteral("report"), QStringLiteral("flag"), 0xE7C1,
         {QStringLiteral("flag-symbolic"), QStringLiteral("flag"), QStringLiteral("dialog-warning-symbolic")},
         QStringLiteral("⚑")},
        {QStringLiteral("block"), QStringLiteral("nosign"), 0xE733,
         {QStringLiteral("action-unavailable-symbolic"), QStringLiteral("dialog-cancel")}, QStringLiteral("⊘")},
        {QStringLiteral("mute"), QStringLiteral("speaker.slash"), 0xE74F,
         {QStringLiteral("audio-volume-muted-symbolic"), QStringLiteral("audio-volume-muted")},
         QStringLiteral("⊘")},
        {QStringLiteral("clock"), QStringLiteral("clock"), 0xE917,
         {QStringLiteral("alarm-symbolic"), QStringLiteral("chronometer"), QStringLiteral("clock")},
         QStringLiteral("⏱")},
        {QStringLiteral("pin"), QStringLiteral("pin"), 0xE718,
         {QStringLiteral("view-pin-symbolic"), QStringLiteral("pin")}, QStringLiteral("▴")},
        {QStringLiteral("share"), QStringLiteral("square.and.arrow.up"), 0xE72D,
         {QStringLiteral("send-to-symbolic"), QStringLiteral("emblem-shared-symbolic"),
          QStringLiteral("document-share")}, QStringLiteral("↗")},
        {QStringLiteral("link"), QStringLiteral("link"), 0xE71B,
         {QStringLiteral("insert-link-symbolic"), QStringLiteral("insert-link")}, QStringLiteral("⛓")},
        {QStringLiteral("external"), QStringLiteral("arrow.up.right.square"), 0xE8A7,
         {QStringLiteral("external-link-symbolic"), QStringLiteral("document-open-symbolic"),
          QStringLiteral("internet-services")}, QStringLiteral("↗")},
        {QStringLiteral("attach"), QStringLiteral("paperclip"), 0xE723,
         {QStringLiteral("mail-attachment-symbolic"), QStringLiteral("mail-attachment")}, QStringLiteral("📎")},
        {QStringLiteral("image"), QStringLiteral("photo.badge.plus"), 0xEB9F,
         {QStringLiteral("insert-image-symbolic"), QStringLiteral("insert-image")}, QStringLiteral("▣")},
        {QStringLiteral("emoji"), QStringLiteral("face.smiling"), 0xE76E,
         {QStringLiteral("face-smile-symbolic"), QStringLiteral("face-smile")}, QStringLiteral("☺")},
        {QStringLiteral("send"), QStringLiteral("paperplane"), 0xE724,
         {QStringLiteral("document-send-symbolic"), QStringLiteral("mail-send")}, QStringLiteral("➤")},
        {QStringLiteral("globe"), QStringLiteral("globe"), 0xE774,
         {QStringLiteral("web-browser-symbolic"), QStringLiteral("globe")}, QStringLiteral("◍")},
        {QStringLiteral("people"), QStringLiteral("person.2"), 0xE716,
         {QStringLiteral("system-users-symbolic"), QStringLiteral("group")}, QStringLiteral("☺")},
        {QStringLiteral("person"), QStringLiteral("person"), 0xE77B,
         {QStringLiteral("avatar-default-symbolic"), QStringLiteral("user")}, QStringLiteral("☺")},
        {QStringLiteral("hashtag"), QStringLiteral("number"), 0xE8EC,
         {QStringLiteral("tag-symbolic"), QStringLiteral("tag")}, QStringLiteral("#")},
        {QStringLiteral("poll"), QStringLiteral("chart.bar.xaxis"), 0xE9D2,
         {QStringLiteral("view-list-bullet-symbolic"), QStringLiteral("office-chart-bar")},
         QStringLiteral("☰")},
        {QStringLiteral("camera"), QStringLiteral("camera"), 0xE722,
         {QStringLiteral("camera-photo-symbolic"), QStringLiteral("camera-photo")}, QStringLiteral("◉")},
        {QStringLiteral("microphone"), QStringLiteral("mic"), 0xE720,
         {QStringLiteral("audio-input-microphone-symbolic"), QStringLiteral("audio-input-microphone")},
         QStringLiteral("◉")},
        {QStringLiteral("play"), QStringLiteral("play.fill"), 0xE768,
         {QStringLiteral("media-playback-start-symbolic"), QStringLiteral("media-playback-start")},
         QStringLiteral("▶")},
        {QStringLiteral("pause"), QStringLiteral("pause.fill"), 0xE769,
         {QStringLiteral("media-playback-pause-symbolic"), QStringLiteral("media-playback-pause")},
         QStringLiteral("⏸")},
        {QStringLiteral("volume"), QStringLiteral("speaker.wave.2"), 0xE767,
         {QStringLiteral("audio-volume-high-symbolic"), QStringLiteral("audio-volume-high")},
         QStringLiteral("♪")},
        {QStringLiteral("volume-off"), QStringLiteral("speaker.slash"), 0xE74F,
         {QStringLiteral("audio-volume-muted-symbolic"), QStringLiteral("audio-volume-muted")},
         QStringLiteral("⊘")},
        {QStringLiteral("fullscreen"), QStringLiteral("arrow.up.left.and.arrow.down.right"), 0xE740,
         {QStringLiteral("view-fullscreen-symbolic"), QStringLiteral("view-fullscreen")}, QStringLiteral("⤢")},
        {QStringLiteral("download"), QStringLiteral("arrow.down.circle"), 0xE896,
         {QStringLiteral("folder-download-symbolic"), QStringLiteral("download")}, QStringLiteral("↓")},
        {QStringLiteral("trash"), QStringLiteral("trash"), 0xE74D,
         {QStringLiteral("user-trash-symbolic"), QStringLiteral("edit-delete")}, QStringLiteral("✕")},
        {QStringLiteral("filter"), QStringLiteral("line.3.horizontal.decrease.circle"), 0xE71C,
         {QStringLiteral("funnel-symbolic"), QStringLiteral("view-filter")}, QStringLiteral("⧩")},
        {QStringLiteral("eye"), QStringLiteral("eye"), 0xE890,
         {QStringLiteral("view-reveal-symbolic"), QStringLiteral("view-visible")}, QStringLiteral("◉")},
        {QStringLiteral("eye-off"), QStringLiteral("eye.slash"), 0xED1A,
         {QStringLiteral("view-conceal-symbolic"), QStringLiteral("view-hidden")}, QStringLiteral("○")},
        {QStringLiteral("sidebar"), QStringLiteral("sidebar.left"), 0xE90C,
         {QStringLiteral("sidebar-show-symbolic"), QStringLiteral("sidebar-expand-left")}, QStringLiteral("▥")},
        {QStringLiteral("compose"), QStringLiteral("square.and.pencil"), 0xE70F,
         {QStringLiteral("document-edit-symbolic"), QStringLiteral("document-new")}, QStringLiteral("✎")},
        {QStringLiteral("menu"), QStringLiteral("line.3.horizontal"), 0xE700,
         {QStringLiteral("open-menu-symbolic"), QStringLiteral("application-menu")}, QStringLiteral("☰")},
        {QStringLiteral("translate"), QStringLiteral("character.bubble"), 0xF2B7,
         {QStringLiteral("preferences-desktop-locale-symbolic"), QStringLiteral("languages")},
         QStringLiteral("文")},
        {QStringLiteral("quote"), QStringLiteral("quote.opening"), 0xE9B2,
         {QStringLiteral("format-text-blockquote-symbolic"), QStringLiteral("format-text-blockquote")},
         QStringLiteral("❝")},
        {QStringLiteral("calendar"), QStringLiteral("calendar"), 0xE787,
         {QStringLiteral("x-office-calendar-symbolic"), QStringLiteral("view-calendar")}, QStringLiteral("▦")},
        {QStringLiteral("chart"), QStringLiteral("chart.xyaxis.line"), 0xE9D2,
         {QStringLiteral("utilities-system-monitor-symbolic"), QStringLiteral("office-chart-line")},
         QStringLiteral("▤")},
        {QStringLiteral("at"), QStringLiteral("at"), 0xE77B,
         {QStringLiteral("mail-message-new-symbolic"), QStringLiteral("im-user")}, QStringLiteral("@")},
        {QStringLiteral("minimize"), QStringLiteral("minus"), 0xE921,
         {QStringLiteral("window-minimize-symbolic"), QStringLiteral("window-minimize")}, QStringLiteral("–")},
        {QStringLiteral("maximize"), QStringLiteral("arrow.up.left.and.arrow.down.right"), 0xE922,
         {QStringLiteral("window-maximize-symbolic"), QStringLiteral("window-maximize")}, QStringLiteral("▢")},
        {QStringLiteral("restore"), QStringLiteral("arrow.down.right.and.arrow.up.left"), 0xE923,
         {QStringLiteral("window-restore-symbolic"), QStringLiteral("window-restore")}, QStringLiteral("❐")},
        {QStringLiteral("help"), QStringLiteral("questionmark.circle"), 0xF142,
         {QStringLiteral("help-about-symbolic"), QStringLiteral("help-contents")}, QStringLiteral("?")},
    };
    return table;
}

const IconSpec* iconSpec(const QString& name)
{
    for (const IconSpec& spec : iconTable()) {
        if (spec.name == name) {
            return &spec;
        }
    }
    return nullptr;
}

QImage toTemplate(const QImage& source)
{
    if (source.isNull()) {
        return {};
    }
    QImage out = source.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    QPainter painter(&out);
    painter.setCompositionMode(QPainter::CompositionMode_SourceIn);
    painter.fillRect(out.rect(), Qt::black);
    return out;
}

}  // namespace aloha::platform
