# auto_verify.py — one-shot live verification of a version

`tools/auto_verify.py` runs the whole 1-version verification loop on the local
BedrockOnLinux (BOL) harness and writes one integrated report. It is the
repeatable form of the manual procedure in `docs/version-update.md` /
`docs/checksig-jobs.md`: it does not reimplement game launch or injection — the
`BedrockAutoTest` harness scripts stay the single implementation of that — it
orchestrates them and judges the evidence.

## Pipeline

| stage | what happens | evidence |
|---|---|---|
| 1. dist | use `dist/<version>` as-is, or `--build` to run `./build-linux.sh` first | `build.log` |
| 2. identity | assemble the profile from `data/<version>/windows-x64/manifest.json`, point BOL `last_played_builds.release` at `<version>`, hash the staged `Minecraft.Windows.exe` | `profile.json` |
| 3. profile stage | copy the assembled profile + a `full-audit` job into every BOL user's `Documents/PEXData/CheckSig/commands` | — |
| 4. CheckSig | inject `CheckSig.dll` alone and judge every profile symbol against the loaded EXE | `runs/CheckSig.log`, CheckSig `detect/result.json` |
| 5. per-DLL | for each DLL in the dist set, inject `CheckSig.dll` **first** and then that DLL, judge its own log | `runs/<Mod>.log` + run-dir symlinks |
| 6. API coverage | `tools/api_inventory.py` scans the public C++/TS surface, maps each item onto the per-Mod verdicts | `api-inventory.{json,md}` |
| 7. report | `REPORT.md` (human) + `results.json` (machine) | `out dir` |

## Usage

```sh
python3 tools/auto_verify.py --version 1.26.70.3                  # use dist/<version>
python3 tools/auto_verify.py --version 1.26.70.3 --build          # rebuild dist first
python3 tools/auto_verify.py --version 1.26.70.3 --mods CheckSig,Diet
python3 tools/auto_verify.py --version 1.26.70.3 --dry-run --out /tmp/av
```

Defaults: `--version` from `LATEST=` in `build-linux.sh`, `--harness
~/WorkSpace/BedrockAutoTest`, `--dll-dir dist/<version>`, `--out
auto-verify-out/<version>-<timestamp>`, `--settle 30`, `--menu-timeout 180`.

Each live run costs ~60–90 s (game boot + main menu + inject + settle), so a
full 15-DLL set takes roughly 20–25 minutes.

## Judging

Exit code is `0` only when the signature stage passes and no Mod is `FAIL` or
`PARTIAL`.

* **signatures** — PASS when CheckSig reports `state=ready`, every symbol of the
  assembled profile is present and `entry-match`, and the profile `.text` hash
  matches the loaded EXE. `results.json` keeps the per-symbol rows, plus
  `missing` / `mismatched` lists.
* **per-Mod** — `PASS` (positive ready marker), `PARTIAL` (started, one
  subsystem reported unavailable), `FAIL` (the Mod reports it could not start or
  enable), `LOADED` (injected, ran, but no ready/failure marker — e.g. probes
  that only speak while a world is loaded).
* The per-Mod marker rules live in `MOD_RULES` in `tools/auto_verify.py`. New
  Mods default to `startup failed` / `ready` and should get an explicit entry.
* For `ModSettingsDemo` registration counts as `LOADED`, never `PASS`: a
  menu-only run does not exercise the OreUI page.

## Safety

* The staged EXE is hashed before anything runs. If neither the file SHA-256 nor
  the `.text` SHA-256 matches the profile target, the tool refuses to run. This
  is what stops a run from silently verifying a different build (BOL `play`
  always starts the last-staged build, so the tool pins that build first).
* Only the disposable local client is driven. No server entry is used; do not
  point the harness at a public server.
* `CheckSig.dll` is injected before any other DLL in every run, so each Mod run
  also proves the signature set for that session.

## Outputs

```
<out>/
  REPORT.md            summary + per-Mod table + API coverage + blocked/unexercised lists
  results.json         machine-readable: identity, per-symbol rows, per-Mod entries, API states
  profile.json         the assembled profile that was staged
  api-inventory.json   public surface + consumer mapping
  api-inventory.md     same, readable
  runs/<Mod>.log       stdout of the harness for that Mod
  runs/<timestamp>     symlinks to the harness run dirs (PEXData evidence, screenshots, BOL logs)
```

## Known limitations

* Runs stop at the main menu: Mods that only behave in a world report `LOADED`
  or `PARTIAL`. In-world exercise is still a manual step
  (`docs/checksig-jobs.md`, `run-test.sh --attach`) and is called out in the
  report rather than silently claimed.
* `ScriptClient` is a stage-B artifact (`./build-linux.sh --stage-b`) and is not
  part of the default dist set; it is therefore not covered unless built and
  passed explicitly via `--dll-dir`.
* `CheckSig audit` still reports `not-applicable` for versions whose
  requirements catalog is not bundled (the catalog version is pinned in
  `exsample/DevClient/CheckSig/CMakeLists.txt`); the entry-guard `detect` stage
  is what this tool judges.
