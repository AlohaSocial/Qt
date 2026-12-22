// SPDX-License-Identifier: GPL-3.0-or-later
#include "aloha/models/MediaAttachment.h"

namespace aloha::models {

std::optional<double> MediaMeta::effectiveAspect() const
{
    if (aspect && *aspect > 0.0) {
        return aspect;
    }
    if (width && height && *height > 0) {
        return static_cast<double>(*width) / static_cast<double>(*height);
    }
    return std::nullopt;
}

MediaMeta MediaMeta::fromJson(const QJsonObject& o)
{
    MediaMeta m;
    if (o.contains(u"width"))    { m.width  = readInt(o[u"width"]); }
    if (o.contains(u"height"))   { m.height = readInt(o[u"height"]); }
    if (o.contains(u"aspect"))   { m.aspect = readDouble(o[u"aspect"]); }
    if (o.contains(u"duration")) { m.duration = readDouble(o[u"duration"]); }
    if (o.contains(u"frame_rate")) { m.frameRate = readDouble(o[u"frame_rate"]); }
    if (o.contains(u"bitrate"))  { m.bitrate = readInt(o[u"bitrate"]); }
    return m;
}

QJsonObject MediaMeta::toJson() const
{
    QJsonObject o;
    if (width)    { o[u"width"]  = *width; }
    if (height)   { o[u"height"] = *height; }
    if (aspect)   { o[u"aspect"] = *aspect; }
    if (duration) { o[u"duration"] = *duration; }
    return o;
}

bool MediaAttachment::isVisual() const
{
    return kind == AttachmentKind::Image || kind == AttachmentKind::Gifv
        || kind == AttachmentKind::Video;
}

QUrl MediaAttachment::still() const
{
    return previewUrl && *previewUrl != url ? *previewUrl : QUrl();
}

QSize MediaAttachment::stillSize() const
{
    if (small.width.value_or(0) > 0 && small.height.value_or(0) > 0) {
        return {*small.width, *small.height};
    }
    constexpr int kBox = 800;
    if (original.width.value_or(0) > 0 && original.height.value_or(0) > 0) {
        const QSize size(*original.width, *original.height);
        return size.width() <= kBox && size.height() <= kBox
                   ? size : size.scaled(kBox, kBox, Qt::KeepAspectRatio);
    }
    const double aspect = original.effectiveAspect().value_or(4.0 / 3.0);
    return aspect >= 1.0 ? QSize(kBox, qRound(kBox / aspect)) : QSize(qRound(kBox * aspect), kBox);
}

bool MediaAttachment::isAnimated() const
{
    if (kind != AttachmentKind::Image) {
        return kind == AttachmentKind::Gifv;
    }
    // The type where the server says it; its media addresses have no ending.
    return mimeType.isEmpty()
        ? url.path().endsWith(QLatin1String(".gif"), Qt::CaseInsensitive)
        : mimeType.compare(QLatin1String("image/gif"), Qt::CaseInsensitive) == 0;
}

Decoded<MediaAttachment> MediaAttachment::fromJson(const QJsonObject& o)
{
    MediaAttachment a;
    a.id = readId(o[u"id"]);
    if (a.id.isEmpty()) {
        return std::unexpected(DecodeError{QStringLiteral("/id"),
                                           QStringLiteral("missing")});
    }
    a.kindRaw = readString(o[u"type"]);
    a.kind    = attachmentKindFromString(a.kindRaw);
    a.url     = readMediaUrl(o[u"url"]).value_or(QUrl{});
    a.previewUrl = readMediaUrl(o[u"preview_url"]);
    a.remoteUrl  = readMediaUrl(o[u"remote_url"]);
    a.textUrl    = readUrl(o[u"text_url"]);
    a.hlsUrl     = readMediaUrl(o[u"hls_url"]);
    a.mimeType    = readString(o[u"media_type"]);
    a.description = readString(o[u"description"]);
    a.blurhash    = readString(o[u"blurhash"]);

    // 04 §2 rule 2: meta is an object on Nextcloud Social, but a fork may send
    // []. readObject turns that into an empty object rather than a failure.
    const QJsonObject meta = readObject(o[u"meta"]);
    a.original = MediaMeta::fromJson(readObject(meta[u"original"]));
    a.small    = MediaMeta::fromJson(readObject(meta[u"small"]));
    return a;
}

QJsonObject MediaAttachment::toJson() const
{
    QJsonObject o;
    o[u"_v"]   = 1;
    o[u"id"]   = id;
    o[u"type"] = kindRaw;
    o[u"url"]  = url.toString();
    if (previewUrl) { o[u"preview_url"] = previewUrl->toString(); }
    if (hlsUrl)     { o[u"hls_url"]     = hlsUrl->toString(); }
    if (!mimeType.isEmpty()) { o[u"media_type"] = mimeType; }
    o[u"description"] = description;
    o[u"blurhash"]    = blurhash;
    QJsonObject meta;
    meta[u"original"] = original.toJson();
    meta[u"small"]    = small.toJson();
    o[u"meta"] = meta;
    return o;
}

}  // namespace aloha::models
