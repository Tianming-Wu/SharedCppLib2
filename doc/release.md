# Release standards

[中文](zh_CN/release.md)

SCL2 ships source releases from `main`. [CHANGELOG.md](../CHANGELOG.md) is the release history.
These standards were first written in October 2026. Earlier entries retain their original format.

## Changelog

- Write a changelog entry by hand in the same commit as each user-visible change. The top
  `### [Unreleased]` section covers committed work awaiting release. Leave work in progress out.
- Use one line per bullet beginning with `New:`, `Changed:`, `Fixed:` or `Removed:`.
  Name the module and describe the effect on users. For breaking changes, identify calls or
  build options to migrate and which consumers need rebuilding.
- Aim for accuracy during development. Some entries may be missing or imprecise until the
  full review of the pending section before each release.
- At release time, rename `### [Unreleased]` in place to `### vx.y.z`, for example `### v3.9.1`.
  **Do not copy the entries or add an empty `### [Unreleased]` section.** When the next change
  needs an entry, manually recreate the heading above the latest release in the same commit as
  that first entry.

## Version numbers

Propose a version based on the most significant change since the last release tag. Explain the
compatibility impact and **confirm the version with the maintainer before releasing**.

| Increment | Applies to |
| --- | --- |
| MAJOR | An API or ABI break in a module past early development |
| MINOR | New modules, features or changes in behaviour |
| PATCH | Fixes that preserve the API |

Only [standalone modules](standalone_module.md) have a `version:` field in the
`[SCL_STANDALONE_MODULE]` block of their header. Bump it for release-worthy module changes and
record them in the library changelog. Module and library versions advance independently.

## Before release

1. Each commit must build on its own. Developers or their agents handle routine pushes as authorised.
2. Check remote branches and tags. Make sure `main` includes the intended commits from `dev`.
   Review all of `### [Unreleased]` against the commits and net diff since the last release tag.
   Fill gaps, correct errors, merge duplicates and remove reverted or superseded claims.
   Check compatibility and migration guidance in particular. Changelog corrections can go in
   the version update commit. Commit code fixes and other documentation changes separately first.
3. Build and test the committed release candidate on `main` without relying on local changes.
   **The build and tests must pass before the release commit.** Choose platforms and configurations
   according to the changes and report what was and was not verified. In a standalone build,
   enable CTest with `-DBUILD_TESTING=ON`. For event changes, also check `-DSCL2_BUILD_EVENT=ON`.

## Release commit and tag

On `main`, create one commit titled `chore: release x.y.z` containing only these two edits.

| File | Change |
| --- | --- |
| `CHANGELOG.md` | Correct this release's entries and rename `### [Unreleased]` to `### vx.y.z` |
| `CMakeLists.txt` | Update the library version in `project(SharedCppLib2 VERSION x.y.z ...)` |

Create the matching lightweight tag `vx.y.z` on that commit. Omit the `v` in the commit title
and the CMake version.

## Push and publish on GitHub

1. Push any outstanding release-related commits on `dev` and `main`, then push the release tag.
   Verify the remote branches and check that the tag points to the release commit on `main`.
2. Starting with the first release after `v3.9.1`, publish a GitHub Release from the pushed tag.
   Use that version's changelog entries as the body. Keep no separate release notes in the
   repository. Omit the install tree and compiled binaries from the release assets.
3. Verify that the GitHub Release is public to repository readers. Report the version, tagged
   commit and release URL to the maintainer.
