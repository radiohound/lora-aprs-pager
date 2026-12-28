#!/usr/bin/env python3
"""Build the web site (GitHub Pages) into a folder: the map maker at the root and the web installer under install/.

    python3 tools/make_site.py <out> [--files <folder with the release files>]

The installer's firmware is the release named in web/installer/release.json, downloaded from GitHub and checked against the SHA-256
there. The pager's files are its "files"; the T-Deck Plus's are under "tdeck", with their own tag and date. While there is no "tdeck"
entry the page says the T-Deck Plus is not released yet and offers no button for it. The T-Beam 1W's files are under "tbeam" and the T3's
under "t3". Each device has its own manifest and firmware folder.
The full image is cut into the parts a device needs (bootloader, partition table, boot selector, application) so that an update does not
write over the saved settings (they live between 0x9000 and 0xe000, which no part covers).
"""
import argparse, hashlib, json, os, shutil, sys, urllib.request

REPO = "radiohound/lora-aprs-pager"
PARTS = (("bootloader.bin", 0x0, 0x8000), ("partitions.bin", 0x8000, 0x9000), ("boot_app0.bin", 0xE000, 0x10000))
SETTINGS = (0x9000, 0xE000)
SHOTS = ("pager-photo.jpg", "tdeck-photo.jpg", "tbeam-photo.jpg", "t3-photo.jpg", "demo-streets.png", "demo-terrain.png", "demo-heading-up.png", "gps-screen.png", "compose.png")


def fetch(root, rel, spec, folder):
    if folder:
        data = open(os.path.join(folder, spec["name"]), "rb").read()
    else:
        with urllib.request.urlopen(f"https://github.com/{REPO}/releases/download/{rel}/{spec['name']}", timeout=120) as r:
            data = r.read()
    got = hashlib.sha256(data).hexdigest()
    if got != spec["sha256"]:
        sys.exit(f"{spec['name']}: SHA-256 is {got}, release.json says {spec['sha256']}")
    return data


def parts_of(full, app, boot=0x0):
    """The pieces to write, as (name, address, bytes). `boot` is where the chip wants its bootloader. Raises ValueError when the files are not
    what they should be."""
    if full[boot:boot + 1] != b"\xe9" or app[0:1] != b"\xe9":
        raise ValueError("not ESP32 images")
    if full[0x10000:] != app:
        raise ValueError("the application in the full image differs from the application file")
    if set(full[SETTINGS[0]:SETTINGS[1]]) != {0xFF}:
        raise ValueError("the settings area of the full image is not blank")
    if full[0x8000:0x8002] != b"\xaa\x50":
        raise ValueError("no partition table at 0x8000")
    out = [(n, a or boot, full[a or boot:b]) for n, a, b in PARTS] + [("application.bin", 0x10000, app)]        # (the bootloader is the part listed at 0)
    for _, at, data in out:
        if at < SETTINGS[1] and at + len(data) > SETTINGS[0]:
            raise ValueError("a part would write over the saved settings")
    return out


# Each device: its manifest's file name, firmware folder, the name the browser shows, the chip and where its bootloader goes. The browser
# cannot tell boards with the same chip apart, so each has its own button on the page.
DEVICES = {"pager": ("manifest.json", "firmware", "LoRa APRS Pager", "ESP32-S3", 0x0),
           "tdeck": ("manifest-tdeck.json", "firmware-tdeck", "LoRa APRS T-Deck Plus", "ESP32-S3", 0x0),
           "tbeam": ("manifest-tbeam.json", "firmware-tbeam", "LoRa APRS T-Beam 1W", "ESP32-S3", 0x0),
           "t3": ("manifest-t3.json", "firmware-t3", "LoRa APRS T3 v1.6.1", "ESP32", 0x1000)}


def add_device(inst, key, rel, folder, root):
    manifest_name, sub, shown, chip, boot = DEVICES[key]
    full = fetch(root, rel["tag"], rel["files"]["full"], folder)
    app = fetch(root, rel["tag"], rel["files"]["app"], folder)
    os.makedirs(os.path.join(inst, sub), exist_ok=True)
    listed = []
    for name, at, data in parts_of(full, app, boot):
        open(os.path.join(inst, sub, name), "wb").write(data)
        listed.append({"path": sub + "/" + name, "offset": at})
    manifest = {"name": shown, "version": rel["tag"], "new_install_prompt_erase": True, "new_install_improv_wait_time": 0,
                "builds": [{"chipFamily": chip, "parts": listed}]}
    json.dump(manifest, open(os.path.join(inst, manifest_name), "w"), indent=1)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("out")
    ap.add_argument("--files", help="take the release files from this folder instead of downloading them")
    ap.add_argument("--release", help="use this file in place of web/installer/release.json (for a preview)")
    a = ap.parse_args()
    root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    rel = json.load(open(a.release or os.path.join(root, "web/installer/release.json")))
    tdeck = rel.get("tdeck")
    shutil.copytree(os.path.join(root, "web/mapmaker"), a.out, dirs_exist_ok=True)
    os.makedirs(os.path.join(a.out, "video"), exist_ok=True)
    shutil.copy(os.path.join(root, "docs/video/heading-up-drive.mp4"), os.path.join(a.out, "video"))
    shutil.copytree(os.path.join(root, "docs/audio"), os.path.join(a.out, "audio"), dirs_exist_ok=True)
    inst = os.path.join(a.out, "install")
    shutil.copytree(os.path.join(root, "web/installer"), inst, dirs_exist_ok=True)
    os.remove(os.path.join(inst, "release.json"))
    os.makedirs(os.path.join(inst, "img"), exist_ok=True)
    for s in SHOTS:
        shutil.copy(os.path.join(root, "docs/screenshots", s), os.path.join(inst, "img"))
    add_device(inst, "pager", rel, a.files, root)
    for key in ("tdeck", "tbeam", "t3"):
        if rel.get(key):
            add_device(inst, key, rel[key], a.files, root)
    page = os.path.join(inst, "index.html")
    text = fill(open(page).read(), rel)
    open(page, "w").write(text)
    print(f"site in {a.out}: installer for the pager {rel['tag']}" + (f" and the T-Deck Plus {tdeck['tag']}" if tdeck else "; the T-Deck Plus is not released"))


def fill(text, rel):
    t = rel.get("tdeck")
    for k, v in (("VERSION", rel["tag"]), ("DATE", rel["date"]), ("TDECK_VERSION", t["tag"] if t else ""), ("TDECK_DATE", t["date"] if t else ""),
                 ("TDECK_STATE", "released" if t else "unreleased"),
                 *((f"{d.upper()}_{n}", rel.get(d, {}).get(f, "")) for d in ("tbeam", "t3") for n, f in (("VERSION", "tag"), ("DATE", "date")))):
        text = text.replace("{{" + k + "}}", v)
    return text


if __name__ == "__main__":
    main()
