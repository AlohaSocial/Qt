<!-- SPDX-License-Identifier: GPL-3.0-or-later -->
# Microsoft Store release automation

The first publication is a manual Partner Center submission. Once it is published,
the opt-in workflow can submit future stable GitHub releases under the same Store
identity. Microsoft still performs its certification and signing; a successful
GitHub job does not mean the update is already visible in the Store.

## Package versus Store listing

The separate Store package workflow produces an unsigned desktop MSIX bundle
containing native x64 and ARM64 packages. The package manifest supplies the
assigned identity and publisher, display name, short description, English and
German resources and original app icons (44, 50 and 150 pixels). This is not the
public product listing. In Partner Center complete the localized Store listings:
description, screenshots, optional listing artwork, support and privacy URLs,
age ratings, categories, availability, pricing, and certification declarations.
These are reviewed separately from the executable package. The update workflow
clones the published submission and retains its listing and declaration data;
it does not replace screenshots or translations or change age ratings.

## One-time setup (maintainers only)

1. Merge the Store package workflow before using the release workflow. Submit
   its first stable bundle manually to product **9N10XTQZTGKT**, identity
   **AlohaSocial.AlohaSocial**, and wait until it is published.
2. Follow [Microsoft's submission API prerequisites](https://learn.microsoft.com/windows/uwp/monetize/create-and-manage-submissions-using-windows-store-services)
   to associate an Entra application with Partner Center and grant it the minimum
   applicable submission permissions. Use a dedicated credential and rotate it.
3. In repository Settings → Environments create **microsoft-store**. Restrict its
   deployment branches/tags to trusted main and protected stable version tags;
   initially require maintainer approval. Add **environment secrets**
   `MS_STORE_TENANT_ID`, `MS_STORE_CLIENT_ID`, `MS_STORE_CLIENT_SECRET`.
   Never put these in source, artifacts, PRs or chat.
4. Only when maintainers explicitly want automatic publication after certification,
   set the repository Actions variable `MS_STORE_AUTO_PUBLISH` to `true`.
   With the variable absent or false, packaging and verification still work, but
   the publishing job is skipped. Environment approval can remain required.

## Subsequent release

Publish a normal, non-draft, non-prerelease GitHub release `vMAJOR.MINOR.PATCH`
on upstream main, incrementing the CMake version. The release workflow locates
the successful **Microsoft Store packages** run for the exact tag and commit, or
dispatches that build once if none exists. It checks both inner MSIX identities,
architectures, versions, device family and assets, downloads only the named
artifact, and verifies its SHA-256 again before upload. A failed build blocks
submission (no automatic retry). The verified artifact can also be downloaded
for a manual submission.

An authorized maintainer can run the release workflow manually from main for the
latest published stable tag. Old tags, prereleases, forks and PRs cannot publish.
The publishing job refuses existing in-progress submissions, refuses downgrades,
skips an already-published equal version, and never deletes an existing draft.
It clones the latest published submission, replaces its desktop package set,
uploads a ZIP containing the new bundle, and commits only after upload succeeds.
It sets the submission to publish immediately *after Microsoft certification*,
without altering the published listing, pricing, accessibility declaration or
device availability. An active staged rollout is not replaced automatically.

If an API operation fails after creating a draft, inspect its ID in Partner Center
before doing anything else. Do not mix UI edits with an API-created draft. The
workflow intentionally stops rather than deleting or guessing at recovery. The
first publication, credentials, actual certification and real Store submission
must be performed/verified by maintainers.

Reference: [Microsoft Store submission API](https://learn.microsoft.com/windows/uwp/monetize/manage-app-submissions),
[Store listing screenshots and images](https://learn.microsoft.com/windows/apps/publish/publish-your-app/msix/app-screenshots-and-images),
[Store package upload](https://learn.microsoft.com/windows/apps/publish/publish-your-app/upload-app-packages).
