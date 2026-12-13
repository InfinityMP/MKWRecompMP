"""Assemble the release's zip (run by release.ps1, and by release.sh publish).

    python tools/release/make_zips.py <version> <dir>

<dir> holds the draft's working file mkwmp-mod-build.zip (tools/release/windows.ps1: the mod's package as
native/probe/build_plugin.py --package makes it). Writes into it:

  mkwmp-mod-<version>.zip               the MKWMP mod for mkw-recomp, byte for byte the working file, checked:
    mkwmp/mod.json, mkwmp/plugin/...    everything under mkwmp/ (extracted into mkw-recomp's mods/ folder: the
                                        player's guide is docs/MKW-RECOMP.md), mod.json naming <version>, with
    mkwmp/LICENSE, NOTICE.md, licenses/ the licenses (up to 2.0.6 in the server's zip). It is also what the mod's own
                                        updater downloads.

With SHA256SUMS and SHA256SUMS.sig (sign_sums.py over this zip) it is the whole release: nothing loose. The server
is the image ghcr.io/infinitymp/mkwrecompmp-server (.github/workflows/server-image.yml), not a release asset.
"""

import io
import json
import pathlib
import sys
import zipfile

WORK = "mkwmp-mod-build.zip"
LICENSES = ("mkwmp/LICENSE", "mkwmp/NOTICE.md")


def mod_zip(version, folder):
    """The mod as its asset: the working file, unchanged, checked to be the mod's layout and this version."""
    work = folder / WORK
    if not work.is_file():
        sys.exit(f"no {work}: tools/release/windows.ps1 uploads it to the draft")
    data = work.read_bytes()
    with zipfile.ZipFile(io.BytesIO(data)) as zf:
        names = zf.namelist()
        for name in names:
            parts = pathlib.PurePosixPath(name).parts
            if name.startswith("/") or "\\" in name or ":" in name or any(p in ("", ".", "..") for p in parts):
                sys.exit(f"{WORK}: unsafe path {name!r}")
        if "mkwmp/mod.json" not in names or any(not n.startswith("mkwmp/") for n in names):
            sys.exit(f"{WORK} is not the mod's package (mkwmp/mod.json, everything under mkwmp/)")
        if not any(n.startswith("mkwmp/plugin/") for n in names):
            sys.exit(f"{WORK} has no mkwmp/plugin/: no plugin library was packaged")
        if not set(LICENSES) <= set(names) or not any(n.startswith("mkwmp/licenses/") for n in names):
            sys.exit(f"{WORK} has no mkwmp/LICENSE, NOTICE.md and licenses/: build_plugin.py --package puts them in")
        said = json.loads(zf.read("mkwmp/mod.json")).get("version")
        if said != version:
            sys.exit(f"{WORK}: mod.json says version {said!r}, not {version}")
    out = folder / f"mkwmp-mod-{version}.zip"
    out.write_bytes(data)
    return out


def main():
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    version, folder = sys.argv[1], pathlib.Path(sys.argv[2]).resolve()
    print(mod_zip(version, folder).name)


if __name__ == "__main__":
    main()
