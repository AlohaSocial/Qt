// SPDX-License-Identifier: GPL-3.0-or-later
#include "aloha/platform/ActionTable.h"

#include <QCoreApplication>

namespace aloha::platform {
namespace {

ActionSpec make(const char* id, const char* menu, const char* title,
                QKeySequence::StandardKey key, bool separator = false)
{
    return {QString::fromLatin1(id), QString::fromLatin1(menu),
            QCoreApplication::translate("ActionTable", title), QKeySequence(key), {}, separator, false};
}

ActionSpec make(const char* id, const char* menu, const char* title,
                const char* shortcut = "", const char* listKey = "",
                bool separator = false)
{
    return {QString::fromLatin1(id), QString::fromLatin1(menu),
            QCoreApplication::translate("ActionTable", title),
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
        make("file.newPost",    "File", QT_TRANSLATE_NOOP("ActionTable", "New Post"),        "Ctrl+N"),
        make("file.newWindow", "File", QT_TRANSLATE_NOOP("ActionTable", "New Window"), "Ctrl+Shift+N"),   // G09
        make("file.openLink",   "File", QT_TRANSLATE_NOOP("ActionTable", "Open Link…"), "Ctrl+L", "", true),
        make("file.drafts",     "File", QT_TRANSLATE_NOOP("ActionTable", "Drafts…"), "Ctrl+Shift+D", "", true),   // G47
        make("file.scheduled",  "File", QT_TRANSLATE_NOOP("ActionTable", "Scheduled Posts…"), "", "", true),       // G48
        make("file.close",      "File", QT_TRANSLATE_NOOP("ActionTable", "Close Window"),    "Ctrl+W", "", true),
        make("app.quit",        "File", QT_TRANSLATE_NOOP("ActionTable", "Quit"),            QKeySequence::Quit),

        make("edit.undo",       "Edit", QT_TRANSLATE_NOOP("ActionTable", "Undo"),            QKeySequence::Undo),
        make("edit.redo",       "Edit", QT_TRANSLATE_NOOP("ActionTable", "Redo"),            QKeySequence::Redo),
        make("edit.cut",        "Edit", QT_TRANSLATE_NOOP("ActionTable", "Cut"),             QKeySequence::Cut, true),
        make("edit.copy",       "Edit", QT_TRANSLATE_NOOP("ActionTable", "Copy"),            QKeySequence::Copy),
        make("edit.paste",      "Edit", QT_TRANSLATE_NOOP("ActionTable", "Paste"),           QKeySequence::Paste),
        make("edit.selectAll",  "Edit", QT_TRANSLATE_NOOP("ActionTable", "Select All"),      QKeySequence::SelectAll),
        make("edit.find",       "Edit", QT_TRANSLATE_NOOP("ActionTable", "Find…"),      "Ctrl+F", "", true),
        make("app.settings",    "Edit", QT_TRANSLATE_NOOP("ActionTable", "Settings…"),  "Ctrl+,", "", true),

        make("view.home",       "View", QT_TRANSLATE_NOOP("ActionTable", "My Feed"),         "Ctrl+1"),
        make("view.photos",     "View", QT_TRANSLATE_NOOP("ActionTable", "Photos"),          "Ctrl+2"),
        make("view.video",      "View", QT_TRANSLATE_NOOP("ActionTable", "Videos"),          "Ctrl+3"),
        make("view.shorts",     "View", QT_TRANSLATE_NOOP("ActionTable", "Shorts"),          "Ctrl+4"),
        make("view.news",       "View", QT_TRANSLATE_NOOP("ActionTable", "News"),            "Ctrl+5"),
        make("view.audio",      "View", QT_TRANSLATE_NOOP("ActionTable", "Audio"),           "Ctrl+6"),           // G22
        make("view.notifications", "View", QT_TRANSLATE_NOOP("ActionTable", "Activities"),   "Ctrl+0", "", true),
        make("view.refresh",    "View", QT_TRANSLATE_NOOP("ActionTable", "Refresh"),         "Ctrl+R", "", true),
        make("view.sidebar",    "View", QT_TRANSLATE_NOOP("ActionTable", "Toggle Sidebar"),  "Ctrl+Shift+S", "", true),
        make("view.columns",    "View", QT_TRANSLATE_NOOP("ActionTable", "Show Columns")),                 // G113
        make("view.trends",     "View", QT_TRANSLATE_NOOP("ActionTable", "Show Trends")),                  // G113
        make("view.focus",      "View", QT_TRANSLATE_NOOP("ActionTable", "Focus"), "", "", true),          // G91
        make("view.catchUp",    "View", QT_TRANSLATE_NOOP("ActionTable", "Catch Up"), "Ctrl+Shift+U"),    // G27
        make("view.back",       "View", QT_TRANSLATE_NOOP("ActionTable", "Back"),            "Ctrl+["),

        // 05 §9 — the Post menu acts on the post open in the thread pane,
        // until timelines have a focused row of their own (G02).
        make("post.reply",      "Post", QT_TRANSLATE_NOOP("ActionTable", "Reply"),           "",  "R"),
        make("post.boost",      "Post", QT_TRANSLATE_NOOP("ActionTable", "Boost"),           "",  "B"),
        make("post.favourite",  "Post", QT_TRANSLATE_NOOP("ActionTable", "Like"),            "",  "L"),
        make("post.bookmark",   "Post", QT_TRANSLATE_NOOP("ActionTable", "Bookmark"),        "",  "D"),
        later(make("post.open", "Post", QT_TRANSLATE_NOOP("ActionTable", "Open"),            "",  "O", true)),   // G02
        make("post.translate",  "Post", QT_TRANSLATE_NOOP("ActionTable", "Translate"),       "",  "", true),
        make("post.copyLink",   "Post", QT_TRANSLATE_NOOP("ActionTable", "Copy Link")),
        make("post.copyText",   "Post", QT_TRANSLATE_NOOP("ActionTable", "Copy Text")),
        make("post.openInBrowser", "Post", QT_TRANSLATE_NOOP("ActionTable", "Open in Browser")),
        make("post.edit",       "Post", QT_TRANSLATE_NOOP("ActionTable", "Edit Post"),    "", "E", true),         // G45
        make("post.redraft",    "Post", QT_TRANSLATE_NOOP("ActionTable", "Delete & Redraft…")),                    // G45
        make("post.delete",     "Post", QT_TRANSLATE_NOOP("ActionTable", "Delete Post…"), "", "", true),
        make("post.report",     "Post", QT_TRANSLATE_NOOP("ActionTable", "Report Post…"), "", "", true),

        make("account.profile", "Account", QT_TRANSLATE_NOOP("ActionTable", "My Profile")),
        // G64 — opens Activities, where the requests wait at the top.
        make("account.requests", "Account", QT_TRANSLATE_NOOP("ActionTable", "Follow Requests")),
        make("account.add",     "Account", QT_TRANSLATE_NOOP("ActionTable", "Add Account…"), "", "", true),
        make("account.signOut", "Account", QT_TRANSLATE_NOOP("ActionTable", "Sign Out…"), "", "", true),

        make("window.minimise", "Window", QT_TRANSLATE_NOOP("ActionTable", "Minimise"),      "Ctrl+M"),
        make("window.mini",     "Window", QT_TRANSLATE_NOOP("ActionTable", "Mini Timeline"), "Ctrl+Shift+M"),  // G113
        make("window.zoom",     "Window", QT_TRANSLATE_NOOP("ActionTable", "Zoom")),

        make("help.shortcuts",  "Help", QT_TRANSLATE_NOOP("ActionTable", "Keyboard Shortcuts"), "", "?"),          // G02
        make("help.palette",    "Help", QT_TRANSLATE_NOOP("ActionTable", "Go to…"),          "Ctrl+K", "", true),     // G03
        make("help.aboutServer", "Help", QT_TRANSLATE_NOOP("ActionTable", "About This Server"), "", "", true),    // G85
        make("help.issue", "Help", QT_TRANSLATE_NOOP("ActionTable", "Report an Issue")),                          // G85
        make("app.about", "Help", QT_TRANSLATE_NOOP("ActionTable", "About Aloha Social"), "", "", true),          // G85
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

QString ActionTable::menuTitle(const QString& menu)
{
    // The menu names are keys as well as titles: kept in English in the
    // table, translated only where they are shown.
    static const char* const names[] = {
        QT_TRANSLATE_NOOP("ActionTable", "File"), QT_TRANSLATE_NOOP("ActionTable", "Edit"),
        QT_TRANSLATE_NOOP("ActionTable", "View"), QT_TRANSLATE_NOOP("ActionTable", "Post"),
        QT_TRANSLATE_NOOP("ActionTable", "Account"), QT_TRANSLATE_NOOP("ActionTable", "Window"),
        QT_TRANSLATE_NOOP("ActionTable", "Help")};
    Q_UNUSED(names);
    return QCoreApplication::translate("ActionTable", menu.toUtf8().constData());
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
