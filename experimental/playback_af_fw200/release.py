"""Reproduce the camera trial or bundle its unchanged module with notices."""
import argparse
from hashlib import sha256
import json
from pathlib import Path
from zipfile import ZIP_STORED, ZipFile, ZipInfo

ROOT = Path(__file__).resolve().parent
BUILD = ROOT / "build"
MODULE = "PlaybackAF.mod"
ENTRY = "mods/" + MODULE
ARCHIVE = "PlaybackAF-ILCE7C-FW200-R4.zip"
SHARE_ARCHIVE = "PlaybackAF-ILCE7C-FW200-R4-with-notices.zip"


def ensure(ok, reason):
    if not ok:
        raise ValueError(reason)


def package(out, with_notices=False):
    source = (ROOT / MODULE).read_bytes()
    digest = sha256(source).hexdigest()
    manifest = json.loads((BUILD / "manifest.json").read_text())
    ensure(manifest == json.loads((ROOT / "tests/manifest.json").read_text()),
           "Rebuild differs from the tested release")
    ensure(source == (BUILD / MODULE).read_bytes() and digest == manifest["sha256"],
           "Module and build do not match")
    ensure(manifest["hooks"] == 0 and not manifest["auto_on"], "Unexpected module options")
    files = {ENTRY: source}
    if with_notices:
        for name in ("LICENSE", "NOTICE", "THIRD_PARTY_NOTICES.md"):
            files[name] = (ROOT.parents[1] / name).read_bytes()
        files["MANIFEST.sha256"] = "".join(
            f"{sha256(data).hexdigest()}  {name}\n" for name, data in files.items()
        ).encode("ascii")
    out.mkdir(exist_ok=True, parents=True)
    dest = out / (SHARE_ARCHIVE if with_notices else ARCHIVE)
    with ZipFile(dest, "w") as release:
        for name, data in files.items():
            member = ZipInfo(name, (2026, 12, 27, 0, 0, 0))
            member.compress_type = ZIP_STORED
            member.external_attr = 0o100644 << 16
            member.create_system = 3
            release.writestr(member, data)
    with ZipFile(dest) as z:
        ensure(z.namelist() == list(files) and not z.testzip() and
               all(z.read(name) == data for name, data in files.items()),
               "Unexpected archive content")
    return digest


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("out", type=Path, help="local output directory")
    parser.add_argument("--with-notices", action="store_true",
                        help="include the project notices and checksums for redistribution")
    args = parser.parse_args()
    print(package(args.out, args.with_notices), ENTRY)
