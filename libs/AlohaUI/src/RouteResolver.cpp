// SPDX-License-Identifier: GPL-3.0-or-later
#include "aloha/ui/RouteResolver.h"

#include <QDir>
#include <QFileInfo>
#include <QUrlQuery>

namespace aloha::ui {
namespace {

bool isMediaFile(const QString& path)
{
    static const QStringList suffixes{
        QStringLiteral("jpg"), QStringLiteral("jpeg"), QStringLiteral("png"), QStringLiteral("gif"),
        QStringLiteral("webp"), QStringLiteral("heic"), QStringLiteral("avif"), QStringLiteral("mp4"),
        QStringLiteral("mov"), QStringLiteral("webm"), QStringLiteral("m4v"), QStringLiteral("mp3"),
        QStringLiteral("ogg"), QStringLiteral("m4a")};
    return suffixes.contains(QFileInfo(path).suffix().toLower());
}

LaunchAction fromScheme(const QUrl& url)
{
    LaunchAction a;
    // alohasocial://compose?text=… · //profile/@who@where · //tag/name ·
    // //post/https://… · //settings. The host is the verb.
    const QString verb = url.host().toLower();
    const QString rest = url.path().mid(1);
    if (verb == QLatin1String("compose") || verb == QLatin1String("share")) {
        a.kind = LaunchAction::Kind::Compose;
        const QUrlQuery q(url);
        a.text = q.queryItemValue(QStringLiteral("text"), QUrl::FullyDecoded);
        const QString link = q.queryItemValue(QStringLiteral("url"), QUrl::FullyDecoded);
        if (!link.isEmpty()) {
            a.text = a.text.isEmpty() ? link : a.text + u' ' + link;
        }
    } else if (verb == QLatin1String("tag")) {
        a.kind = LaunchAction::Kind::Tag;
        a.text = rest.startsWith(u'#') ? rest.mid(1) : rest;
    } else if (verb == QLatin1String("profile")) {
        a.kind = LaunchAction::Kind::Open;
        a.text = rest;   // "@who@where", resolved like a link
    } else if (verb == QLatin1String("post") || verb == QLatin1String("open")) {
        a.kind = LaunchAction::Kind::Open;
        a.text = QUrl::fromPercentEncoding(rest.toUtf8());
    } else if (verb == QLatin1String("settings")) {
        a.kind = LaunchAction::Kind::Settings;
    }
    return a;
}

}  // namespace

QList<LaunchAction> resolveLaunch(const QStringList& arguments, const QString& workingDirectory)
{
    QList<LaunchAction> out;
    LaunchAction compose;
    compose.kind = LaunchAction::Kind::Compose;
    bool composing = false;
    const QDir cwd(workingDirectory.isEmpty() ? QDir::currentPath() : workingDirectory);
    // arguments[0] is the program.
    for (int i = 1; i < arguments.size(); ++i) {
        const QString arg = arguments.at(i);
        const auto next = [&]() -> QString {
            return i + 1 < arguments.size() && !arguments.at(i + 1).startsWith(QLatin1String("--"))
                       ? arguments.at(++i) : QString();
        };
        if (arg == QLatin1String("--compose")) {
            composing = true;
            compose.text = next();
        } else if (arg == QLatin1String("--open")) {
            const QString target = next();
            if (!target.isEmpty()) {
                out.append({LaunchAction::Kind::Open, target, {}, -1});
            }
        } else if (arg == QLatin1String("--mode")) {
            out.append({LaunchAction::Kind::Mode, {}, {}, next().toInt()});
        } else if (arg == QLatin1String("--connect") || arg == QLatin1String("--screenshot")
                   || arg == QLatin1String("--mpv-gate")) {
            ++i;        // the app's own options that take a value
        } else if (arg.startsWith(QLatin1String("--"))) {
            continue;   // the app's own flags (--background, --open-media …)
        } else if (arg.startsWith(QLatin1String("alohasocial:"), Qt::CaseInsensitive)) {
            const LaunchAction a = fromScheme(QUrl(arg));
            if (a.kind == LaunchAction::Kind::Compose) {
                composing = true;
                compose.text = a.text;
            } else if (a.kind != LaunchAction::Kind::Show) {
                out.append(a);
            }
        } else if (arg.startsWith(QLatin1String("http://")) || arg.startsWith(QLatin1String("https://"))
                   || arg.startsWith(u'@')) {
            out.append({LaunchAction::Kind::Open, arg, {}, -1});
        } else {
            // A file opened with the app becomes an attachment.
            const QString path = QUrl(arg).isLocalFile() ? QUrl(arg).toLocalFile() : cwd.absoluteFilePath(arg);
            if (QFileInfo::exists(path) && isMediaFile(path)) {
                composing = true;
                compose.files.append(QUrl::fromLocalFile(path).toString());
            }
        }
    }
    if (composing) {
        out.prepend(compose);
    }
    if (out.isEmpty()) {
        out.append(LaunchAction{});   // only to bring the window forward
    }
    return out;
}

}  // namespace aloha::ui
