// SPDX-License-Identifier: MIT
#include "aloha/platform/ActionTable.h"

#include <QObject>

namespace aloha::platform {
namespace {

ActionSpec make(const char* id, const char* menu, const char* title,
                QKeySequence::StandardKey key)
{
    return {QString::fromLatin1(id), QString::fromLatin1(menu),
            QObject::tr(title), QKeySequence(key), {}, false};
}

ActionSpec make(const char* id, const char* menu, const char* title,
                const char* shortcut = "", const char* listKey = "",
                bool separator = false)
{
    return {QString::fromLatin1(id), QString::fromLatin1(menu),
            QObject::tr(title),
            *shortcut != '\0' ? QKeySequence(QString::fromLatin1(shortcut))
                              : QKeySequence(),
            QString::fromLatin1(listKey), separator};
}

}  // namespace

const QList<ActionSpec>& ActionTable::all()
{
    // QKeySequence renders Ctrl as ⌘ on macOS automatically, so the table is
    // written once with Ctrl and reads correctly on every platform.
    static const QList<ActionSpec> table{
        make("file.newPost",    "File", "New Post",        "Ctrl+N"),
        make("file.newWindow",  "File", "New Window",      "Ctrl+Shift+N"),
        make("file.openLink",   "File", "Open Link…", "Ctrl+L", "", true),
        make("file.drafts",     "File", "Drafts…"),
        make("file.close",      "File", "Close Window",    "Ctrl+W", "", true),

        make("edit.undo",       "Edit", "Undo",            QKeySequence::Undo),
        make("edit.redo",       "Edit", "Redo",            QKeySequence::Redo),
        make("edit.cut",        "Edit", "Cut",             QKeySequence::Cut),
        make("edit.copy",       "Edit", "Copy",            QKeySequence::Copy),
        make("edit.paste",      "Edit", "Paste",           QKeySequence::Paste),
        make("edit.selectAll",  "Edit", "Select All",      QKeySequence::SelectAll),
        make("edit.find",       "Edit", "Find…",      "Ctrl+F"),

        make("view.home",       "View", "Home",            "Ctrl+1"),
        make("view.photos",     "View", "Photos",          "Ctrl+2"),
        make("view.video",      "View", "Video",           "Ctrl+3"),
        make("view.shorts",     "View", "Shorts",          "Ctrl+4"),
        make("view.news",       "View", "News",            "Ctrl+5"),
        make("view.audio",      "View", "Audio",           "Ctrl+6"),
        make("view.notifications", "View", "Notifications", "Ctrl+0", "", true),
        make("view.refresh",    "View", "Refresh",         "Ctrl+R"),
        make("view.sidebar",    "View", "Toggle Sidebar",  "Ctrl+Shift+S", "", true),

        make("post.reply",      "Post", "Reply",           "",  "R"),
        make("post.boost",      "Post", "Boost",           "",  "B"),
        make("post.favourite",  "Post", "Favourite",       "",  "L"),
        make("post.bookmark",   "Post", "Bookmark",        "",  "D"),
        make("post.open",       "Post", "Open",            "",  "O", true),
        make("post.translate",  "Post", "Translate"),
        make("post.copyLink",   "Post", "Copy Link"),
        make("post.openInBrowser", "Post", "Open in Browser"),
        make("post.report",     "Post", "Report…",    "", "", true),

        make("account.profile", "Account", "My Profile"),
        make("account.activities", "Account", "Activities"),
        make("account.requests", "Account", "Follow Requests"),
        make("account.add",     "Account", "Add Account…", "", "", true),
        make("account.signOut", "Account", "Sign Out"),

        make("window.minimise", "Window", "Minimise",      "Ctrl+M"),
        make("window.zoom",     "Window", "Zoom"),

        make("help.shortcuts",  "Help", "Keyboard Shortcuts", "", "?"),
        make("help.aboutServer","Help", "About This Server"),
        make("help.issue",      "Help", "Report an Issue"),
    };
    return table;
}

QStringList ActionTable::menus()
{
    QStringList out;
    for (const ActionSpec& spec : all()) {
        if (!spec.menu.isEmpty() && !out.contains(spec.menu)) {
            out.append(spec.menu);
        }
    }
    return out;
}

QList<ActionSpec> ActionTable::forMenu(const QString& menu)
{
    QList<ActionSpec> out;
    for (const ActionSpec& spec : all()) {
        if (spec.menu == menu) {
            out.append(spec);
        }
    }
    return out;
}

}  // namespace aloha::platform
