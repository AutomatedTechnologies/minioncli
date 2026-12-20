# MinionCLI — Tool Design

**2026-12-20 · Directive: Justin, 2026-12-20 16:41 EST — "Begin MinionCLI tool design and add to JavaDistro when complete"**
**Ruling: Justin, 2026-12-20 16:47 EST — "MinionCLI: native 10.13 instead." The macOS 10.15 / Java 17 floor recommended in the first design is rejected. MinionCLI is a native macOS 10.13 tool. This revision records that ruling and redesigns around it; the Java options are retained in §6 as rejected, with reasons.**
**Status: working — native design and prototype complete locally; adding to JavaDistro is gated on the §9 acceptance tests and Justin's per-act publish yes (§10). Nothing is published.**

## 1. Which Minion this serves

Two different things carry the name Minion, and this design serves exactly one of them:

- **Minion, the client app** — the Academy desktop client in the JavaDistro catalogue: version 0.4.4, status testing, `minMacOS 10.13`, bundleId `com.detroitautomationacademy.minion`, Electron 22.3.27 (the last Electron that runs on macOS 10.13), Intel x64, 92,273,189 B (live catalogues read 2026-12-20). **MinionCLI serves this Minion.** It is the client's terminal front-end, and under the 16:47 ruling it runs everywhere the client runs: High Sierra included.
- **Minion, the operator agent** — revived 2026-12-19 as a distinct operator under Muse, remit residual machinery (`~/workspace/operator/minion/minion-first-delivery-2026-12-19.md`). MinionCLI does not serve, command, or authenticate as that operator. An operator agent is directed through Muse under AGENTS.md gates; a shipped CLI that could drive it would be a credential and authority surface with no ruling behind it. Excluded by design, not by omission.

Why a CLI at all: the pattern already exists in the estate. Snowfell (catalogue: snowfell-test-10, `minMacOS 10.13`) bundles a `minion` CLI binary at `Contents/MacOS/minion` as the second front-end over one shared session core, vendored as MinionCore, dissected against the merge architecture of record (`minion-cli-high-sierra/files/MERGE-ARCHITECTURE-2026-11-14.md` plus the 2026-11-15 Piles addendum — cited as record; that file is not local and its contents are not reconstructed here). MinionCLI is that same second-front-end idea as a standalone JavaDistro product, native like Snowfell's core, for machines and workflows where a terminal is the working surface: scripting, status checks, catalogue inspection, and later — only on a separate ruling — session interaction through the shared core. Its command name is `minioncli`, never `minion`, so it never shadows Snowfell's bundled binary on a PATH.

## 2. Purpose and non-goals

Purpose (v1): a read-only terminal front-end that tells the truth about the local Minion/JavaDistro installation — version, environment, catalogue contents, session-core boundary — in human and machine-readable form, with exit codes a script can rely on, on every Intel Mac from macOS 10.13 up.

Non-goals (v1, each needs its own ruling to enter scope):

- **No credential handling.** No sign-in, no tokens, no cookies, no keychain access. See §5.
- **No sending.** No message send, no queue drain, no write-back of any kind.
- **No network.** v1 reads local files only. Fetching the live catalogue is a later, separately gated step.
- **No mutation.** No install, update, repair, or config write. `doctor` reports; it does not fix.
- **No operator control.** Nothing here directs the Minion operator agent or Muse.
- **No runtime dependency.** No Java, no interpreter, no bundled runtime. One native binary against libSystem only — that is what the 10.13 ruling buys.

## 3. Command surface

Unchanged by the ruling; the Java prototype proved this surface and the native prototype carries it over exactly. Global contract: data on stdout, diagnostics on stderr; `--json` on every data command emits one JSON object carrying `"schema":"minioncli/1"`; no color or paging in v1 (plain text is the contract, safe in pipes and Terminal alike); list output sorted by id, deterministic. Exit codes are part of the contract and never change meaning within schema `minioncli/1`:

| Exit | Meaning |
|---|---|
| 0 | Success; the report is complete |
| 2 | Usage error (unknown command, missing argument) |
| 3 | Input or check failure (unreadable/invalid file, id not found, required check failed) |
| 4 | Dependency unavailable (session core in v1) |
| 5 | Internal error |

