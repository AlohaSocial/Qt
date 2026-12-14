# The shared contract corpus

Two hand-written clients — [Apple](../../../Apple) in Swift, this one in C++ —
decode the same server. Each has a mock server written from the same prose, so
each agrees with its own client **by construction** and neither proves anything
about the other. They can both be wrong in the same direction, and they can be
wrong in different directions and never find out.

This directory is the fix: a corpus of payloads, captured or hand-built from
[nextcloud/social](https://github.com/nextcloud/social)'s actual controllers,
with the expectations written next to them. Both clients replay it.

- `*.json` is a payload exactly as a server sends it.
- `expectations.json` says what a correct decoder must produce for each one,
  in language neither client's type system can quietly reinterpret.

`tst_AlohaContract` replays the corpus through this client's decoders. The
Apple app's equivalent is the work item in [docs/14](../../docs/14-open-questions.md);
until it exists, the corpus is still worth having, because it is the first
place in either tree where the expected shapes are written down as data rather
than as prose.

## Rules

1. **A fixture is never edited to make a test pass.** If a payload is what the
   server sends, the decoder is what changes. If it is not what the server
   sends, the fixture is wrong and its provenance comment says where it came
   from, so that can be checked.
2. **Every fixture names its source** in `expectations.json` — the controller
   and method in `nextcloud/social`, or the Mastodon documentation section.
3. **The malformed fixtures stay malformed.** They exist to prove 04 §2 rule 1:
   a bad entity must never fail its page.
