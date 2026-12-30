"""Writes the two files of the website that follow the releases.

payloads.json  the source for PS5 Payload Manager, with the newest release that is not a pre-release
               (https://github.com/itsPLK/ps5-payload-manager/blob/main/CUSTOM_REPOSITORIES.md)
releases.json  a copy of all releases, for when GitHub does not answer a visitor

python3 site_data.py <GitHub's list of releases> <owner/repository> <folder of the website> [version]
The version, if given, has to be in the list.
"""

import json
import re
import sys
from pathlib import Path

TAG = re.compile(r"leonidapro-v(\d+)\.(\d+)\.(\d+)")
KEPT = ("tag_name", "name", "published_at", "prerelease", "draft", "html_url", "body")
KEPT_OF_FILE = ("name", "size", "browser_download_url")


def version_of(release):
    return tuple(map(int, TAG.fullmatch(release["tag_name"]).groups()))


def payload_of(release, repository):
    version = "v" + ".".join(map(str, version_of(release)))
    file = next((a for a in release["assets"] if a["name"] == f"LeonidaPro-{version}.elf"), None)
    if not file:
        sys.exit(f"{release['tag_name']} has no LeonidaPro-{version}.elf")
    checksum = (file.get("digest") or "").removeprefix("sha256:")
    if not re.fullmatch(r"[0-9a-f]{64}", checksum):
        sys.exit(f"GitHub gives no SHA-256 for {file['name']}")
    return {
        "id": "leonidapro",  # never change this: favorites and autoload on the PS5 follow it
        "name": "LeonidaPro",
        "filename": file["name"],
        "url": file["browser_download_url"],
        "version": version,
        "last_update": release["published_at"][:10],
        "description": "A story-mode menu for GTA VI: teleports to over 10,000 places, collectibles, "
        "vehicles, weapons, world and camera. For PPSA01547 and PPSA38500, game versions 01.002.001 "
        "and 01.003.001, and PPSA29660 with 01.003.001. Open it with R3 + D-pad Right.",
        "category": "Game Menus",
        "checksum": checksum,
        "author": repository.split("/")[0],
        "icon_key": "leonidapro",
        "source": f"https://github.com/{repository}",
        "details_url": f"https://raw.githubusercontent.com/{repository}/HEAD/README.md",
    }


def write(path, data):
    path.write_text(json.dumps(data, indent=1, ensure_ascii=False) + "\n", encoding="utf-8")


def main(list_file, repository, folder, expected=None):
    releases = json.loads(Path(list_file).read_text(encoding="utf-8"))
    releases = [r for r in releases if not r["draft"] and TAG.fullmatch(r["tag_name"])]
    releases.sort(key=version_of, reverse=True)
    if expected and f"leonidapro-v{expected}" not in [r["tag_name"] for r in releases]:
        sys.exit(f"{expected} is not in GitHub's list yet")
    newest = next((r for r in releases if not r["prerelease"]), None)
    if not newest:
        sys.exit("There is no release to offer")
    payload = payload_of(newest, repository)
    source = {"name": "LeonidaPro", "icons_url": "icons.json", "payloads": [payload]}
    write(Path(folder, "payloads.json"), source)
    write(
        Path(folder, "releases.json"),
        [
            {k: r[k] for k in KEPT} | {"assets": [{k: a[k] for k in KEPT_OF_FILE} for a in r["assets"]]}
            for r in releases
        ],
    )
    print(payload["version"], payload["checksum"], payload["url"])


if __name__ == "__main__":
    main(*sys.argv[1:])
