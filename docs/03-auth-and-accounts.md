# 03 — Authentication and accounts

## 1. The problem this solves

Unchanged from [Apple 03 §1](../../Apple/docs/03-auth-and-accounts.md), and it
is still the single most important thing to get right.

Mastodon's client protocol has no way to be told about a non-root API base.
Nextcloud Social registers its routes under the app prefix, so they live at
`https://<host>/index.php/apps/social/api/v1/…` unless an administrator has
applied the Apache or nginx rules from Nextcloud Social's PR #2250. Those rules
are administrator-configured and many instances will not have them.

**Aloha Social probes for the API base and stores it per account.** It is the
difference between "works with my Nextcloud" and "doesn't".

## 2. API base discovery

Identical to [Apple 03 §2](../../Apple/docs/03-auth-and-accounts.md): the same
normalisation, the same six candidates in the same order, concurrent probes with
a 5-second per-candidate timeout and a 10-second total budget, lowest-numbered
success wins, nodeinfo cross-check at the true domain root, the stored base used
for every subsequent request, and re-probe at most once per hour on a 404 from a
route that should exist.

| # | Candidate |
|---|---|
| 1 | `https://<host>/` |
| 2 | `https://<host>/index.php/apps/social/` |
| 3 | `https://<host>/apps/social/` |
| 4 | `https://<host><typed path>/` |
| 5 | `https://<host><typed path>/index.php/apps/social/` |
| 6 | user-entered override |

Implementation notes specific to Qt:

- The six probes run as one `QCoro::Task` awaiting a `QList<QCoro::Task<…>>`;
  the first success **does not** cancel the others, because a lower-numbered
  candidate may still win. All are awaited, then the lowest-numbered success is
  taken.
- Each probe uses a short-lived `QNetworkAccessManager` with redirects set to
  `SameOriginRedirectPolicy`. A cross-origin redirect during discovery is
  treated as a failure: a server that bounces the probe elsewhere is not a
  server this app can safely build an API base from.
- `QSslConfiguration` is left at Qt's defaults. An instance with an invalid
  certificate fails discovery and the sign-in screen says so plainly. There is
  no "trust anyway" affordance and adding one requires amending
  [11 §3](11-safety-privacy-distribution.md).

### WebFinger

Unchanged: `https://<host>/.well-known/webfinger?resource=acct:user@host`,
served at the true root regardless of the rewrite, used to resolve a handle
before falling back to `/api/v2/search?resolve=true`.

### Failure UI

Unchanged in substance from Apple, adapted to a desktop window. The sign-in
sheet shows what was tried, in plain language, with three actions: **Try
again**, **Enter API address manually**, and **Copy server setup instructions**
— the last copies the Apache/nginx snippet from Nextcloud Social's own
documentation to the clipboard so the person can hand it to whoever runs the
server.

This is a genuine outcome for a self-hoster and must not read like a crash.

## 3. Advanced: manual base override

Unchanged. A single "API address" field behind a disclosure, pre-filled with the
best candidate found, normalised to end in `/`, stored with the account,
editable later, documented as unsupported.

## 4. OAuth 2 with PKCE

The flow is [Apple 03 §4](../../Apple/docs/03-auth-and-accounts.md)'s flow. What
changes is **how the browser is opened and how the redirect comes back**, and
that change is not cosmetic.

### The redirect problem

`ASWebAuthenticationSession` gave the Apple app a system-owned browser and a
guaranteed callback into a custom URL scheme. Neither exists here:

- Qt has no equivalent, and embedding a web view would mean shipping
  `QtWebEngine` — a Chromium, 150 MB, and a browser that would not carry the
  person's existing Nextcloud session, which is the whole point of doing this
  in their own browser.
- Custom URL schemes work on macOS (`CFBundleURLTypes`) and Windows (registry)
  but are unreliable on Linux, where they depend on a `.desktop` file being
  installed and the desktop environment honouring it — which a portable
  AppImage cannot assume.

So the app follows **RFC 8252 (OAuth 2.0 for Native Apps)** and uses a
**loopback redirect**, with the custom scheme as a fallback.

### Redirect URIs

Registration sends both, newline-separated in the single `redirect_uris` field —
Nextcloud Social splits on newlines and Mastodon accepts a space-separated list;
the client sends `\n` and treats a 422 as a signal to retry with one URI:

```
http://127.0.0.1:41337/oauth-callback
http://127.0.0.1:41338/oauth-callback
http://127.0.0.1:41339/oauth-callback
http://127.0.0.1:41340/oauth-callback
http://127.0.0.1:41341/oauth-callback
alohasocial://oauth-callback
```

