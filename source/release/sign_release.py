# SPDX-License-Identifier: MIT
"""Sign a finished release folder (offline, by the owner).

    python -B release/sign_release.py --game <t5ps2|tag1> --version <v> --key <file> <folder>

<folder> holds <Name>-v<version>-Windows-x64.zip and <Name>-v<version>-source.zip, and perhaps the Linux download made by
linux/linux_archive.py, <Name>-v<version>-Linux-x64.tar.gz. This writes SHA256SUMS (of
all of them) and SHA256SUMS.sig beside them, then checks the two files the way a player's launcher does, against the
public key in games/<game>/profile.json. The key file holds one 64-digit hexadecimal seed and stays outside this checkout.
Nothing is written with a key that does not belong to that public key, and no key material is ever printed.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import sys
import zipfile

ROOT = Path(__file__).resolve().parents[1]
sys.dont_write_bytecode = True
sys.path[:0] = [str(ROOT / "launcher"), str(ROOT / "linux")]
import linux_archive  # noqa: E402


def read_seed(path):
    path = Path(path).resolve()
    if ROOT in path.parents:
        raise ValueError("The key file must stay outside this checkout.")
    try:
        seed = bytes.fromhex(path.read_text(encoding="ascii").strip())
    except ValueError:                                  # (the text of the error may quote the file)
        seed = b""
    if len(seed) != 32:
        raise ValueError("The key file must hold one 64-digit hexadecimal seed.")
    return seed


def digest(path):
    with open(path, "rb") as stream:
        return hashlib.file_digest(stream, "sha256").hexdigest()


def check_package(path, updater, version):
    """The zip is this game's release of this version, as the launcher that installs it will ask."""
    top = path.name.removesuffix("-Windows-x64.zip")
    with zipfile.ZipFile(path) as zf:
        try:
            info = json.loads(zf.read(top + "/release.json"))
        except (KeyError, ValueError):
            info = {}
    if (info.get("game"), info.get("version"), info.get("package")) != (updater.GAME_ID, version, "standalone"):
        raise ValueError(f"{path.name} is not the standalone release {version} of {updater.GAME_ID}.")


def sign(game, version, key, folder):
    os.environ["PS2L_GAME"] = game
    import release_sig
    import updater
    if updater.GAME_ID != game or not updater.CONFIGURED:
        raise ValueError(f"games/{game}/profile.json has no release repository and key.")
    if updater.version_key(version) is None or version[:1] in "vV":
        raise ValueError("The version is the tag without its leading v, e.g. 0.1.0 or 0.1.0-beta.1.")
    windows = updater.asset_name(version)
    zips = [folder / windows, folder / windows.replace("-Windows-x64.zip", "-source.zip")]
    for path in zips:
        if not path.is_file():
            raise ValueError(f"{path.name} is missing.")
        try:
            with zipfile.ZipFile(path) as zf:
                broken = zf.testzip()
        except zipfile.BadZipFile:
            broken = path.name
        if broken:
            raise ValueError(f"{path.name} is damaged.")
    check_package(zips[0], updater, version)
    linux = folder / linux_archive.name_for(windows)
    if linux.is_file():                 # the Linux download: the same files as the zip
        linux_archive.check(zips[0], linux)
        zips.append(linux)
    seed = read_seed(key)
    public = release_sig.public_key(seed)
    if public.hex() not in updater.RELEASE_PUBLIC_KEYS:
        raise ValueError(f"This key does not belong to the public key in games/{game}/profile.json.")
    sums = "".join(f"{digest(path)}  {path.name}\n" for path in sorted(zips, key=lambda p: p.name)).encode()
    signature = release_sig.make_sig_file(seed, version, sums).encode()
    (folder / "SHA256SUMS").write_bytes(sums)
    (folder / release_sig.SIG_ASSET).write_bytes(signature)
    # What the player's launcher will do with the files as they are on the disk now.
    sums = (folder / "SHA256SUMS").read_bytes()
    release_sig.check_sig_file((folder / release_sig.SIG_ASSET).read_bytes(), version, sums,
                               updater.RELEASE_PUBLIC_KEYS)
    for path in zips:
        if updater.parse_sums(sums.decode(), path.name) != digest(path):
            raise ValueError(f"{path.name} does not match SHA256SUMS.")
    return public.hex()


def main(argv=None):
    p = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    p.add_argument("--game", choices=("t5ps2", "tag1"), required=True)
    p.add_argument("--version", required=True)
    p.add_argument("--key", required=True, type=Path)
    p.add_argument("folder", type=Path)
    a = p.parse_args(argv)
    try:
        public = sign(a.game, a.version, a.key, a.folder)
    except (OSError, ValueError) as error:
        print("Not signed: " + (str(error) if isinstance(error, ValueError) else "cannot read or write a file"),
              file=sys.stderr)
        return 1
    print(f"signed {a.game} {a.version}: SHA256SUMS and SHA256SUMS.sig are right\npublic key {public}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
