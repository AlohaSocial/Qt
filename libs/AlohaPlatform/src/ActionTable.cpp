// SPDX-License-Identifier: MIT
#include "aloha/platform/ActionTable.h"

#include <QObject>

namespace aloha::platform {
namespace {

ActionSpec make(const char* id, const char* menu, const char* title,
                QKeySequence::StandardKey key, bool separator = false)
{
    return {QString::fromLatin1(id), QString::fromLatin1(menu),
            QObject::tr(title), QKeySequence(key), {}, separator, false};
}

ActionSpec make(const char* id, const char* menu, const char* title,
                const char* shortcut = "", const char* listKey = "",
                bool separator = false)
{
    return {QString::fromLatin1(id), QString::fromLatin1(menu),
            QObject::tr(title),
            *shortcut != '\0' ? QKeySequence(QString::fromLatin1(shortcut))
                              : QKeySequence(),
            QString::fromLatin1(listKey), separator, false};
}

/// An item whose feature is not built yet: kept in the table, shown nowhere.
ActionSpec later(ActionSpec spec)
{
    spec.hidden = true;
    return spec;
}

}  // namespace

const QList<ActionSpec>& ActionTable::all()
{
    // QKeySequence renders Ctrl as ⌘ on macOS automatically, so the table is
    // written once with Ctrl and reads correctly on every platform. Menu
    // titles are title case, as menus are on every desktop; the words are
    // the web app's (My Feed, Videos, Activities, Like).
    static const QList<ActionSpec> table{
        make("file.newPost",    "File", "New Post",        "Ctrl+N"),
        later(make("file.newWindow", "File", "New Window", "Ctrl+Shift+N")),   // G09
        make("file.openLink",   "File", "Open Link…", "Ctrl+L", "", true),
        make("file.drafts",     "File", "Drafts…", "Ctrl+Shift+D", "", true),   // G47
        make("file.scheduled",  "File", "Scheduled Posts…", "", "", true),       // G48
        make("file.close",      "File", "Close Window",    "Ctrl+W", "", true),
        make("app.quit",        "File", "Quit",            QKeySequence::Quit),

        make("edit.undo",       "Edit", "Undo",            QKeySequence::Undo),
        make("edit.redo",       "Edit", "Redo",            QKeySequence::Redo),
        make("edit.cut",        "Edit", "Cut",             QKeySequence::Cut, true),
        make("edit.copy",       "Edit", "Copy",            QKeySequence::Copy),
        make("edit.paste",      "Edit", "Paste",           QKeySequence::Paste),
        make("edit.selectAll",  "Edit", "Select All",      QKeySequence::SelectAll),
        make("edit.find",       "Edit", "Find…",      "Ctrl+F", "", true),
        make("app.settings",    "Edit", "Settings…",  "Ctrl+,", "", true),

        make("view.home",       "View", "My Feed",         "Ctrl+1"),
        make("view.photos",     "View", "Photos",          "Ctrl+2"),
        make("view.video",      "View", "Videos",          "Ctrl+3"),
        make("view.shorts",     "View", "Shorts",          "Ctrl+4"),
        make("view.news",       "View", "News",            "Ctrl+5"),
        make("view.audio",      "View", "Audio",           "Ctrl+6"),           // G22
        make("view.notifications", "View", "Activities",   "Ctrl+0", "", true),
        make("view.refresh",    "View", "Refresh",         "Ctrl+R", "", true),
        make("view.sidebar",    "View", "Toggle Sidebar",  "Ctrl+Shift+S", "", true),
        make("view.back",       "View", "Back",            "Ctrl+["),

        // 05 §9 — the Post menu acts on the post open in the thread pane,
        // until timelines have a focused row of their own (G02).
        make("post.reply",      "Post", "Reply",           "",  "R"),
        make("post.boost",      "Post", "Boost",           "",  "B"),
        make("post.favourite",  "Post", "Like",            "",  "L"),
        make("post.bookmark",   "Post", "Bookmark",        "",  "D"),
        later(make("post.open", "Post", "Open",            "",  "O", true)),   // G02
        make("post.translate",  "Post", "Translate",       "",  "", true),
        make("post.copyLink",   "Post", "Copy Link"),
        make("post.copyText",   "Post", "Copy Text"),
        make("post.openInBrowser", "Post", "Open in Browser"),
        make("post.edit",       "Post", "Edit Post",    "", "E", true),         // G45
        make("post.redraft",    "Post", "Delete & Redraft…"),                    // G45
        make("post.delete",     "Post", "Delete Post…", "", "", true),
        make("post.report",     "Post", "Report Post…", "", "", true),

        make("account.profile", "Account", "My Profile"),
        // G64 — opens Activities, where the requests wait at the top.
        make("account.requests", "Account", "Follow Requests"),
        make("account.add",     "Account", "Add Account…", "", "", true),
        make("account.signOut", "Account", "Sign Out…", "", "", true),

        make("window.minimise", "Window", "Minimise",      "Ctrl+M"),
        make("window.zoom",     "Window", "Zoom"),

        make("help.shortcuts",  "Help", "Keyboard Shortcuts", "", "?"),          // G02
        make("help.palette",    "Help", "Go to…",          "Ctrl+K", "", true),     // G03
        later(make("help.aboutServer", "Help", "About This Server")),         // G85
        later(make("help.issue", "Help", "Report an Issue")),                 // G85
    };
    return table;
}

QList<ActionSpec> ActionTable::visible()
{
    QList<ActionSpec> out;
    for (const ActionSpec& spec : all()) {
        if (!spec.hidden) {
            out.append(spec);
        }
    }
    return out;
}

QStringList ActionTable::menus()
{
    QStringList out;
    for (const ActionSpec& spec : visible()) {
        if (!spec.menu.isEmpty() && !out.contains(spec.menu)) {
            out.append(spec.menu);
        }
    }
    return out;
}

QList<ActionSpec> ActionTable::forMenu(const QString& menu)
{
    QList<ActionSpec> out;
    for (const ActionSpec& spec : visible()) {
        if (spec.menu == menu) {
            out.append(spec);
        }
    }
    return out;
}

}  // namespace aloha::platform