Five fixed loopback ports rather than an ephemeral one, because the
authorisation server requires an **exact** `redirect_uri` match and the app row
is registered once per host and cached. At sign-in the app binds the first free
port in the range on `127.0.0.1` only, and uses that URI.

- If all five are occupied, it falls back to `alohasocial://oauth-callback`.
- If the server refuses `http://127.0.0.1` URIs at registration — some
  implementations reject non-TLS redirects without special-casing loopback,
  which RFC 8252 §7.3 says they must not — the app registers with the custom
  scheme alone and uses it. Flagged in [14 §3](14-open-questions.md) as
  something to verify against a real instance.

The loopback server is a `QTcpServer` that accepts exactly one request, responds
with a small self-contained HTML page saying the person can close the tab and
return to Aloha Social, and closes. It binds to `QHostAddress::LocalHost`,
never `Any`, and shuts down after 5 minutes whatever happens.

### Flow

1. **Discover** `GET {base}.well-known/oauth-authorization-server` where
   available; use its `authorization_endpoint`, `token_endpoint`,
   `revocation_endpoint` and `code_challenge_methods_supported`. Fall back to
   `{base}oauth/authorize`, `{base}oauth/token`, `{base}oauth/revoke` and assume
   `S256`.

2. **Register** once per instance host:
   ```
   POST {base}api/v1/apps
     client_name    = "Aloha Social"
     redirect_uris  = <the list above, newline-separated>
     scopes         = "read write follow push"
     website        = "https://github.com/AlohaSocial/Desktop"
   ```
   Cache `client_id`/`client_secret` **per instance host** in the credential
   store and reuse them for every subsequent account on that host. Re-register
   on a 401 from the token endpoint.

   Nextcloud Social stores authorisations in a table of their own, so one
   registered app holds many tokens: a second person signing in does not revoke
   the first, and revoking one does not sign everybody out. This app relies on
   that.

3. **Authorise** by opening the system browser with `QDesktopServices::openUrl`:
   ```
   GET {authorization_endpoint}
     ?response_type=code
     &client_id=…
     &redirect_uri=http://127.0.0.1:41337/oauth-callback
     &scope=read+write+follow+push
     &state=<32 random bytes, base64url>
     &code_challenge=<S256(verifier)>
     &code_challenge_method=S256
   ```
   The **system browser, not a private session** — the same reasoning as the
   Apple app's `prefersEphemeralWebBrowserSession = false`. An existing
   Nextcloud session in the person's own browser is the difference between one
   click and typing a password.

   The verifier is 64 bytes from `QRandomGenerator::system()`, base64url with no
   padding. The challenge is `QCryptographicHash::Sha256` of the verifier's
   **ASCII bytes**, base64url with no padding. `state` is compared in constant
   time on return, and a mismatch aborts without an exchange.

4. **Exchange**:
   ```
   POST {token_endpoint}
     grant_type    = authorization_code
     code          = …
     client_id     = …
     client_secret = …
     redirect_uri  = <the same URI, byte-identical>
     code_verifier = …
   ```
   **No `scope` parameter.** RFC 6749 §4.1.3 has none, and Nextcloud Social
   refuses requests that send one against a stale app row. A code is spent in
   the same statement that writes the token, so a duplicated exchange fails
   safely — never retry an exchange automatically.

5. **Verify** with `GET {base}api/v1/accounts/verify_credentials` for the account
   entity and `GET {base}api/v1/apps/verify_credentials` to confirm the token
   names this app.

6. **Store** and run capability detection.

### Scopes

`read write follow push`, always. Unchanged from Apple, including the reasoning:
`push` costs nothing on a server without Web Push and is needed on one with it,
and the coarse grants cover every granular scope Nextcloud Social checks.

### Revocation