Commands (all implemented in the native prototype unless marked designed):

### `minioncli --help` / `help`
Syntax: `minioncli --help` · Exit 0. Output: usage, command list, exit-code table, on stdout. No arguments at all prints the same text to stderr and exits 2.

### `minioncli --version` / `version [--json]`
Exit 0. Human: `MinionCLI 0.1.0`. JSON: `{"schema":"minioncli/1","name":"MinionCLI","version":"0.1.0"}`. The version is the product version only — never a runtime's or toolchain's (identity gate, §7).

### `minioncli doctor [--json]`
Read-only environment report: native runtime statement and the 10.13 floor, OS name/version/architecture (on macOS, product version via `kern.osproductversion` with the Darwin release as fallback), presence of `Minion.app` and `JavaDistro.app` in `/Applications` or `~/Applications`, session-core state. Exit 0: with no runtime dependency there is no required check left to fail, and absent optional apps are reported as facts, not failures. (The rejected Java design exited 3 when Java 17+ was absent; that failure mode no longer exists.) Doctor never installs, downloads, or repairs.

### `minioncli catalogue list --file <catalog.json> [--json]`
Reads a local JavaDistro catalogue file (either live schema: the slim software catalogue or the full store catalogue — both carry an `apps` array) and lists count plus one line per app: id, name, version, minMacOS, status, sorted by id. JSON form carries the same fields per app. Exit 0 on success; 2 without `--file`; 3 on unreadable file, invalid JSON, or a file with no `apps` array. The `--file` requirement is deliberate in v1: no network, no implied freshness. A future `--url` form must state the fetch time in its output so a stale read is never dressed as current.

### `minioncli catalogue show <id> --file <catalog.json> [--json]`
One app's fields (id, name, version, category, license, minMacOS, status, bundleId, tagline where present). Exit 0 found; 3 id not found, naming the id and file; 2 on usage error.

