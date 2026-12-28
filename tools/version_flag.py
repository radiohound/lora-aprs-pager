# PlatformIO pre-build script: FW_VERSION for the start-up screen, from git. At a release tag it is the tag ("v0.1.0-alpha.7"); after one,
# the tag, the number of commits since and the commit ("v0.1.0-alpha.7+12 (abc1234)"), with "*" when there are uncommitted changes.
import re, subprocess
Import("env")
try:
    text = subprocess.check_output(["git", "describe", "--tags", "--match", "v*", "--long", "--dirty=*", "--always"], cwd=env["PROJECT_DIR"], text=True).strip()
    m = re.match(r"(v.*)-(\d+)-g([0-9a-f]+)(\*?)$", text)
    if m:
        tag, since, commit, dirty = m.groups()
        text = tag + dirty if since == "0" else "%s+%s (%s)%s" % (tag, since, commit, dirty)
except Exception:
    text = "version not known"
text += " LACF3"   # this branch: the LACF 3.0.0-dev.2 test firmware
env.Append(CPPDEFINES=[("FW_VERSION", env.StringifyMacro(text))])
print("FW_VERSION:", text)
