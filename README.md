# MinionCLI

Native command-line front-end for the Minion client, by Detroit
Automation Academy. One C11 file, no dependencies, x86_64 macOS
10.13 or later. No Java or other runtime required.

Version 0.1.0, status testing.

## Use

Launching `MinionCLI.app` from Finder or JavaDistro opens Terminal
running the read-only `doctor` report. From a shell:

```
MinionCLI.app/Contents/MacOS/MinionCLI --help
MinionCLI.app/Contents/MacOS/MinionCLI doctor
MinionCLI.app/Contents/MacOS/MinionCLI catalogue list --file catalog.json
MinionCLI.app/Contents/MacOS/MinionCLI session status
```

Commands: `--help`, `--version [--json]`, `doctor [--json]`,
`catalogue list/show --file <catalog.json> [--json]`,
`session status [--json]`. Exit codes: 0 ok, 2 usage,
3 input/check failure, 4 dependency unavailable, 5 internal.
JSON output carries `"schema":"minioncli/1"`.

MinionCLI handles no credentials. Sign-in belongs to the Minion
client and the shared session core; v1 stops at that auth boundary
(`session status` exits 4). No network, no mutation: it reports,
it does not fix.

## Build

Estate CI (`.github/workflows/build.yml`, macos-15-intel) builds the
x86_64 Mach-O with `-mmacosx-version-min=10.13`, runs the harness,
assembles `MinionCLI.app`, asserts the identity gate against the
assembled bundle, and produces the deterministic
`MinionCLI-0.1.0.zip` (app plus source). Locally: `sh build.sh`
then `sh tests/run-tests.sh`; `python3 tools/package.py` packages
on macOS.

Design of record: `DESIGN.md`. License: Academy License
(revocable), see `LICENSE-ACADEMY.txt`. Source is included in the
download zip.

Justin Smith | Detroit Automation Academy | Detroit, Michigan
