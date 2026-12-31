<!-- SPDX-License-Identifier: GPL-3.0-or-later -->
# Lists of the Aloha Directory, for the tests

- `keys.json`, `servers.json`: signed with a test root key (`test-root`, in
  `DirectoryFixtures.h`). Four servers, two with Bluesky, one full. The time to
  read them at is 2026-11-14T02:02:04Z.
- `servers-older.json`: genuine, with a lower serial.
- `servers-tampered.json`: the payload changed after it was signed.
- `keys-revoked.json`: a newer key set in which the list key is revoked.
- `live-keys.json`, `live-servers.json`: what the directory really published on
  31 December 2026, signed with the root key pinned in the app. No servers yet.
- `verified-signatures.json`: which of these signatures are valid, as Node.js
  (`crypto.verify`) found. The app links no library with Ed25519
  (docs/14 §3 item 11), so the tests look the answer up here instead of computing it: a
  changed byte, signature or key is not in the list and does not verify.
