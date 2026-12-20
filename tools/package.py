#!/usr/bin/env python3
"""Assemble MinionCLI.app + deterministic zip; assert identity gate.

macOS (estate CI): builds x86_64 Mach-O -mmacosx-version-min=10.13,
ad-hoc signs, gates on otool/vtool read-back. Linux: builds ELF and
runs the portable gates only, saying so (local verification path).
"""
import hashlib, os, plistlib, shutil, struct, subprocess, sys, zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
VERSION = "0.1.0"
BUNDLE_ID = "com.detroitautomationacademy.minioncli"
DIST = ROOT / "dist"
APP = DIST / "MinionCLI.app"
ZIP = DIST / f"MinionCLI-{VERSION}.zip"
PASS = FAIL = 0

def gate(name, ok, detail=""):
    global PASS, FAIL
    if ok: PASS += 1; print(f"PASS {name} {detail}")
    else: FAIL += 1; print(f"FAIL {name} {detail}")

def run(*args, **kw):
    return subprocess.run(args, capture_output=True, text=True, **kw)

def main():
    darwin = sys.platform == "darwin"
    if DIST.exists(): shutil.rmtree(DIST)
    (APP / "Contents/MacOS").mkdir(parents=True)
    (APP / "Contents/Resources").mkdir(parents=True)
    exe = APP / "Contents/MacOS/MinionCLI"
    cmd = ["cc", "-std=c11", "-Wall", "-Wextra", "-Werror", "-O2"]
    if darwin:
        cmd += ["-arch", "x86_64", "-mmacosx-version-min=10.13"]
    cmd += [str(ROOT / "src/minioncli.c"), "-o", str(exe)]
    r = run(*cmd)
    gate("build", r.returncode == 0, r.stderr.strip()[:200])
    if r.returncode: return 1
    shutil.copy(ROOT / "packaging/Info.plist", APP / "Contents/Info.plist")
    r = run(sys.executable, str(ROOT / "tools/make-icon.py"),
            str(APP / "Contents/Resources/MinionCLI.icns"))
    gate("icon-generated", r.returncode == 0, r.stdout.strip())
    if darwin:
        r = run("codesign", "--force", "--sign", "-", str(APP))
        gate("adhoc-sign", r.returncode == 0, r.stderr.strip()[:200])
        r = run("codesign", "--verify", "--strict", str(APP))
        gate("codesign-verify", r.returncode == 0, r.stderr.strip()[:200])

    plist = plistlib.loads((APP / "Contents/Info.plist").read_bytes())
    gate("plist-name", plist.get("CFBundleName") == "MinionCLI")
    gate("plist-display-name", plist.get("CFBundleDisplayName") == "MinionCLI")
    gate("plist-executable", plist.get("CFBundleExecutable") == "MinionCLI")
    gate("plist-identifier", plist.get("CFBundleIdentifier") == BUNDLE_ID)
    gate("plist-short-version", plist.get("CFBundleShortVersionString") == VERSION)
    gate("plist-version", plist.get("CFBundleVersion") == VERSION)
    gate("plist-min-system", plist.get("LSMinimumSystemVersion") == "10.13")
    gate("plist-icon-file", plist.get("CFBundleIconFile") == "MinionCLI")
    icon = (APP / "Contents/Resources/MinionCLI.icns").read_bytes()
    gate("icon-icns-magic", icon[:4] == b"icns" and
         struct.unpack(">I", icon[4:8])[0] == len(icon), f"{len(icon)} B")
    gate("executable-bit", os.access(exe, os.X_OK))

    r = run(str(exe), "--version")
    gate("version-output", r.returncode == 0 and
         r.stdout.strip() == f"MinionCLI {VERSION}", r.stdout.strip())
    r = run(str(exe), "doctor", "--json")
    gate("doctor-json", r.returncode == 0 and '"minMacOS":"10.13"' in r.stdout)
    r = run(str(exe), "session", "status")
    gate("session-auth-boundary", r.returncode == 4)

    if darwin:
        data = exe.read_bytes()
        gate("macho-magic", data[:4] == b"\xcf\xfa\xed\xfe", data[:4].hex())
        cputype = struct.unpack("<I", data[4:8])[0]
        gate("macho-arch-x86_64", cputype == 0x01000007, hex(cputype))
        r = run("otool", "-l", str(exe))
        gate("macho-minos-10.13", "version 10.13" in r.stdout or
             "minos 10.13" in r.stdout)
        r = run("vtool", "-show-build", str(exe))
        print("vtool:", r.stdout.strip().replace("\n", " | "))
        gate("vtool-minos-10.13", "minos 10.13" in r.stdout or "version 10.13" in r.stdout)
        r = run("file", str(exe))
        print("file:", r.stdout.strip())
        env = dict(os.environ, MINIONCLI_SIMULATE_GUI="1", MINIONCLI_DRYRUN="1")
        r = run(str(exe), env=env)
        gate("gui-launch-terminal-doctor", r.returncode == 0 and
             "Terminal" in r.stdout and "doctor" in r.stdout,
             r.stdout.strip()[:160])
        r = run("codesign", "-dv", str(APP))
        print("codesign:", (r.stdout + r.stderr).strip().replace("\n", " | "))

    def build_zip(path):
        entries = []
        for p in sorted(APP.rglob("*")):
            if p.is_file():
                entries.append((str(p.relative_to(DIST)), p))
        for rel in ["src/minioncli.c", "build.sh", "README.md", "DESIGN.md",
                    "LICENSE-ACADEMY.txt", "tests/run-tests.sh",
                    "tests/fixtures/catalog.json", "tools/make-icon.py",
                    "tools/package.py", "packaging/Info.plist"]:
            entries.append((f"source/{rel}", ROOT / rel))
        with zipfile.ZipFile(path, "w", zipfile.ZIP_DEFLATED, compresslevel=9) as z:
            for arc, p in sorted(entries):
                info = zipfile.ZipInfo(arc, date_time=(2026, 12, 20, 0, 0, 0))
                info.compress_type = zipfile.ZIP_DEFLATED
                mode = 0o755 if arc.endswith("Contents/MacOS/MinionCLI") else 0o644
                info.external_attr = mode << 16
                z.writestr(info, p.read_bytes())
    build_zip(ZIP)
    again = DIST / "rebuild-check.zip"
    build_zip(again)
    gate("zip-deterministic",
         hashlib.sha256(ZIP.read_bytes()).digest() ==
         hashlib.sha256(again.read_bytes()).digest())
    again.unlink()
    with zipfile.ZipFile(ZIP) as z:
        names = z.namelist()
    gate("zip-app-executable", "MinionCLI.app/Contents/MacOS/MinionCLI" in names)
    gate("zip-source-included", "source/src/minioncli.c" in names)
    blob = ZIP.read_bytes()
    print(f"artifact {ZIP.name} {len(blob)} B "
          f"sha256 {hashlib.sha256(blob).hexdigest()}")
    print(f"gate: {PASS} passed, {FAIL} failed, {PASS + FAIL} total")
    return 1 if FAIL else 0

if __name__ == "__main__":
    sys.exit(main())
