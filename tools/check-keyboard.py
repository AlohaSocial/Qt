#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""12 §3 — nothing works with a pointer alone.

Every item in app/qml that answers a click with a TapHandler or a MouseArea
must answer the keyboard too (a KeyboardPress, or keys of its own) and tell a
screen reader what it is: a role, a name and a press action. The few that are
only a second way to something are listed below, each with its reason.

    tools/check-keyboard.py              the source tree
    tools/check-keyboard.py --self-test  the check itself
"""
import pathlib
import re
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
QML = ROOT / "app" / "qml"

# file:id (or type) of the handler's item, with the reason it needs no keys.
ALLOWED = {
    "KeyboardPress.qml:root": "it is the keyboard; the item it sits in has role and name",
    "LinkCard.qml:RemoteImage": "the cover over it has the keys",
    "Main.qml:toast": "goes away by itself; a screen reader is told",
    "MediaEditor.qml:painted": "the arrow keys move the mark",
    "MediaViewer.qml:Rectangle": "Escape closes",
    "MediaViewer.qml:stage": "Space plays, + and - zoom",
    "PopularMedia.qml:cell": "the grid has the keyboard",
    "SettingsWindow.qml:section": "the list has the keyboard",
    "ShortsMode.qml:page": "Space plays, L likes",
    "StatusRow.qml:root": "the list has the keyboard (ListKeys.js)",
    "StoryComposer.qml:mover": "the arrow keys move the picture",
    "StoryComposer.qml:sticker": "the arrow keys move it, Delete removes it",
    "StoryPlayer.qml:stage": "the arrow keys turn the pages",
    "YearWindow.qml:picture": "the arrow keys turn the cards",
}

OPEN = re.compile(r"([A-Za-z_.][\w.]*)\s*\{\s*$|([A-Za-z_.][\w.]*)\s*\{")


def strip(text):
    """Comments and strings blanked out, every offset kept."""
    out, i, n = [], 0, len(text)
    while i < n:
        c = text[i]
        if text.startswith("//", i):
            j = text.find("\n", i)
            j = n if j < 0 else j
            out.append(" " * (j - i))
            i = j
        elif text.startswith("/*", i):
            j = text.find("*/", i)
            j = n if j < 0 else j + 2
            out.append(re.sub(r"[^\n]", " ", text[i:j]))
            i = j
        elif c in "\"'`":
            j = i + 1
            while j < n and text[j] != c and (c == "`" or text[j] != "\n"):
                j += 2 if text[j] == "\\" else 1
            j = min(n, j + 1)
            out.append(c + " " * (j - i - 2) + c if j - i >= 2 else text[i:j])
            i = j
        else:
            out.append(c)
            i += 1
    return "".join(out)


class Block:
    def __init__(self, name, start, parent):
        self.name, self.start, self.parent = name, start, parent
        self.end = None
        self.children = []


def blocks(text):
    """The tree of `Name { … }` in a file, brace by brace."""
    root = Block("", 0, None)
    current = root
    for m in re.finditer(r"[{}]", text):
        if m.group() == "{":
            before = re.search(r"([\w.]+)\s*$", text[max(0, m.start() - 80):m.start()])
            b = Block(before.group(1) if before else "", m.start(), current)
            current.children.append(b)
            current = b
        else:
            current.end = m.start()
            current = current.parent or root
    root.end = len(text)
    return root


def own(text, block):
    """The block's own lines, without those of the blocks in it."""
    out, at = [], block.start + 1
    for c in block.children:
        out.append(text[at:c.start])
        at = (c.end or at) + 1
    out.append(text[at:block.end])
    return "".join(out)


def check(path, source):
    text = strip(source)
    findings = []

    def visit(b):
        for c in b.children:
            visit(c)
        handlers = [c for c in b.children if c.name in ("TapHandler", "MouseArea")]
        for h in handlers:
            body = text[h.start:h.end]
            if not re.search(r"\bon(Tapped|SingleTapped|Clicked)\b", body):
                continue
            if "Qt.RightButton" in body and "Qt.LeftButton" not in body:
                continue   # the context menu has keys of its own
            line = text.count("\n", 0, h.start) + 1
            key = "%s:%s" % (path.name, name_of(source, b) or b.name)
            if key in ALLOWED:
                continue
            mine = own(text, b)
            missing = []
            if b.name == "Text" and "ReleaseWithinBounds" in body:
                missing.append("clicks: true on the KeyboardPress (a list takes the click from a Text)")
            press = any(c.name == "KeyboardPress" for c in b.children)
            if not press and "Keys.on" not in mine:
                missing.append("keyboard")
            for part in ("role", "name") + (() if press else ("onPressAction",)):
                if "Accessible." + part not in mine:
                    missing.append("Accessible." + part)
            if press and "Accessible.onPressAction" in mine:
                missing.append("one press action (KeyboardPress has it)")
            if missing:
                findings.append((path, line, key, b.name, missing))
    visit(blocks(text))
    return findings


def name_of(source, block):
    m = re.search(r"\bid:\s*(\w+)", own(source, block)) if block.end else None
    return m.group(1) if m else ""


def self_test():
    bad = "Rectangle {\n id: row\n TapHandler { onTapped: go() }\n}\n"
    good = ("Rectangle {\n Accessible.role: Accessible.Button\n Accessible.name: x\n"
            " TapHandler { onTapped: go() }\n"
            " KeyboardPress { onPressed: go() }\n}\n")
    menu = "Item {\n TapHandler { acceptedButtons: Qt.RightButton; onTapped: menu() }\n}\n"
    p = pathlib.Path("X.qml")
    assert [f[4] for f in check(p, bad)] == [["keyboard", "Accessible.role", "Accessible.name",
                                              "Accessible.onPressAction"]]
    assert check(p, good) == []
    assert check(p, menu) == []
    text = good.replace("Rectangle", "Text").replace("{ onT", "{ gesturePolicy: TapHandler.ReleaseWithinBounds; onT")
    assert len(check(p, text)) == 1
    assert len(check(p, "// { TapHandler\n" + bad)) == 1
    print("self-test passed")


def main():
    if "--self-test" in sys.argv:
        self_test()
        return 0
    findings = []
    for path in sorted(QML.glob("*.qml")):
        findings += check(path, path.read_text(encoding="utf-8"))
    for path, line, key, kind, missing in findings:
        print("%s:%d: %s (%s), missing: %s"
              % (path.relative_to(ROOT), line, kind, key, ", ".join(missing)))
    if findings:
        print("%d places. See app/qml/KeyboardPress.qml." % len(findings))
    return 1 if findings else 0


if __name__ == "__main__":
    sys.exit(main())
