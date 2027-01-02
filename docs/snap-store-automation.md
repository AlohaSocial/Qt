<!-- SPDX-License-Identifier: GPL-3.0-or-later -->
# Maintainer runbook: automated Snap Store releases

The [Aloha Social Snap](https://snapcraft.io/aloha-social) already exists and
the `latest/edge` preview is available. The project already has a native
[Snap packages workflow](../.github/workflows/snap.yml), merged in PR #60.
It builds amd64 and arm64 packages and tests installation under strict
confinement. **The remaining task is to configure the upstream repository
and the existing publisher account, not to create another build workflow.**

This runbook is for an authorized repository administrator and the Snap
publisher, including maintainers using a coding agent to assist. A PR merge
does not configure GitHub environments or activate external publication.
All production publication steps below require the maintainer's approval.
Keep credentials out of code, review comments, chat transcripts, CI logs and
agent prompts.

## 1. Confirm prerequisites and responsibility

- [ ] Work in [AlohaSocial/Desktop](https://github.com/AlohaSocial/Desktop),
  not a contributor's fork. Confirm the current main branch contains
  `.github/workflows/snap.yml` and `snap/local/release.py`.
- [ ] A repository administrator configures the deployment environment and
  its secret. Ordinary write access is sufficient to manage repository-level
  Actions variables, but not to configure environment secrets or protection
  rules. No organization-wide admin access is needed for this task.
- [ ] An authorized collaborator or owner of the existing `aloha-social` Snap
  creates the limited publishing credential. Do not register another name or
  create a new publisher. Check `snapcraft whoami` and
  `snapcraft status aloha-social` locally.
- [ ] Complete the real-device acceptance checklist in
  [Snap packaging and releases](snap-store-release.md#ci-artifacts-and-acceptance),
  including the desktop icon, cursor, font, login, media and refresh behavior
  on both architectures. Existing headless CI success is not a replacement
  for that acceptance.
- [ ] Verify the current Store listing and any outstanding review/interface
  requirements. Do not promote the current edge revision to stable merely
  to test CI.

Optional read-only GitHub CLI checks (run as the authorized maintainer):

```sh
gh auth status
gh api repos/AlohaSocial/Desktop --jq '.permissions'
gh workflow view snap.yml -R AlohaSocial/Desktop
gh release list -R AlohaSocial/Desktop
```

If `admin` is false, ask a repository administrator to perform step 2.
If a permission lookup is denied, stop that operation rather than switching
accounts or loosening access controls.

## 2. Configure the GitHub environment (administrator)

1. Open [Desktop Settings → Environments](https://github.com/AlohaSocial/Desktop/settings/environments).
2. Create or inspect the environment named exactly **`snap-store`**.
3. Restrict its deployment refs using **Selected branches and tags**:
   allow the branch `main` for explicitly requested edge previews, and
   the tag pattern `v*` for releases. Configure branch and tag patterns
   separately. Protect release tags with appropriate repository rules so
   untrusted contributors cannot create or change them. The reviewer must
   verify that each released tag points to reviewed code on the intended
   upstream branch and contains the Snap workflow.
4. Configure at least one authorized human release reviewer; prevent
   self-review if the repository has another authorized reviewer available.
   Do not allow this protection to be bypassed casually. Automatic builds
   still run; the store-publish job waits at this approval gate.
5. The environment secret must be named
   **`SNAPCRAFT_STORE_CREDENTIALS`**, not a repository variable. Use step 3
   to supply its value. Do not add a duplicate repository-wide secret.

See [GitHub environment configuration](https://docs.github.com/en/actions/how-tos/deploy/configure-and-manage-deployments/manage-environments).
A contributor's coding agent can inspect the configuration and prepare
commands, but must not ask for raw credentials, change access or approve
the deployment on behalf of the reviewer.

## 3. Create and store narrowly scoped credentials (publisher + admin)

On a trusted Ubuntu machine with the current stable Snapcraft and GitHub CLI,
the Snap publisher can sign in interactively. The account must have publishing
access to the existing `aloha-social` name. For the first end-to-end test,
issue a token restricted to **edge**. Once acceptance is complete and the team
approves regular publication, repeat with
`channels=edge,beta,candidate,stable`.

Run the following only with the publisher's authorization and the GitHub
repository administrator's session. If they are different people, arrange
the credential handoff through an approved secret manager or have the
administrator enter it directly in the environment secret editor. Do not
put it in a message, paste it into an AI session, or share account passwords.

```bash
# Human-operated example on Ubuntu; do not enable shell tracing.
set -euo pipefail
set +x
umask 077
work="$(mktemp -d)"
token="$work/snap-store-credential"
trap 'rm -f -- "$token"; rmdir -- "$work"' EXIT

# Start with edge only. After successful acceptance and approval, use
# channels=edge,beta,candidate,stable when rotating the credential.
channels=edge
expiry="$(date -u -d '+90 days' +%Y-%m-%dT%H:%M:%SZ)"

snapcraft export-login \
  --snaps=aloha-social \
  --channels="$channels" \
  --acls=package_access,package_push,package_update,package_release \
  --expires="$expiry" "$token"

# Verify account, scope and expiration without printing the secret.
SNAPCRAFT_STORE_CREDENTIALS="$(cat "$token")" snapcraft whoami
SNAPCRAFT_STORE_CREDENTIALS="$(cat "$token")" snapcraft status aloha-social

# This must target the upstream protected environment (admin required).
gh secret set SNAPCRAFT_STORE_CREDENTIALS \
  --repo AlohaSocial/Desktop --env snap-store < "$token"
gh secret list --repo AlohaSocial/Desktop --env snap-store
```

The `whoami` output should identify the intended publisher and requested
permissions, channels and expiry. If upload or status access is denied,
verify the publisher relationship and scoped token; do not broaden it to
unrelated snaps or register another name. The four ACLs above follow
[Canonical's CI guidance](https://github.com/canonical/action-publish#store-login);
see also [Snapcraft authentication](https://documentation.ubuntu.com/snapcraft/stable/how-to/publishing/authenticate/).
GitHub will not return the saved secret value. Only verify the secret's name
and presence. Record the expiration date separately from the token and
arrange rotation before expiry.

## 4. Validate without publishing

Keep `SNAP_AUTO_PUBLISH` unset or equal to `false` until the preceding
checks and environment protection are complete. A manual run on main
with input `channel=none` builds and tests without publication:

```sh
gh workflow run snap.yml -R AlohaSocial/Desktop --ref main -f channel=none
gh run list -R AlohaSocial/Desktop --workflow snap.yml --limit 5
# Substitute the ID of the new manual run, then:
gh run watch RUN_ID -R AlohaSocial/Desktop --exit-status
```

Inspect the exact new run in [Actions](https://github.com/AlohaSocial/Desktop/actions/workflows/snap.yml).
The `prepare` and both `Build and smoke-test` matrix jobs must succeed.
The `publish` job must be skipped. Download and independently check the
`snap-amd64` and `snap-arm64` artifacts if needed:

```sh
# Substitute the verified build run ID; use a fresh destination every time.
out="$(mktemp -d)"
gh run download RUN_ID -R AlohaSocial/Desktop \
  -n snap-amd64 -n snap-arm64 -D "$out"
(cd "$out/snap-amd64" && sha256sum --strict -c SHA256SUMS)
(cd "$out/snap-arm64" && sha256sum --strict -c SHA256SUMS)
```

Test actual signed Store revisions on the target systems as appropriate.
Do not install an unsigned test artifact with relaxed confinement. Never
treat a failed native test as a passing release.

## 5. Enable and test an approved edge deployment

Only after acceptance, environment protection and the scoped secret are
verified, the authorized maintainer may enable publication:

```sh
gh variable set SNAP_AUTO_PUBLISH -R AlohaSocial/Desktop --body true
gh variable list -R AlohaSocial/Desktop
```

UI alternative: **Settings → Secrets and variables → Actions → Variables →
New repository variable**, name `SNAP_AUTO_PUBLISH`, value lowercase `true`.
Do not store the credential here.

For a deliberately approved preview, dispatch the upstream workflow on
`main` with `edge` (this is a real upload to the public edge channel):

```sh
gh workflow run snap.yml -R AlohaSocial/Desktop --ref main -f channel=edge
```

When the two builds pass, the designated maintainer reviews the commit,
artifacts, target channel and deployment, then approves the `snap-store`
environment job in Actions. That job verifies the artifact checksums and
uploads both builds to edge. Verify completion in Actions and in the
[Store releases dashboard](https://snapcraft.io/aloha-social/releases)
or with `snapcraft status aloha-social` and `snapcraft revisions aloha-social`.
A released revision has a separate revision number for each architecture.
Confirm that amd64 and arm64 have the intended version in `latest/edge`;
test an actual update from an existing edge installation on both.

If the edge validation passes and regular releases have been approved,
rotate the edge-only credential in step 3 to the four supported channels.
Retain the protected environment and reviewer gate. The pipeline builds
automatically on a release event; the final deployment remains reviewed.
Changing that approval policy is a separate maintainer decision.

## 6. Routine tagged releases

No additional CI workflow is necessary. A **published GitHub Release** at an
approved tag starts the existing pipeline. Merely pushing a tag, creating a
draft or pushing to main does not publish to the Store. If a separate release
workflow is used, make sure it actually emits a release event eligible to
trigger other workflows (events created by the default `GITHUB_TOKEN`
normally do not trigger them); a maintainer publishing the release through
GitHub is the straightforward route.

The version in `CMakeLists.txt` at that tag must match the numerical part of
the release tag. The tag must contain `.github/workflows/snap.yml` and the
approved packaging fixes; do not reuse an old release tag that predates them.

| Trigger | Required form | Destination |
| --- | --- | --- |
| Manual build only | main, `channel=none` | none |
| Approved manual preview | main, `channel=edge` | `latest/edge` |
| Published prerelease | `vX.Y.Z-beta.N`, prerelease selected | `latest/beta` |
| Published release candidate | `vX.Y.Z-rc.N`, prerelease selected | `latest/candidate` |
| Published official release | `vX.Y.Z`, not a prerelease | `latest/stable` |

For each future release, review the exact Git tag and CMake version, wait for
both native builds and smoke tests, approve the environment deployment, and
confirm both architecture revisions reached the expected channel. Store
review may delay availability; a successful upload is not by itself proof
that both revisions are live. No manual upload is needed in the normal
successful path.

See [GitHub workflow event behavior](https://docs.github.com/en/actions/how-tos/writing-workflows/choosing-when-your-workflow-runs/triggering-a-workflow)
and [Snapcraft channel and revision management](https://documentation.ubuntu.com/snapcraft/stable/how-to/publishing/manage-revisions-and-releases/).

## 7. Failures, rollback and ongoing maintenance

- **Publish skipped:** inspect exact repo, event/ref, `prepare` output and
  the repository variable. That is expected for PRs, pushes and build-only
  manual runs. Never force publishing from those events.
- **Publish waiting:** inspect the protected environment and ask the named
  reviewer to review the deployment. Do not bypass approval.
- **Missing credentials / forbidden:** check environment name, secret
  presence, expiry, publisher and snap/channel ACL. Rotate the scoped
  credential securely as needed.
- **Build or smoke test fails:** fix the defect and repeat the normal CI
  path; never bypass strict install, checksums or matrix jobs.
- **One architecture fails to publish:** inspect the Store first. Do not
  blindly rerun both uploads (that can create new revisions). The release
  maintainer determines the missing architecture, verifies the intended
  artifact checksum and, if approved, completes only the missing upload or
  restores the prior known-good revision in that channel.
- **Disable future publication:** set `SNAP_AUTO_PUBLISH=false`. This does
  not cancel an already running publish job or withdraw published revisions.
  A maintainer can cancel a pending/running deployment and review actual
  channel status. On credential compromise, revoke/rotate the credential
  and audit Store revisions and GitHub deployment history.
- **Rollback:** record the previous known-good revision for *each*
  architecture before a release. If a rollback is approved, use Snapcraft's
  release operation to re-promote the correct prior revision to the affected
  channel; verify both architectures afterward. Do not delete the snap,
  retag an existing Git release, disable confinement or downgrade unrelated
  packages.

Completion evidence for the maintainers: record the protected environment
name, repository opt-in state, credential scope and expiry (not its value),
the successful build and deployment run URLs, and Store channel versions and
revision numbers for both architectures. This documentation does not activate
publishing or change any live settings; those actions remain with the
authorized maintainers.
