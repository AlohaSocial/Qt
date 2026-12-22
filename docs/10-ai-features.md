# 10 — Intelligence features

## 1. What survives, and why so little

[Apple 10](../../Apple/docs/10-ai-features.md) specifies five features —
rewrite/proofread, alt text generation, summarise, and translation by two paths
— all built on Apple's on-device `FoundationModels` and `Translation`
frameworks. Four of the five have no equivalent here, and this document is
mostly about being honest about that rather than filling the gap badly.

**One feature survives: translation, by the server.**

It survives because it was never on-device to begin with. Nextcloud Social
implements `POST /api/v1/statuses/{nid}/translate` through Nextcloud's own
translation provider, which is a server feature that any client can call. It is
also, on a Nextcloud instance, the *better* of the Apple app's two translation
paths — the instance's own provider, chosen by the administrator, rather than
whatever language pack the device happens to have downloaded.

The other four are dropped. They are not deferred, not stubbed, and not behind a
flag: with no provider there is nothing to flag.

### Why not bundle a model

The alternative was a bundled local runtime — llama.cpp or ONNX Runtime with a
small instruct model, and a vision model for alt text. It was considered and
declined:

- **1–4 GB of weights** in an app whose entire binary is otherwise around
  40 MB, on an app people install to read a timeline.
- **A backend matrix per platform**: Metal on macOS, CUDA and DirectML and CPU
  on Windows, Vulkan and ROCm and CPU on Linux, each with its own driver
  failures, each needing testing.
- **A real third-party dependency**, against the policy in
  [01 §1](01-architecture.md), for features the product survives without.
- **Quality well below** what Apple ships tuned and integrated. An alt-text
  generator that produces mediocre alt text is worse than none: it fills the
  field, the warning in [07 §4](07-composer.md) stops firing, and a blind
  reader gets a confident wrong description instead of an honest blank.

The last point is the decisive one. The Apple app can offer alt-text generation
because Apple's model is good enough that a reviewed draft is better than an
empty field. That is a claim about a specific model, and it does not transfer.

### Why not a remote provider

An OpenAI-compatible endpoint the person configures would give all four features
on all three platforms for no binary size. It was declined because of §5: the
privacy statement is load-bearing, and a pluggable remote provider makes it
false the moment somebody enables one. A future version may add it; if it does,
§5 is rewritten first, and that is the order.

## 2. Principles

The Apple document's five principles, of which four still bind and one is now
trivially satisfied:

1. **Nothing a person writes leaves the device because of a feature in this
   section** — except a status's text when the person presses Translate, which
   goes to their own server's provider and nowhere else.
2. **Opt-in.** Translation is off until switched on, per account.
3. **Never automatic.** Nothing translates without an explicit action, except
   where the person has turned on automatic translation for specific languages.
4. **Always removable.** With the toggle off, the app has no translation UI at
   all — no button, no menu item.
5. **Honest labelling.** Translated text is attributed to what produced it.

## 3. Availability

```cpp
bool TranslationService::isAvailable(const ServerCapabilities& caps) const {
    return caps.translation                    // configuration.translation.enabled
        && !caps.translationLanguages.isEmpty();
}
```

The Settings → Translation section is **hidden entirely** on an account whose
server has no translation provider, rather than shown disabled: unlike Apple
Intelligence, which a person can go and enable, this is the administrator's
decision and there is nothing the reader can do about it.

Availability is re-checked at use time. A server that loses its provider mid-
session answers **503**, which is presented as "Your server can't translate that
right now" — and, unlike on Apple, there is no on-device path to fall through
to, so the action stops there with that message and an undo.

`TranslationService` is a pure-virtual interface in `AlohaIntelligence`, so
`AlohaUI` compiles and tests without a server. The library survives at one-fifth
its Apple size for exactly this reason, and because a future provider needs an
obvious home.

## 4. Translation

- The **Translate** action appears on any status whose `language` differs from
  the reader's preferred languages, in the status context menu, the Post menu
  and the thread view.
- `POST /api/v1/statuses/{nid}/translate`, with the target language from
  `QLocale::system()` narrowed to a pair the server advertises at
  `/api/v1/instance/translation_languages`. A pair the server does not offer
  means the action is absent for that status, not present and failing.
- Translated text **replaces the body in place** with an undo affordance and an
  attribution line: "Translated by your server". The Apple app needs to
  distinguish two paths here; this one has one, and says which it is anyway,
  because a person should know where their words went.
- A per-account setting, **Translate automatically** — off by default, and when
  on, only for the languages the person has listed.
- Results are cached for the session against the status id and target language,
  so scrolling back does not re-translate. Never persisted: a translation is
  not the post.

## 5. Privacy statement

The app's privacy screen states, in these terms:

> Aloha Social has no AI features that run on this computer, and sends nothing
> to any AI service. Your posts, drafts, images and threads are not sent to
> Aloha Social, to Nextcloud, to Anthropic, to OpenAI, or to any other company.
>
> The one exception is Translate. When you press it, that post's text goes to
> your own server's translation provider — the one your server's administrator
> chose — and nowhere else.
>
> If you connect your Nextcloud and switch on its Assistant, Rewrite, Describe
> and Summarize do the same: when you press one, that text or picture goes to
> your own Nextcloud's Assistant — the AI provider its administrator chose —
> and nowhere else. Nothing else you write is ever sent anywhere except to the
> server you posted it to.
>
> If you downloaded Aloha Social from its releases page, it asks GitHub once a
> day whether there is a newer version. It sends the version you have and
> nothing about you, and you can switch it off in Settings → About.

The last paragraph came with the update check ([11 §7](11-safety-privacy-distribution.md)).
The Assistant paragraph was added in Batch 13 (G97–G99), at the owner's
decision that the server-side Nextcloud Assistant is in scope while on-device
models stay out: it runs on the person's own Nextcloud, is off until switched
on in Settings → Nextcloud, and is asked only per press, like Translate.

This claim is load-bearing and must stay true. **Any change that would make it
false requires this statement to change first**, in this document, in the same
pull request. That is the Apple app's rule and it is the reason §1 declined the
pluggable provider.

## 6. What the Apple app has that this one does not

Recorded plainly, because the difference is real and a person choosing between
the two clients should be able to see it.

| Feature | Apple | Here |
|---|---|---|
| Translate (server) | yes | **yes** |
| Translate (on-device fallback) | yes | no — a 503 stops there |
| Proofread / Shorten / Rephrase / tone shifts | yes | through the Nextcloud Assistant (Rewrite), when connected and switched on |
| **Alt text generation** | yes | through the Nextcloud Assistant (Describe, `core:analyze-images`), marked as a draft to check |
| Summarise a thread or a long status | yes | through the Nextcloud Assistant (Summarize a thread) |

The alt-text gap has a partial mitigation that costs nothing and is specified in
[07 §4](07-composer.md): the pre-post warning when an attachment has no
description stays, is on by default, and is the same warning. It cannot write
the description; it can still make sure nobody forgets it exists.

## 7. Deliberately absent, here as there

Unchanged from [Apple 10 §7](../../Apple/docs/10-ai-features.md), and it is a
list of things that would not be built even with a model available:

- No AI-generated posts, replies or direct messages. Rewriting what a person
  wrote is one thing; writing for them is another, and this app does not.
- No AI ranking, re-ordering, or "for you" feed. Ordering is the server's.
- No sentiment analysis, no content scoring, no automated moderation decisions.
- No AI-generated images.
- No "explain this post" for content the person can read themselves.