### `minioncli session status [--json]`
Reports the session-core boundary: in v1, `unavailable-v1`, exit 4, with the plain statement that MinionCLI handles no credentials and sign-in belongs to the Minion client and the shared session core. This command exists from day one so scripts learn the boundary from the tool, not from a failure later. When a core connection is ruled in, this command is where its state (reachable, authenticated as whom, queue depth — the fields Snowfell's status strip already shows) is reported; the exit-code meaning (4 = unavailable) does not change.

### Designed, not in v1 (named so scope creep has to argue with this page)
`session login/logout`, `send`, `queue` — all blocked on the §5 auth ruling and a confirmed wire seam. `catalogue list --url` — blocked on a network ruling. `config show` — only if a config file ever exists; v1 has none, and inventing one for symmetry is refused.

## 4. Architecture and language

**Language: C11, single file (`src/minioncli.c`), no dependencies beyond the C standard library and POSIX.1-2008** (`stat`, `access`-class filesystem checks, `uname`, `getenv`; `sysctlbyname` on Apple platforms only, guarded). Justification against estate precedent:

- Snowfell's core — the closest relative, same session-core family, same 10.13 floor — is clang x86_64 with `LSMinimumSystemVersion 10.13`, built by estate CI. MinionCLI follows that line exactly: clang, `-arch x86_64 -mmacosx-version-min=10.13`, libSystem only.
- Objective-C was considered and refused for v1: nothing in the command surface needs Foundation (file reading, a small JSON reader, environment facts), and Foundation would add a framework dependency and SDK-header requirement for zero capability. If a future session-core connection needs Foundation or AppKit, that is a new design decision against a named need, not a default.
- Minion the client is Electron 22.3.27 because a GUI client on 10.13 had no other route; a CLI has the native route, and 92 MB of Electron for a status report is refused.
- C11 also keeps the portable-core property the harness needs: the identical source builds and tests on this Linux VM and in estate CI on macOS. No API newer than macOS 10.13 is used; `kern.osproductversion` (10.13.4+) is read opportunistically with a Darwin-release fallback, so 10.13.0–10.13.3 still report truthfully.

Three layers, dependencies pointing inward (unchanged from the first design):

1. **CLI layer** — argument parsing, output formatting (human/JSON), exit codes. The only layer that touches stdout/stderr.
2. **Command layer** — one handler per command, pure over its inputs: environment facts, catalogue data, session state.
3. **Ports** — the boundaries to the outside world: environment facts (read-only filesystem checks), catalogue parsing (local file only; no network implementation in v1), and the session-core boundary, whose v1 implementation reports unavailable and exits 4. A real implementation connects to the same core the Minion client and Snowfell's bundled `minion` binary front, per the merge architecture of record — it does not reimplement session logic inside MinionCLI. One core, multiple front-ends is the estate pattern; a second session implementation inside this tool would be the defect, not a feature.

Prototype state (this directory): the single C file implements all three layers with the ports as functions, including a minimal JSON reader (nested-object skipping, string escapes, `\uXXXX` with surrogate pairs) sized for the real catalogues. Splitting into separate translation units is a packaging-time refactor, gated by the harness staying green.

**What is proven where — stated exactly.** On this Linux VM: the portable core compiles warning-free (`-Wall -Wextra -Werror`), the harness passes (§11), and the catalogue reader parses both real catalogue schemas at full size. Mach-O production is **not** proven here and is not claimed: measured 2026-12-20, clang on this VM emits a Mach-O x86_64 object for a header-free test file, but the real source cannot cross-compile — there are no Darwin SDK headers (`bits/wordsize.h` failure through the glibc headers) and no libSystem to link against (`ld64.lld: library not found for -lSystem`). The Mach-O executable, its `LC_BUILD_VERSION`/`LC_VERSION_MIN_MACOSX` minos 10.13 read-back (`otool -l` / `vtool -show-build`), code signing, and the assembled `.app` identity assertions are estate CI and rig work, in §9. `build.sh` encodes both paths honestly: on Darwin it builds the shipping artifact; on Linux it builds the harness binary and says so; `build.sh macho-object` is a compile-only Darwin-target check for machines with the SDK.

## 5. Auth boundary

**v1 handles no credentials. This is the design, not a gap.** Unchanged by the ruling.

Evidence: Snowfell's bundled `minion` CLI already stops at this exact boundary — the live store catalogue records the wire seam as unconfirmed (`MINION_WIRE_CONFIRMED 0`) with "the auth-boundary stop present in both front-ends", so "a send with no session cookie stops at the auth boundary and nothing is sent", pending the owner's T4 capture. Minion's own history says the same thing from the other side: renaming the internal identity plumbing is what broke sign-in in 0.4.1, and 0.4.4 deliberately leaves it untouched so existing sign-ins carry over. Session identity is fragile, owned by the client/core, and not MinionCLI's to improvise around.

Rules that hold in every version until Justin rules otherwise:

- Credentials never appear in arguments, environment variables, config files, or logs produced by MinionCLI.
- MinionCLI never prompts for a password or code. If authentication is needed, the Minion client performs it; MinionCLI consumes the core's already-authenticated state or reports exit 4.
- Any future session command requires, in order: the wire seam confirmed (T4 capture or its successor), a written auth design naming where the session lives and who owns it, and Justin's ruling. Until then `session status` exit 4 is the correct, complete behavior.

## 6. OS floor — ruled native 10.13

**Ruling (Justin, 2026-12-20 16:47 EST): native macOS 10.13.** MinionCLI runs beside Minion on every machine Minion serves, High Sierra included. Floor: `minMacOS 10.13`, `LSMinimumSystemVersion 10.13`, x86_64, libSystem only, no runtime to install, check, or error about.

Options as considered in the first design, retained for the record:

| Option | Floor | Disposition |
|---|---|---|
| A. Java 17 external | 10.15 | **Rejected by ruling.** Matched Fleet Audit CLI exactly, but excluded 10.13-only machines — the machines Minion exists for — and made every launch depend on a Java the user may not have. The Java prototype that proved the command surface is retained at `rejected/java-prototype/` as evidence, not as a build path. |
| B. Bundle trimmed Temurin 17.0.8.1+1 runtime | 10.15 | **Rejected by ruling.** Same floor as A (the runtime's own minimum) at ~30 MB class download growth; buys nothing the native binary does not. |
| **C. Native, Snowfell style** | **10.13** | **Ruled in.** One clang-built x86_64 binary, estate CI pipeline of record (Snowfell precedent), catalogue truthfulness at the same floor as Minion itself. Cost accepted: Mach-O build/sign/verify happens in estate CI and on the rig, not on this VM (§4), and the Java portfolio line does not gain this tool. |

Consequences carried through the design: `doctor` has no dependency check to fail (§3); packaging needs no launcher Java check and no Temurin pin guidance (§7); the catalogue entry states `minMacOS 10.13` and no runtime requirement (§8); acceptance includes a High Sierra-class read-back, not only Catalina (§9). JavaDistro itself is `minMacOS 10.14`, so a pure 10.13 machine still reaches MinionCLI through the store catalogue / direct download rather than the JavaDistro client — stated plainly, same as Minion's own position.

## 7. Packaging and identity gate checklist

Packaging adapts the Fleet Audit CLI 0.2.0 precedent (real `.app`, Terminal launch) with the native binary as the app's executable — no jar, no launcher script, no runtime check:

- Real `.app` bundle: `MinionCLI.app`, `Contents/MacOS/MinionCLI` is the native x86_64 Mach-O itself (`-mmacosx-version-min=10.13`, ad-hoc signed at minimum; Academy self-signed identity if the estate CI signing line is applied, as with Spectacle). GUI launch opens Terminal running `doctor`; shell invocation passes exact arguments. (Terminal-launch mechanics follow the Fleet Audit CLI native-launcher pattern; the exact `open`/AppleScript route is a packaging-time detail asserted by the §9 rig read-back, not assumed here.)
- Source included in the download (Fleet precedent: source included, Academy License — license ruled 2026-12-20, §10).
- The `minioncli` command name inside the bundle never shadows Snowfell's `minion`.

Identity gate (AGENTS.md §13, app-publishing identity gate, 2026-12-20) — every item asserted in the gate suite against the assembled bundle bytes before publish, and read back on the rig after. Unchanged in force by the ruling; the floor value updates:

- [ ] Bundle name, `CFBundleName`, and `CFBundleDisplayName` are all `MinionCLI` — the product's name, never a runtime's, launcher's, or interpreter's.
- [ ] `CFBundleShortVersionString` and `CFBundleVersion` both equal the release version (0.1.0 for the first release) — no toolchain or runtime version in any identity key.
- [ ] `CFBundleIdentifier` is `com.detroitautomationacademy.minioncli` (proposed; §10 ruling) and the catalogue `bundleId` matches it exactly.
- [ ] `LSMinimumSystemVersion` is 10.13 and equals the catalogue `minMacOS`; the Mach-O minos read back from the binary (`otool -l` / `vtool -show-build`) is 10.13.
- [ ] Icon is MinionCLI's own mark (Academy monochrome construction), never Duke/Java/runtime art.
- [ ] About panel, Dock, menu bar, and Finder Get Info read back on the rig as MinionCLI plus the release version.
- [ ] JavaDistro launch-state truthful: Launch only when the installed version is evidenced equal to the catalogue version; catalogue newer presents Update primary; absent presents Install; installed version unknown is stated as unknown.
- [ ] Mapping: the catalogue entry's launch target and Open Installed Location resolve to `MinionCLI.app` itself, revealed selected in Finder — never a neighbouring app or a bare parent folder.
- [ ] Catalogue `sizeBytes` and `sha256` measured from the assembled zip; download read back fresh and hash-verified before the census change closes.

## 8. JavaDistro catalogue entry draft

Draft at `catalogue-entry-draft.json` in this directory, explicitly not published. Field set mirrors the live store catalogue; the slim software catalogue carries the subset. Values decided now: id `minioncli`, name `MinionCLI`, category Utilities, license Academy License (revocable) — both ruled 2026-12-20 (§10), **`minMacOS 10.13`**, status testing, version 0.1.0, bundleId as §7, tagline and description stating native / no runtime required. Values filled only from the assembled artifact at publish time, never invented in advance: `sizeBytes`, `sha256`, `downloadURL`, `iconURL`, `sourceURL`, `datePublished`, `buildNotes`. Audit flags start all-false, as Fleet Audit CLI's entry does.

## 9. Acceptance tests — what "complete" means before adding to JavaDistro

"Add to JavaDistro when complete" closes only when every item below is measured, not asserted:

1. Harness green at the release commit (prototype harness in `tests/run-tests.sh`; packaging adds identity/mapping assertions per §7, in the MontereyMigration gate-suite style).
2. Estate CI builds the x86_64 Mach-O with `-mmacosx-version-min=10.13`; minos 10.13 read back from the binary bytes (`otool -l` / `vtool -show-build`); assembled `MinionCLI.app` zip built deterministically; identity assertions pass on the zip bytes (§7 checklist, off-machine).
3. Rig read-back: install to `/Applications/MinionCLI.app`; Get Info, About, Dock, and menu read MinionCLI 0.1.0; GUI Launch opens Terminal with the doctor report; shell invocation passes exact arguments; Open Installed Location reveals MinionCLI.app selected. Floor proof on the oldest available system: High Sierra 10.13 if a rig volume exists, else the oldest bootable volume named plainly in the report with the minos byte read-back as the 10.13 evidence — never dressed as a 10.13 run that did not happen.
4. Catalogue entry completed from the artifact (size, sha256, URLs, build notes), added to both catalogues under a numbered census change; derived artifacts regenerated and the served catalogues read back with counts from the served files.
5. Fresh-download verification: the published zip downloads, hash matches the catalogue, and the bundle inside passes the identity assertions again.
6. Verification by a different hand than the builder (AGENTS.md §11).

Until all six hold, status is **working** and the entry stays a draft.

## 10. Rulings

Ruled:

1. **OS floor — native macOS 10.13.** Justin, 2026-12-20 16:47 EST. Closed; §6 is the design.

2. **Bundle identity — ruled as recommended.** Justin, 2026-12-20 17:03 EST ("Accept remaining MinionCLI recommendations"): `com.detroitautomationacademy.minioncli`, name `MinionCLI`, command name `minioncli` (distinct from Snowfell's bundled `minion`, so the two never shadow each other on a PATH).
3. **Category and license — ruled as recommended.** Justin, 2026-12-20 17:03 EST: Utilities + Academy License (revocable) per Fleet Audit CLI; Academy-original tool, not a maintained upstream.
4. **Session scope — ruled as recommended.** Justin, 2026-12-20 17:03 EST: v1 ships with the auth boundary closed (`session status` exit 4, no send); any session command awaits wire-seam confirmation and a separate auth ruling.
5. **Price/distribution — ruled as recommended.** Justin, 2026-12-20 17:03 EST: catalogue status testing, no-price presentation per existing catalogue schema.

No design rulings remain open. Publish remains gated on §9 acceptance evidence and Justin's per-act publish yes.

**Exact publish act, prepared and not executed:** on Justin's per-act yes — "Publish MinionCLI 0.1.0 to JavaDistro: add the completed catalogue entry (minMacOS 10.13, status testing) to both catalogues under the next numbered census change, with the §9 acceptance evidence attached, then read back both served catalogues with counts."

## 11. Prototype in this directory

- `src/minioncli.c` — the whole native prototype, C11, no dependencies.
- `build.sh` — Darwin: shipping Mach-O (`-arch x86_64 -mmacosx-version-min=10.13`); Linux: harness binary from the identical source; `macho-object`: compile-only Darwin-target check where SDK headers exist. No network.
- `tests/run-tests.sh` — builds, then asserts exit codes and output for every command including error paths; prints a measured pass/fail count.
- `tests/fixtures/catalog.json` — three-app fixture (Minion, Fleet Audit CLI, JavaDistro) carrying the live values read 2026-12-20.
- `catalogue-entry-draft.json` — §8 draft, not published.
- `rejected/java-prototype/` — the Java prototype and its build script, retained as the record of rejected Option A. Not a build path.

Measured 2026-12-20 on this machine (Linux x86_64, system cc, `-std=c11 -Wall -Wextra -Werror`): build exit 0; harness **20 passed, 0 failed, 20 total**. Beyond the fixture, the catalogue reader was run against both real staged catalogues (store and software schemas, 21 apps each, nested audit objects and escaped text): list and show correct, sorted by id. Mach-O cross-compile measured and **not** achieved here — no Darwin SDK headers, no libSystem to link (§4); that proof belongs to estate CI and the rig under §9. No rig claim is made for the prototype.
