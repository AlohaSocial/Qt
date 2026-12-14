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
<context>
    <name>Main</name>
    <message numerus="yes">
        <source>%n new post(s)</source>
        <extracomment>G14 — the pill over My Feed holding posts that arrived while the reader was further down.</extracomment>
        <translation>
            <numerusform>%n new post</numerusform>
            <numerusform>%n new posts</numerusform>
        </translation>
    </message>
</context>
<context>
    <name>aloha::ui::SessionController</name>
    <message numerus="yes">
        <source>%n waiting post(s) sent.</source>
        <translation>
            <numerusform>%n waiting post sent.</numerusform>
            <numerusform>%n waiting posts sent.</numerusform>
        </translation>
    </message>
    <message numerus="yes">
        <source>%n post(s)</source>
        <extracomment>The status line after a refresh.</extracomment>
        <translation>
            <numerusform>%n post</numerusform>
            <numerusform>%n posts</numerusform>
        </translation>
    </message>
    <message numerus="yes">
        <source> · %n skipped</source>
        <extracomment>After the post count: entries the app could not read.</extracomment>
        <translation>
            <numerusform> · %n skipped</numerusform>
            <numerusform> · %n skipped</numerusform>
        </translation>
    </message>
    <message numerus="yes">
        <source>Checks every %n second(s)</source>
        <extracomment>The sync line under the account in the sidebar.</extracomment>
        <translation>
            <numerusform>Checks every %n second</numerusform>
            <numerusform>Checks every %n seconds</numerusform>
        </translation>
    </message>
</context>
<context>
    <name>aloha::ui::FeedController</name>
    <message numerus="yes">
        <source>%n post(s)</source>
        <extracomment>A mode&apos;s status line after a refresh.</extracomment>
        <translation>
            <numerusform>%n post</numerusform>
            <numerusform>%n posts</numerusform>
        </translation>
    </message>
</context>
<context>
    <name>aloha::ui::SettingsController</name>
    <message numerus="yes">
        <source>This server does not offer live updates, so Aloha checks for new posts every %n second(s). It also has no push notifications, so nothing arrives while the app is closed.</source>
        <extracomment>Settings, Sync: the summary on a server without streaming.</extracomment>
        <translation>
            <numerusform>This server does not offer live updates, so Aloha checks for new posts every %n second. It also has no push notifications, so nothing arrives while the app is closed.</numerusform>
            <numerusform>This server does not offer live updates, so Aloha checks for new posts every %n seconds. It also has no push notifications, so nothing arrives while the app is closed.</numerusform>
        </translation>
    </message>
    <message numerus="yes">
        <source>Connected for live updates. Aloha also checks every %n second(s) in case the connection drops.</source>
        <extracomment>Settings, Sync: the summary while streaming is up.</extracomment>
        <translation>
            <numerusform>Connected for live updates. Aloha also checks every %n second in case the connection drops.</numerusform>
            <numerusform>Connected for live updates. Aloha also checks every %n seconds in case the connection drops.</numerusform>
        </translation>
    </message>
    <message numerus="yes">
        <source>This server offers live updates, but the connection is not up right now. Checking every %n second(s) instead.</source>
        <extracomment>Settings, Sync: the summary while streaming is down.</extracomment>
        <translation>
            <numerusform>This server offers live updates, but the connection is not up right now. Checking every %n second instead.</numerusform>
            <numerusform>This server offers live updates, but the connection is not up right now. Checking every %n seconds instead.</numerusform>
        </translation>
    </message>
</context>
<context>
    <name>NotificationRow</name>
    <message numerus="yes">
        <source>Show all %n others</source>
        <extracomment>G67: under a grouped activity; opens everyone in it. %n is how many more people than the row names.</extracomment>
        <translation>
            <numerusform>Show %n other</numerusform>
            <numerusform>Show all %n others</numerusform>
        </translation>
    </message>
</context>
<context>
    <name>FollowRequestsSection</name>
    <message numerus="yes">
        <source>%n people ask to follow you</source>
        <extracomment>G64: the heading over the follow requests at the top of Activities (the web app&apos;s words).</extracomment>
        <translation>
            <numerusform>%n person asks to follow you</numerusform>
            <numerusform>%n people ask to follow you</numerusform>
        </translation>
    </message>
</context>
<context>
    <name>DesktopNotifier</name>
    <message numerus="yes">
        <source>%n new activities</source>
        <extracomment>G65: the title of the one desktop notification that stands for several.</extracomment>
        <translation>
            <numerusform>%n new activity</numerusform>
            <numerusform>%n new activities</numerusform>
        </translation>
    </message>
</context>
<context>
    <name>aloha::ui::DesktopController</name>
    <message numerus="yes">
        <source>%n unread activities</source>
        <extracomment>G66: the tray menu&apos;s line that opens Activities.</extracomment>
        <translation>
            <numerusform>%n unread activity</numerusform>
            <numerusform>%n unread activities</numerusform>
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
<context>
    <name>aloha::ui::SignInController</name>
    <message numerus="yes">
        <source>%Ln people</source>
        <extracomment>On the server&apos;s card in the sign-in screen: how many people use it.</extracomment>
        <translation>
            <numerusform>%Ln person</numerusform>
            <numerusform>%Ln people</numerusform>
        </translation>
    </message>
</context>
<context>
    <name>aloha::ui::ProfileController</name>
    <message numerus="yes">
        <source>Followed by %1 and %n other(s) you follow</source>
        <extracomment>A profile&apos;s header. %1 is two names; %n how many more of the people the reader follows also follow this account.</extracomment>
        <translation>
            <numerusform>Followed by %1 and %n other you follow</numerusform>
            <numerusform>Followed by %1 and %n others you follow</numerusform>
        </translation>
    </message>
</context>
<context>
    <name>aloha::ui::ComposerController</name>
    <message numerus="yes">
        <source>%n attachment(s)</source>
        <translation>
            <numerusform>%n attachment</numerusform>
            <numerusform>%n attachments</numerusform>
        </translation>
    </message>
    <message numerus="yes">
        <source>Part %1 is %n character(s) over the limit.</source>
        <translation>
            <numerusform>Part %1 is %n character over the limit.</numerusform>
            <numerusform>Part %1 is %n characters over the limit.</numerusform>
        </translation>
    </message>
</context>
<context>
    <name>DraftsList</name>
    <message numerus="yes">
        <source>%n post(s) will be sent when you&apos;re back online.</source>
        <translation>
            <numerusform>%n post will be sent when you&apos;re back online.</numerusform>
            <numerusform>%n posts will be sent when you&apos;re back online.</numerusform>
        </translation>
    </message>
    <message numerus="yes">
        <source>Thread of %n</source>
        <translation>
            <numerusform>Thread of %n</numerusform>
            <numerusform>Thread of %n</numerusform>
        </translation>
    </message>
</context>
<context>
    <name>ComposerWindow</name>
    <message numerus="yes">
        <source>With %n attachment(s)</source>
        <translation>
            <numerusform>With %n attachment</numerusform>
            <numerusform>With %n attachments</numerusform>
        </translation>
    </message>
</context>
</TS>
