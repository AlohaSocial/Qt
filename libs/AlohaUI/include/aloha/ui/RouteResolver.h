// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// G08, 09 §8–9 — what a launch asks for, from its arguments: the command
// line (`--compose "text"`, `--open URL`, `--mode N`, files to attach) and
// `alohasocial://` addresses (compose?text=, profile/@who@where,
// tag/name, post/URL, settings). Pure, so every form is tested.

#include <QList>
#include <QString>
#include <QStringList>
#include <QUrl>

namespace aloha::ui {

struct LaunchAction {
    enum class Kind { Compose, Open, Tag, Mode, Settings, Show };
    Kind kind = Kind::Show;
    QString text;        // compose text, tag name, the URL to open
    QStringList files;   // compose attachments, as local file URLs
    int mode = -1;
};

[[nodiscard]] QList<LaunchAction> resolveLaunch(const QStringList& arguments,
                                                const QString& workingDirectory = {});

}  // namespace aloha::ui
