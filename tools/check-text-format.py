#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""05 §5 — no text from a server or another person is drawn as markup.

Qt's Text guesses whether its text is HTML (Text.AutoText) and then loads the
pictures it names: a display name of <img src="https://…"> would tell a
stranger who reads their post, and when. Buttons, menu items, dialog titles
and tooltips guess the same way. This reads the QML and fails on:

  1. a Text or Label without a textFormat, unless its text is a literal;
  2. Text.AutoText, RichText and MarkdownText anywhere, and Text.StyledText
     outside STYLED, the few places that draw our own parser's output;
  3. a control's text, title or tooltip that is not visibly ours: a literal,
     a qsTr() (its .arg() of the same kind), a choice between those, or
     Theme.plain(…). Texts of our own that this cannot see are in OURS.

Usage: check-text-format.py [--self-test] <directory>…
"""
import re
import sys
from pathlib import Path

# Text.StyledText: only what AlohaHTML's parser wrote, or a literal of ours
# with the remote part escaped. (file, the text it draws)
STYLED = {
    ("AboutServer.qml", ""),  # component Html: session.styledContent()
    ("AboutServer.qml", 'qsTr("Contact: <a href=\\"mailto:%1\\">%1</a>")'),
    ("AnnouncementsCard.qml", "item.contentStyled"),
    ("ComposerWindow.qml", "composer.body.replace(/&/g"),
    ("ConversationsPane.qml", "bubble.modelData.styled"),
    ("EditHistoryDialog.qml", "version.contentStyled"),
    ("PostCard.qml", "root.card.styled"),
    ("ProfilePane.qml", "root.profile.noteStyled"),
    ("ProfilePane.qml", "fieldRow.modelData.value"),
    ("QuoteCard.qml", "root.quote.contentStyled"),
    ("ReaderView.qml", "modelData"),
    ("CommunityRulesLine.qml", 'qsTr("By continuing you agree to the %1.")'),  # our words
    ("StatusRow.qml", "root.authorNameStyled"),
    ("StatusRow.qml", "root.contentStyled"),
    ("WatchDetails.qml", "root.support"),
    ("WatchPane.qml", 'root.details.description || root.video.description || ""'),
}

# Controls whose text is written in this app, or is a number, where the
# expression alone does not show it. (file, expression)
OURS = {
    ("AboutServer.qml", '(section.expanded ? "▾ " : "▸ ") + section.title'),
    ("AccountRow.qml", "root.actionText"),
    ("AccountRow.qml", "root.secondaryActionText"),
    ("AnnouncementsCard.qml", "modelData"),  # the emoji on offer
    ("ComposerWindow.qml", "modelData"),  # emoji
    ("ComposerWindow.qml", "modelData.label"),
    ("ComposerWindow.qml", "modelData.name"),  # the card's colours
    ("ComposerWindow.qml", "composer.blockedReason"),
    ("ComposerWindow.qml", 'qsTr("Number the parts (1/%1)") .arg(composer.threadPosted + composer.threadParts.length + 1)'),
    ("ConversationsPane.qml", 'qsTr("Unread (%1)").arg(root.conversations.unreadCount)'),
    ("FeedWindow.qml", 'root.mini ? qsTr("Mini Timeline") : root.feeds[root.choice].name'),
    ("ListeningOptions.qml", "root.timerText.length > 0 ? root.timerText : root.text"),
    ("ListeningOptions.qml", "root.speedText(modelData)"),
    ("ListeningOptions.qml", 'modelData === 0 ? qsTr("Off") : modelData < 0 ? qsTr("End of track") : qsTr("%1 min").arg(modelData)'),
    ("NextcloudSettings.qml", "serverSwitch.modelData.label"),
    ("PasswordDialog.qml", "root.doing"),
    ("PopOutPlayer.qml", "root.videoTitle"),  # the window's title bar
    ("PostMenu.qml", "modelData.label"),
    # Named draws its words with a plain Text of its own.
    ("PostExtras.qml", '!visible ? "" : root.place.country ? root.place.name + ", " + root.place.country : root.place.name'),
    ("PostExtras.qml", '{ const names = root.people.map((p) => p.display_name || p.username || p.acct) return names.length > 2 ? qsTr("With %1 and %n other(s)", "", names.length - 1).arg(names[0]) : qsTr("With %1").arg(names.join(", ")) }'),
    ("ProfilePane.qml", "root.profile.followButtonText"),
    ("ProfilePane.qml", "tabButton.modelData.title"),
    ("ReportSheet.qml", "modelData.label"),
    ("SearchPane.qml", "modelData.label"),
    ("SettingsWindow.qml", "feedChoice.modelData.name"),
    ("SettingsWindow.qml", "feedChoice.modelData.description"),
    ("SettingsWindow.qml", "kindChoice.modelData.name"),
    ("SettingsWindow.qml", "modelData.label"),
    ("SettingsWindow.qml", 'qsTr("New post from anywhere with %1").arg(root.presence.globalShortcutKey)'),
    ("ServerSwitch.qml", "box.text"),  # whoever sets it is checked
    ("Sidebar.qml", "accountButton.detail"),  # the tooltip draws it with a plain Text of its own
    ("SourceSwitcher.qml", "segment.modelData.description"),
    ("StatusRow.qml", "root.authorName"),  # DragOut: what is dragged out
    ("StatusRow.qml", "modelData"),  # the emoji on offer
    ("StarterPacksWindow.qml", 'root.slug.length > 0 && root.pack ? root.pack.name : qsTr("Starter packs")'),  # the title bar
    ("StatisticsWindow.qml", "modelData.title"),
    ("StoryAnswerBar.qml", "modelData"),  # emoji
    ("StoryComposer.qml", "modelData"),  # emoji
    ("BringThingsHere.qml", "modelData.title"),
    ("YourData.qml", "modelData.title"),
    ("WatchPane.qml", "root.details.title || root.video.title"),  # a property
    ("VideoControls.qml", 'modelData === 1 ? qsTr("Normal") : modelData + "×"'),
}

IDENT = re.compile(r"[\w.]+")
PROPERTIES = re.compile(r"(ToolTip\.text|text|title|informativeText)\s*:(?!:)")
# Editable fields hold what the person types; they never guess at markup.
EDITABLE = {"TextField", "TextArea", "TextInput", "TextEdit", "TextMetrics"}


def skip(s, i):
    """The index after a string, comment or regex literal at i, or None."""
    c = s[i]
    if c in "\"'`":
        j = i + 1
        while s[j] != c:
            j += 2 if s[j] == "\\" else 1
        return j + 1
    if s.startswith("//", i):
        j = s.find("\n", i)
        return len(s) if j < 0 else j
    if s.startswith("/*", i):
        return s.index("*/", i) + 2
    if c == "/" and re.search(r"[(,=:]\s*$", s[max(0, i - 5):i]):
        j, inside = i + 1, False
        while s[j] != "/" or inside:
            if s[j] == "\\":
                j += 1
            elif s[j] == "[":
                inside = True
            elif s[j] == "]":
                inside = False
            j += 1
        return j + 1
    return None


def strip_comments(s):
    out, i = [], 0
    while i < len(s):
        k = skip(s, i)
        if k is None:
            out.append(s[i])
            i += 1
        else:
            out.append(re.sub(r"[^\n]", " ", s[i:k]) if s.startswith(("//", "/*"), i) else s[i:k])
            i = k
    return "".join(out)


def expression(s, i):
    """The binding that starts at i, up to its end."""
    start, depth = i, 0
    while i < len(s):
        k = skip(s, i)
        if k is not None:
            i = k
            continue
        c = s[i]
        if c in "([{":
            depth += 1
        elif c in ")]}":
            if depth == 0:
                break
            depth -= 1
        elif c == ";" and depth == 0:
            break
        elif c == "\n" and depth == 0 and s[start:i].strip():
            if not (re.match(r"\s*[?:+.|&)*]", s[i:]) or re.search(r"[?:+|&(,]\s*$", s[start:i])):
                break
        i += 1
    return re.sub(r"\s+", " ", s[start:i]).strip()


def split(e, operators):
    """e cut at the operators that stand outside brackets and strings."""
    parts, last, i, depth = [], 0, 0, 0
    while i < len(e):
        k = skip(e, i)
        if k is not None:
            i = k
            continue
        if e[i] in "([{":
            depth += 1
        elif e[i] in ")]}":
            depth -= 1
        elif depth == 0:
            op = next((o for o in operators if e.startswith(o, i)), None)
            if op:
                parts.append((e[last:i].strip(), op))
                i += len(op)
                last = i
                continue
        i += 1
    parts.append((e[last:].strip(), ""))
    return parts


def closing(e, i):
    depth = 0
    while i < len(e):
        k = skip(e, i)
        if k is not None:
            i = k
            continue
        if e[i] in "([{":
            depth += 1
        elif e[i] in ")]}":
            depth -= 1
            if depth == 0:
                return i
        i += 1
    return -1


def is_literal(e):
    return all(re.fullmatch(r'"(?:[^"\\]|\\.)*"', p) for p, _ in split(e, ["+"]))


def constant(e):
    m = re.fullmatch(r"qsTr\((.*)\)", e)
    return is_literal(m.group(1) if m else e)


def ours(e):
    """Whether every value e can take is visibly our own text."""
    e = e.strip()
    while e.startswith("(") and closing(e, 0) == len(e) - 1:
        e = e[1:-1].strip()
    ternary = split(e, ["?.", "??", "?"])
    if any(op == "?" for _, op in ternary):
        at = 0
        for part, op in ternary:
            at = e.index(part, at) + len(part)
            if op == "?":
                break
        rest = e[e.index("?", at) + 1:]
        # The ':' that belongs to this '?', past any nested choice.
        depth, taken = 0, []
        pieces = split(rest, ["?.", "??", "?", ":"])
        for n, (part, op) in enumerate(pieces):
            taken.append(part)
            if op == "?":
                depth += 1
            elif op == ":":
                if depth == 0:
                    yes = "".join(p + o for p, o in pieces[:n]) + part
                    no = "".join(p + o for p, o in pieces[n + 1:])
                    return ours(yes) and ours(no)
                depth -= 1
        return False
    parts = split(e, ["+", "||", "??"])
    if len(parts) > 1:
        return all(ours(p) for p, _ in parts)
    if is_literal(e) or re.fullmatch(r"[\d.]+", e):
        return True
    if re.search(r"\.(length|count|Count)$", e) and IDENT.fullmatch(e):
        return True
    for call in ("qsTr(", "Theme.plain("):
        if e.startswith(call):
            end = closing(e, len(call) - 1)
            rest = e[end + 1:]
            while rest.lstrip().startswith(".arg("):
                rest = rest.lstrip()
                stop = closing(rest, 4)
                if not ours(rest[5:stop]):
                    return False
                rest = rest[stop + 1:]
            return not rest.strip()
    # A tooltip that repeats what a screen reader hears: checked nowhere, so
    # it has to be a button's own name.
    return re.fullmatch(r"(\w+\.)?Accessible\.name", e) is not None


def objects(s):
    """(type, position, [(property, position of its value)]) of each object."""
    found, stack, i = [], [], 0
    while i < len(s):
        k = skip(s, i)
        if k is not None:
            i = k
            continue
        c = s[i]
        if c == "{":
            m = re.search(r"([\w.]+)\s*$", s[max(0, i - 80):i])
            entry = (m.group(1) if m else "", i, [])
            stack.append(entry)
            found.append(entry)
        elif c == "}":
            if stack:
                stack.pop()
        elif stack and (c.isalpha()) and not (s[i - 1].isalnum() or s[i - 1] in "._"):
            m = re.match(r"([\w.]+)\s*:(?!:)", s[i:])
            if m:
                stack[-1][2].append((m.group(1), i + m.end()))
                i += m.end()
                continue
            m = IDENT.match(s, i)
            i = m.end()
            continue
        i += 1
    return found


def text_components(sources):
    """Components that are a Text with its textFormat set: safe to fill."""
    found = set()
    for name, source in sources.items():
        s = strip_comments(source)
        for m in re.finditer(r"(?:component\s+(\w+)\s*:\s*|^)Text\s*\{", s, re.M):
            body = s[m.end():closing(s, m.end() - 1)]
            if re.search(r"\btextFormat\s*:", body):
                found.add(m.group(1) or name.removesuffix(".qml"))
    return found


def check(name, source, safe=frozenset()):
    s = strip_comments(source)
    problems = []
    for kind, at, properties in objects(s):
        if not kind.split(".")[-1][:1].isupper():
            continue
        if kind in safe:
            continue
        values = {p: (pos, expression(s, pos)) for p, pos in properties}
        line = s.count("\n", 0, at) + 1
        if kind in ("Text", "Label"):
            text = values.get("text", (0, ""))[1]
            chosen = values.get("textFormat", (0, ""))[1]
            if not chosen:
                if not (text and constant(text)):
                    problems.append((line, f"{kind} without textFormat: {text or 'set elsewhere'}"))
            elif chosen == "Text.StyledText":
                if not any(name == f and (text.startswith(t) if t else not text) for f, t in STYLED):
                    problems.append((line, f"StyledText of {text or 'a text set elsewhere'}"))
            elif chosen != "Text.PlainText":
                problems.append((line, f"textFormat {chosen}"))
            values.pop("text", None)
        for p, (pos, e) in values.items():
            if not PROPERTIES.match(p + ":") or (kind in EDITABLE and p == "text"):
                continue
            # A style draws the text it is given; whoever gives it is checked.
            if e.startswith("control.") or e.startswith("model[control."):
                continue
            if e in ("var", "string") or ours(e) or (name, e) in OURS:
                continue
            problems.append((s.count("\n", 0, pos) + 1, f"{kind} {p}: {e}"))
    return problems


BAD = [
    "Text { text: root.spoilerText }",
    'Text { text: qsTr("By %1").arg(name) }',
    "Label { id: x }",
    "Text { text: a; textFormat: Text.RichText }",
    "Text { text: a; textFormat: Text.StyledText }",
    "Button { text: modelData.name }",
    'MenuItem { text: qsTr("Mute %1").arg(root.authorName) }',
    'Dialog { title: a ? qsTr("Block %1?").arg(name) : qsTr("Mute?") }',
    'Item { ToolTip.text: "x" + root.name }',
]
GOOD = [
    'Text { text: qsTr("One " + "two") }',
    "Text { textFormat: Text.PlainText; text: root.spoilerText }",
    'Button { text: a.b ? qsTr("Yes") : c ? qsTr("No") : "" }',
    'MenuItem { text: qsTr("Mute %1").arg(Theme.plain(root.authorName)) }',
    'Button { text: qsTr("%n new", "", app.count) }',
    "TextField { text: root.anything }",
    "// Text { text: root.spoilerText }\nItem {}",
]


def main(arguments):
    if arguments[:1] == ["--self-test"]:
        failed = [q for q in BAD if not check("x.qml", q)] + [q for q in GOOD if check("x.qml", q)]
        for q in failed:
            print("wrong verdict on:", q)
        if failed:
            return 1
        arguments = arguments[1:]
    count = files = 0
    for directory in arguments:
        paths = sorted(Path(directory).rglob("*.qml"))
        sources = {path.name: path.read_text(encoding="utf-8") for path in paths}
        safe = text_components(sources)
        for path in paths:
            files += 1
            for line, what in check(path.name, sources[path.name], safe):
                print(f"{path}:{line}: {what}")
                count += 1
    if files == 0:
        print("no QML files found")
        return 1
    if count:
        print(f"{count} text(s) that could be drawn as markup; see {Path(__file__).name}")
    return 1 if count else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
