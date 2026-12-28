# python3 test/web/test_site.py : how the installer's firmware parts are cut (tools/make_site.py), on made-up images.
import importlib.util, os, sys
root = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
spec = importlib.util.spec_from_file_location("make_site", os.path.join(root, "tools/make_site.py")); m = importlib.util.module_from_spec(spec); spec.loader.exec_module(m)
n = 0
def expect(ok, what):
    global n; n += 1
    if not ok: sys.exit("FAIL: " + what)
app = b"\xe9" + bytes(range(256)) * 40
def image(app, settings=b"\xff", table=b"\xaa\x50"):
    f = bytearray(b"\xff" * 0x10000); f[0] = 0xE9; f[0x8000:0x8002] = table; f[0xE000] = 1; f[0x9000:0xE000] = settings * 0x5000; return bytes(f) + app
p = m.parts_of(image(app), app)
expect([a for _, a, _ in p] == [0, 0x8000, 0xE000, 0x10000], "four parts at their addresses")
expect(p[3][2] == app and p[0][2][0] == 0xE9 and p[2][2][0] == 1, "their contents")
expect(all(not (a < 0xE000 and a + len(d) > 0x9000) for _, a, d in p), "nothing writes over the saved settings")
for bad, why in ((image(app, settings=b"\x00"), "settings area not blank"), (image(app, table=b"\x00\x00"), "no partition table"), (image(app + b"x"), "application differs"), (b"\x00" + image(app)[1:], "not an image")):
    try: m.parts_of(bad, app); expect(False, why + " refused")
    except ValueError: expect(True, why)
# the T3's ESP32 wants its bootloader at 0x1000
def image32(app): f = bytearray(image(app)); f[0] = 0xFF; f[0x1000] = 0xE9; return bytes(f)
q = m.parts_of(image32(app), app, 0x1000)
expect([a for _, a, _ in q] == [0x1000, 0x8000, 0xE000, 0x10000] and q[0][2][0] == 0xE9, "the T3's parts at their addresses")
try: m.parts_of(image(app), app, 0x1000); expect(False, "an S3 image offered as a T3 one refused")
except ValueError: expect(True, "refused")
import json, tempfile
expect(m.DEVICES["pager"][0] == "manifest.json" and len({d[0] for d in m.DEVICES.values()}) == 4 and len({d[1] for d in m.DEVICES.values()}) == 4, "each device has its own manifest and folder; the pager keeps its old one")
rel = json.load(open(os.path.join(root, "web/installer/release.json")))
page = open(os.path.join(root, "web/installer/index.html")).read()
done = m.fill(page, rel)
expect("{{" not in done, "every placeholder is filled")
expect(('<body data-tdeck="released">' in done) == ("tdeck" in rel), "the T-Deck is offered only when release.json has it")
expect('manifest="manifest.json"' in done and 'manifest="manifest-tdeck.json"' in done and 'name="device" value="pager"' in done and 'value="tdeck"' in done, "both devices can be chosen, each with its own button")
for dev in ("tbeam", "t3"):
    expect(f'manifest="manifest-{dev}.json"' in done and f'name="device" value="{dev}"' in done and dev in rel, f"the {dev} can be chosen, with its own button and firmware")
expect("<body data-device" not in done and " checked" not in done.split("<script>")[0], "nothing is chosen beforehand")
with tempfile.TemporaryDirectory() as d:
    import hashlib
    full = image(app); open(os.path.join(d, "f.bin"), "wb").write(full); open(os.path.join(d, "a.bin"), "wb").write(app)
    r = {"tag": "v0", "files": {"full": {"name": "f.bin", "sha256": hashlib.sha256(full).hexdigest()}, "app": {"name": "a.bin", "sha256": hashlib.sha256(app).hexdigest()}}}
    for key in ("pager", "tdeck"): m.add_device(d, key, r, d, root)
    a, b = (json.load(open(os.path.join(d, m.DEVICES[k][0]))) for k in ("pager", "tdeck"))
    expect(a["name"] != b["name"] and all(p["path"].startswith("firmware/") for p in a["builds"][0]["parts"]) and all(p["path"].startswith("firmware-tdeck/") for p in b["builds"][0]["parts"]), "neither manifest points at the other's firmware")
print(f"all {n} site tests passed")
