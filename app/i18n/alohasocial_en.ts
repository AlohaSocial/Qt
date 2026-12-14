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
        <extracomment>The break reminder&apos;s body. %n is the person&apos;s chosen limit in minutes.</extracomment>
        <translation>
            <numerusform>You have been scrolling for %n minute. Maybe stretch, look away from the screen for a moment, or come back later.</numerusform>
            <numerusform>You have been scrolling for %n minutes. Maybe stretch, look away from the screen for a moment, or come back later.</numerusform>
        </translation>
    </message>
</context>
<context>
    <name>aloha::ui::BreakReminderPreference</name>
    <message numerus="yes">
        <source>%n minutes</source>
        <extracomment>A break-reminder length set elsewhere that is not one of the offered choices.</extracomment>
        <translation>
            <numerusform>%n minute</numerusform>
            <numerusform>%n minutes</numerusform>
        </translation>
    </message>
</context>
</TS>