Signing out deletes everything local for that account — credential-store
entries, SQLite rows, cached media, drafts — and then calls
`POST {base}oauth/revoke` with `client_id`, `client_secret` (the instance
host's stored registration) and `token`, as a form, without a bearer. A
revocation failure does not block local sign-out.

As built, two parts of this are not there yet: the `revocation_endpoint` a
server's metadata names is not remembered past the sign-in, so the default
path is used, and a failed revocation is not retried on the next launch.

## 5. Token storage

Tokens, client ids and client secrets go to the **OS credential store** through
QtKeychain:

| Platform | Store | Notes |
|---|---|---|
| macOS | Keychain, `kSecClassGenericPassword` | `kSecAttrAccessibleAfterFirstUnlockThisDeviceOnly`, set explicitly. **`ThisDeviceOnly` is deliberate** — tokens must not sync to iCloud Keychain or ride an encrypted backup to another machine. |
| Windows | Credential Manager, generic credential | Encrypted per-user by DPAPI. Does not roam. |
| Linux | libsecret (`org.freedesktop.secrets`), falling back to KWallet | Locked with the login keyring. |

- Service `com.nextcloud.AlohaSocial.token`, key `<accountUuid>` — never the
  handle, which can change.
- **Linux has a real failure mode Apple does not**: a headless session, a
  container, or a desktop with no Secret Service provider. QtKeychain reports
  it, and the app then says, once and plainly, that it cannot store the sign-in
  securely on this system, and offers to keep it for this session only —
  in memory, gone on quit. It does **not** silently fall back to a file. See
  [11 §3](11-safety-privacy-distribution.md).
- *As built,* without QtKeychain: Security.framework on macOS, `CredWriteW` /
  `CredReadW` with `CRED_PERSIST_LOCAL_MACHINE` on Windows, and the Secret
  Service spoken directly over QtDBus on Linux (items carry the attributes
  `xdg:schema=com.nextcloud.AlohaSocial`, `service`, `account`; "plain"
  session; the default collection; unlock prompts waited for in a local event
  loop). KDE Wallet is reached through its Secret Service interface, not its
  own KWallet D-Bus API. When no provider answers, the memory store is used
  and Settings → Accounts shows "this session only".
- In a sandbox, the Secret portal hands the app a per-installation secret
  over a pipe. HKDF-SHA-256 derives the AES-256-GCM vault key, and each save
  uses a fresh random nonce and an atomic replacement. No secrets are written
  as plaintext. A refused, unavailable, or incorrect portal secret leaves the
  existing encrypted vault untouched; a new sign-in remains session-only.
  A transitional build with existing explicit Secret Service access copies
  old credentials after a successful vault unlock. Without that existing
  access, old keyring entries are left alone and sign-in is required again.
  Sign-out normally records an authenticated deletion marker. If the portal
  is locked or refuses access, the app cannot decrypt that account's token,
  revoke an unreadable token on the server, or remove that entry from the
  encrypted vault. Account metadata and caches may still be removed. Unlock
  the desktop credential store before signing out; if already signed out,
  revoke the old application authorization through the server's security
  settings and reauthenticate if needed. Other accounts' secrets must never
  be discarded merely because one stored credential cannot be read.
- Non-secret account metadata — handle, display name, avatar URL, API base,
  capabilities — lives in SQLite, not the credential store.
- Nothing that contains a token, code or verifier is ever logged. The network
  logging category redacts `Authorization`, `client_secret`, `code`,
  `code_verifier` and `access_token` unconditionally, in the formatter, so a
  new call site cannot leak by forgetting.

## 6. Multi-account

Unchanged from [Apple 03 §6](../../Apple/docs/03-auth-and-accounts.md):

- Unlimited accounts, any mix of servers, keyed by a client-generated UUID. The
  same handle on two servers, or two accounts on one, are distinct.
- Every row, cache entry and draft carries `account_id`. There is no global
  timeline table.
- Exactly one **active account** per window in 1.0 — and here that is per
  *window*, not per app: a desktop can show two accounts side by side, and
  refusing to would be perverse. Each window has its own active account and its
  own navigation stack; the app's default for a new window is the last active
  account.
- Switching must be instantaneous from cache: the new account's cached home
  timeline paints before any network call.
- Per-account settings: default visibility, default language, default sensitive,
  expand-media policy, autoplay, notification preferences, which modes appear
  and in what order.
- Sync runs for **every** signed-in account, not only the visible one, so the
  unread badge is accurate. Inactive accounts get a longer interval and, where
  streaming is available, still get a socket — see
  [08 §3](08-notifications-sync.md).
- An account whose token is revoked stays in the list, marked, with its cache
  intact, until the person removes it or signs in again.
  - **As built:** a 401 on any request is confirmed with
    `GET /api/v1/accounts/verify_credentials` — a 401 from one route is not
    by itself an expired sign-in — and then the account is marked
    `needs_reauthentication`, sync stops, nothing more is sent as it, and its
    cached posts stay on screen under a banner, "Your sign-in has expired",
    with "Sign in again". A launch whose token is missing from the credential
    store restores the account in the same state. Signing in again updates
    the same row (matched by handle) and clears the mark.
- **As built (Batch 5, G04):** `AccountsModel` lists every stored account in
  order, with the active one ticked, an expired one marked, and
  `⌃⌘1`–`9` / `Ctrl+Shift+1`–`9`. Switching shows the account from its own
  token, settings and cache before any request; a page still in flight for the
  previous account is dropped. Signing out of one account revokes its token on
  its own server and deletes its token, rows and `accounts/<id>/` settings; the
  next account shows, or the sign-in screen after the last. The switcher is the
  account menu under the sidebar's account row, and Settings → Accounts.
  **Not built:** one active account per *window* (there is one window until
  G09), and sync for accounts that are not showing — only the visible account
  polls, so another account's unread count is not known.

## 7. Per-platform authentication

There is none. All three platforms use the same loopback flow, the same system
browser and the same code path. The Apple app's tvOS out-of-band dance and
watchOS credential transfer have no counterpart here and no target that needs
them.

## 8. Connecting the Nextcloud underneath

Optional, and unchanged in mechanism from
[Apple 14 §7](../../Apple/docs/14-open-questions.md).

A Social token is issued by Social's own authorisation server and is **not a
Nextcloud session**, so WebDAV and the OCS APIs refuse it. **Login Flow v2**
(`POST {root}/index.php/login/v2`, then poll the endpoint it answers with) grants
a Nextcloud **app password**; the person approves it in their own browser, so
this app never sees a password.

Offered in Settings → Nextcloud, skippable, revoked on disconnect
(`DELETE /ocs/v2.php/core/apppassword`). A plain Mastodon answers 404 to the
first call, reported as "this isn't a Nextcloud" rather than as a failure.

It unlocks two things here:

1. **Files browsing** in the composer — `PROPFIND` with `Depth: 1` against
   `/remote.php/dav/files/{loginName}/`, parsed with `QXmlStreamReader`,
   thumbnails from `/index.php/core/preview`. [07 §6](07-composer.md).
2. **The server's theming colour** — `GET /ocs/v2.php/cloud/capabilities`, which
   is public and needs no connection, but is more reliable with one.
   [05 §3](05-core-ui.md).

It does **not** unlock push. The Apple app's third use — Nextcloud's APNs push
proxy — has no desktop counterpart: the proxy terminates at APNs and FCM. A
desktop app holds its own socket instead. See
[08 §6](08-notifications-sync.md).

## 9. Reading the Nextcloud Desktop client's accounts

A desktop-only affordance, and the one place this app knows another app exists.

The Nextcloud Desktop client stores its configured accounts in an INI file:

| Platform | Path |
|---|---|
| macOS | `~/Library/Preferences/Nextcloud/nextcloud.cfg` |
| Windows | `%APPDATA%\Nextcloud\nextcloud.cfg` |
| Linux | `$XDG_CONFIG_HOME/Nextcloud/nextcloud.cfg` |

Read with `QSettings(path, QSettings::IniFormat)` at first launch only, on a
worker thread, with failure silent. From the `[Accounts]` section the app takes
**`N\url` and `N\dav_user` and nothing else**:

- **Never** `N\authType`, `N\credentials/*`, any token, or any password. There
  is nothing in this for the app to reuse — the credential is a Nextcloud app
  password and Social needs its own OAuth grant regardless — so reading one
  would be taking something for no purpose, which is the definition of
  overreach.
- The result is a list of server URLs, shown on the empty sign-in screen as
  "Servers you already use", each a button that pre-fills the field and starts
  discovery. Normal OAuth follows.
- One line under the list says where they came from, and a switch in
  Settings → Privacy turns the lookup off permanently.
- No Nextcloud Desktop installed, an unreadable file, or an empty section: the
  section is absent. Never an error.

This is worth the 40 lines it costs. The single hardest step in onboarding a
self-hosted fediverse client is knowing what to type, and on a machine running
Nextcloud Desktop the answer is already on disk.

## 10. Sign-in screen

The first screen, the same in every Aloha app, says what this is and offers
three ways to start: *A calmer and better social network*, *A client for the
social web*, then

1. **I have an account** — the field described below.
2. **Find a server with free accounts** — the Aloha Directory's open servers.
3. **Run your own server** — <https://aloha.social/docs/admin/> in the browser.

Signing in is one page with one action: a single field for the server or a
handle, and **Continue**, which finds the server and goes straight on to its
own approval page in the browser. Login and password are typed there and never
in the app: Mastodon and Nextcloud Social both refuse a password from an app,
and two-factor sign-in would not survive one. There is no stop in between: the
address was the person's whole answer, so the server's card, its rules and
"Before you start" are not steps of their own. Add Account… and an expired
sign-in begin at the field.

**Finding a server (`FindServer`, `ServerFinder`, `ServerDirectory`):** the list
is `servers.json` of <https://directory.aloha.social/lists/v1/>, fetched when the
page is opened and at no other time; nothing about the person is sent.

- **Only what is signed is shown.** A root key pinned in the app signs
  `keys.json`; a key named there signs the list (Ed25519, checked by
  OpenSSL through `SignatureVerifier`, [01 §1](01-architecture.md)). The signed
  files are kept beside the cache (`servers.json`) and checked again on every
  use: a revoked key takes its list along, an older list never replaces a
  newer one, and offline the kept one serves for 90 days.
- **Order:** servers that speak the person's language, then featured ones, then
  by chance within the directory's weights, so that newcomers spread out.
- **One server in full:** country, languages, who runs it, terms and rules from
  the list. The contact address, today's rules and whether it still takes
  people come from its own `/api/v2/instance`.
- **Create an account here** opens the server's sign-up page
  (`registrations.url`, on its own origin only) with the authorisation request
  as `return`: Aloha Social comes back to it once the account exists, and the
  app is signed in without a second step.

**As built (`SignInView`, `SignInController`):** the controller has its own
client, probe and OAuth flow, so adding an account leaves the one showing
untouched until the new one succeeds. The view fills the window when nobody is
signed in and is a dialog for Add Account… and for an expired sign-in.

- **Working:** Continue reads "Connecting…". While the browser is out the screen
  says so and offers **Copy link** (no browser came up, or the wrong one) and
  **Cancel**. Saying no on the server's page returns to the field without an
  error.
- **Failed:** the field stays, with one line under it. "Copy setup instructions
  for the admin" and Advanced → API address appear only then; the addresses that
  were tried go to the log (`aloha.ui.signin`).
- **Community rules (G95):** "By continuing you agree to the community rules";
  the words open the text. `SafetyPledge` remembers that they were agreed to.
- **No account yet:** the link under the field leads to the list of servers,
  which links to the directory's website and to joinmastodon.org. An account is
  made on a server, never in the app.
- **Read without signing in** (first sign-in only) reads the server as a guest,
  under a strip with Sign in… and Use another server.

**Not built:** the "Servers you already use" list from §9.

**As built (Batch 13, G94, G11):** the signed-in account's role is read from
verify_credentials (`role.permissions`, a string on Mastodon and Nextcloud
Social). Moderating needs `admin:read admin:write`, which the everyday
sign-in does not ask for: "Allow Moderation…" signs in again with
`OAuthFlow::kModerationScopes`, through an app registration cached under its
own key (a server refuses scopes its app row was not registered with). The
broader token then replaces the account's. "As another account" uses a
short-lived `ApiClient` with that account's stored token, for one search and
one action.

**As built (2026-12-22, sign-in end to end):**
- `OAuthFlow` makes, connects and closes its `LoopbackReceiver` in one place,
  anew for every attempt. A request that is not the callback (a favicon) gets a
  404 and does not end the wait. With no free port the sign-in says so.
- The sign-in client takes the found server's base and never a token from an
  earlier sign-in. Metadata endpoints count only on the server's own origin.
- A cached app registration is checked with a `client_credentials` request
  first; `invalid_client` registers anew. The registration a token was issued
  to is kept with the account, so signing out can revoke a moderator's token.
- No cookies (`network::makeNetworkManager`): on one manager, a Nextcloud
  session cookie of account A would win over account B's app password.
- Credentials go only to the account's own origin; a `Link` written with
  http:// is followed over https. The streaming address has to belong to the
  server's domain.
- Requests give up after 45 s without a byte (uploads 5 min).
- Some Nextcloud Social routes take only a Nextcloud login:
  `Endpoint::Auth::NextcloudLogin`, `SessionController::nextcloudApi`, sent with
  the app password of the connected Nextcloud when it is the account's own.

**As built (2026-12-22, Nextcloud Social's own features):**
- Every route is declared once in `SocialEndpoints` with the server file it was
  read from, its fields, who may ask and how it is paged. Pages call
  `session.pages` (`ServerPages`), never a path. Without the Nextcloud login a
  page shows `NextcloudNeeded`: one line and the way to connect.
- Routes the server wants the password for (`#[PasswordConfirmationRequired]`)
  are not satisfied by an app password. `PasswordDialog` asks for the person's
  own; `Endpoint::password` sends it with that one request and keeps it nowhere.
- `MockServer` answers these routes as the controllers do and refuses the wrong
  sign-in (`MockSocial.cpp`), and has the account's Files (`MockDav.cpp`).
  `tst_AlohaPages` runs the real QML against it, without a screen; a QML warning
  fails it.
- A credential store that could not be read (`lastReadFailed`) is said, never
  written down as an expired sign-in, and is tried again by "Sign in".
