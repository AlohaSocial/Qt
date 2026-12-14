<?xml version="1.0" encoding="utf-8"?>
<!DOCTYPE TS>
<!-- SPDX-License-Identifier: MIT -->
<!--
  12 §4 — English is the development language, and the source strings are
  English already. This catalog exists for the plural forms: Qt picks the
  singular for %n == 1 only from a translation, so without it "1 minutes" is
  what an English speaker would read. Only numerus messages need an entry
  here; everything else falls back to its source text.
-->
<TS version="2.1" language="en" sourcelanguage="en">
<context>
    <name>BreakReminder</name>
    <message numerus="yes">
        <source>You have been scrolling for %n minutes. Maybe stretch, look away from the screen for a moment, or come back later.</source>
        <extracomment>The break reminder&apos;s body. %n is the server&apos;s limit in minutes.</extracomment>
        <translation>
            <numerusform>You have been scrolling for %n minute. Maybe stretch, look away from the screen for a moment, or come back later.</numerusform>
            <numerusform>You have been scrolling for %n minutes. Maybe stretch, look away from the screen for a moment, or come back later.</numerusform>
        </translation>
    </message>
</context>
<context>
    <name>PollView</name>
    <message numerus="yes">
        <source>%n vote(s)</source>
        <extracomment>How many voted in a poll.</extracomment>
        <translation>
            <numerusform>%n vote</numerusform>
            <numerusform>%n votes</numerusform>
        </translation>
    </message>
</context>
<context>
    <name>PostDetail</name>
    <message numerus="yes">
        <source>Liked by %n person(s)</source>
        <extracomment>Under an opened post; opens the list of who liked it.</extracomment>
        <translation>
            <numerusform>Liked by %n person</numerusform>
            <numerusform>Liked by %n people</numerusform>
        </translation>
    </message>
    <message numerus="yes">
        <source>Boosted by %n person(s)</source>
        <extracomment>Under an opened post; opens the list of who boosted it.</extracomment>
        <translation>
            <numerusform>Boosted by %n person</numerusform>
            <numerusform>Boosted by %n people</numerusform>
        </translation>
    </message>
</context>
<context>
    <name>StatusRow</name>
    <message numerus="yes">
        <source>Show %n more reply(s)</source>
        <extracomment>A folded part of a thread; opens it.</extracomment>
        <translation>
            <numerusform>Show %n more reply</numerusform>
            <numerusform>Show %n more replies</numerusform>
        </translation>
    </message>
</context>
</TS>
