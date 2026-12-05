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
print(f"all {n} site tests passed")
