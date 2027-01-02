<!-- SPDX-License-Identifier: GPL-3.0-or-later -->
# Contributing

Thank you for helping. This page is what you need to know before a pull request.

## Build and test

The [README](README.md#build-it) lists what to install: Qt 6.8 or newer, CMake
3.28, Ninja, a C++23 compiler, OpenSSL 3.0 or newer and libmpv.

```sh
cmake -S . -B build -G Ninja -DALOHA_WARNINGS_AS_ERRORS=ON
cmake --build build
QT_QPA_PLATFORM=offscreen ctest --test-dir build --output-on-failure
```

On Windows, `fetch-libmpv.ps1` and `fetch-openssl.ps1` in `app/packaging/windows/`
get the libmpv and the OpenSSL that CI uses. Without libmpv, `-DALOHA_WITH_MPV=OFF` builds everything but video.

No test talks to a real server, your keychain or your account.

## What a change should have

- **A test.** For a bug, one that fails before the fix.
- **One topic.** Two small pull requests are easier to read than one large one.
- **Plain words** in the interface and in the commit message: what was wrong,
  what is different now.
- **Keyboard and screen reader.** Every control can be reached with Tab and has
  an `Accessible.name`. Text keeps a contrast of 4.5 to 1.
- **Foreign text is only text.** What comes from a server goes into
  `Text.PlainText`, or through `AlohaHTML`.
- **Strings** in `qsTr()` or `tr()`. English is the source; German lives in
  `app/i18n/alohasocial_de.ts`.
- **The licence line** `SPDX-License-Identifier: GPL-3.0-or-later` at the top of
  every new source file.

CI checks the build and the tests on Linux, Windows and macOS.

## What to talk about first

Open an issue before you add a dependency, a setting, or anything that sends
data somewhere new. The app has no analytics and no crash reporter, and that
stays so. The design documents in [`docs/`](docs/00-overview.md) say how things
are meant to work and what is left out on purpose. Please update them when your
change makes them wrong.

## Bugs and security

Bugs go to the [issue tracker](https://github.com/AlohaSocial/Desktop/issues), with the
version from Settings → About. Please do not write up a security problem in a public
issue: use "Report a vulnerability" on the repository's Security tab.

## Licence

Your contribution is licensed under the GPL, version 3 or later, like the rest.
