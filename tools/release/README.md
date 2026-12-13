# Releasing MKWMP

Manual, from this Windows PC. A release is the **MKWMP mod** for mkw-recomp, nothing else: the MKWMP launcher was
retired in 1.6.5 and is no longer built (1.7.0 is the first release without it), and the **server** zip ended with
2.0.6. Publishing a release starts `.github/workflows/server-image.yml`, the only part CI builds: the server image
from the release's tag, `ghcr.io/infinitymp/mkwrecompmp-server:<version>` and `:latest`. The detail is in the header of
each script.

1. Set the version in `VERSION` (and `version` in `rust/Cargo.toml`). Write the notes at the top of
   `tools/release/notes.md` and the section in `CHANGELOG.md`. The release gets only that top section (up to its first
   `---`), never the older versions below it. The notes say what this version changes: no line on how old versions
   update. Commit and push.
2. `tools/release/release.ps1 -Zig <zig.exe> -DryRun`: builds the mod (with voice chat and the camera, for Windows
   and Linux), makes its zip and signs `SHA256SUMS`; creates the draft when there is none. Nothing is uploaded.
3. `tools/release/release.ps1 -Zig <zig.exe>`: the same, then uploads, checks the three assets and publishes.
   Publishing starts the server image's workflow (Actions › server-image); it can also be run by hand with the tag.

The release key is `~/.mkwmp/release-ed25519.key` on this PC (or `MKWMP_RELEASE_KEY`): never in a repository, never
printed. `windows.ps1` alone builds the mod package; `release.sh` is the former Mac flow, kept for reference.

The release holds exactly three assets: `mkwmp-mod-<version>.zip` (with `LICENSE`, `NOTICE.md` and `licenses/`),
`SHA256SUMS` and `SHA256SUMS.sig` (`# mkwmp <version>` in the signed list, signed with the release key).

## Stable release: `X.Y.Z`

Tag `v<version>`, marked **Latest**. Every mod on the Stable channel offers it in Options › About; a server that names
it as `minModVersion` makes it required for online play there.

## Test version (the alpha channel): `X.Y.Z-rc.N`

The same four steps with a version like `1.7.1-rc.1`. The scripts then, by themselves:

- tag the release **`alpha-v<version>`** (`alpha-v1.7.1-rc.1`), not `v<version>`;
- create and publish it as a GitHub **prerelease** with `--latest=false`, and `publish` stops with an error if
  GitHub's "Latest" is the test version afterwards;
- refuse any other suffix (`-beta.1`, `-rc1`, `-rc.01`): only `-rc.N` is a test version.

Everything else is the same: the same three assets, the same release key. The mod's updater verifies a test version
exactly as it verifies a stable one.

Who gets it: mods whose **Options › About › Update channel** is **Alpha** (the mod setting `update_channel = alpha`),
the highest of stable and `-rc.N`. A mod on **Stable** never does. README's download links follow "Latest" and the
server image's `latest` tag follows stable releases: neither sees a test version, whose image is `<version>` and
`alpha`.

Order of things:

- `1.7.1-rc.1`, `1.7.1-rc.2`, … then the release `1.7.1` (plain version, `v1.7.1`, Latest): alpha players get it
  too, since `1.7.1` is newer than `1.7.1-rc.N`.
- Never reuse a version, and never publish a test version below the newest stable release (nobody would take it).
- Withdrawing a test version: delete the GitHub release (and its tag). Alpha players who already have it stay on it
  until the next one; switching the channel back to Stable offers the newest stable release again only once it is
  newer than theirs.
