#!/usr/bin/env python3
"""auto_verify.py -- one-shot live verification of a BedrockDynamicSDK version.

Runs the full loop on the local BedrockOnLinux harness and writes an integrated
report (REPORT.md + results.json):

  1. dist harvest      -- use dist/<version> or build it (--build)
  2. BOL staging       -- pin the last-played build, verify the staged EXE
                          SHA-256 / .text SHA-256 against the profile target
  3. CheckSig profile  -- run the full probe entry-guard check (all symbols)
  4. per-Mod live run  -- every DLL in dist/, CheckSig injected first
  5. API coverage      -- run the probe Mods and map the public API surface
                          (tools/api_inventory.py) onto the live verdicts
  6. report            -- REPORT.md + results.json; exit code != 0 on failure

The harness scripts (run-test.sh / verify-mods.sh / session.sh) stay the single
implementation of game launch + injection; this tool orchestrates and judges.

Usage:
    python3 tools/auto_verify.py --version 1.26.70.3
    python3 tools/auto_verify.py --version 1.26.70.3 --build --out /tmp/av
    python3 tools/auto_verify.py --version 1.26.70.3 --mods CheckSig,Diet
"""
from __future__ import annotations

import argparse
import datetime as _dt
import glob
import hashlib
import json
import os
import re
import shutil
import struct
import subprocess
import sys
from pathlib import Path

REPO = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(REPO / "tools"))
from bedrock_symbols.profile_parts import load_profile  # noqa: E402

BOL_DATA = Path(os.path.expanduser("~/.local/share/bedrock-on-linux"))


# --------------------------------------------------------------------------
# Version / profile / EXE identity
# --------------------------------------------------------------------------
def default_version() -> str:
    m = re.search(r"^LATEST=([0-9][0-9.]*)$", (REPO / "build-linux.sh").read_text(), re.M)
    if not m:
        raise SystemExit("cannot determine latest version from build-linux.sh")
    return m.group(1)


def profile_manifest(version: str) -> Path:
    return REPO / "data" / version / "windows-x64" / "manifest.json"


def load_version_profile(version: str) -> dict:
    return load_profile(profile_manifest(version))


def pe_text_digest(path: Path) -> tuple[str, str]:
    """Return (file_sha256, .text_sha256) for a PE image."""
    data = path.read_bytes()
    file_sha = hashlib.sha256(data).hexdigest()
    if data[:2] != b"MZ":
        return file_sha, ""
    off = struct.unpack_from("<I", data, 0x3C)[0]
    if data[off : off + 4] != b"PE\0\0":
        return file_sha, ""
    coff = off + 4
    num_sections = struct.unpack_from("<H", data, coff + 2)[0]
    opt_size = struct.unpack_from("<H", data, coff + 16)[0]
    opt = coff + 20
    magic = struct.unpack_from("<H", data, opt)[0]
    dd_off = opt + (0x70 if magic == 0x20B else 0x60)
    sec_start = opt + opt_size
    text_sha = ""
    for i in range(num_sections):
        s = sec_start + i * 40
        name = data[s : s + 8].rstrip(b"\0")
        vsize, vaddr, rawsize, rawptr = struct.unpack_from("<IIII", data, s + 8)
        if name == b".text":
            text_sha = hashlib.sha256(data[rawptr : rawptr + rawsize]).hexdigest()
            break
    _ = dd_off
    return file_sha, text_sha


def bol_settings_path() -> Path:
    return BOL_DATA / "settings.json"


def set_bol_build(version: str) -> dict:
    path = bol_settings_path()
    settings = json.loads(path.read_text()) if path.exists() else {}
    settings.setdefault("last_played_builds", {})["release"] = version
    path.write_text(json.dumps(settings, indent=2) + "\n")
    return settings


def staged_exe(settings: dict, version: str) -> Path:
    game_dir = settings.get("game_dir") or str(BOL_DATA / "games/release" / version)
    if f"/release/{version}" not in game_dir.replace("\\", "/"):
        # The launcher keeps one directory per version; derive it rather than
        # trusting a stale game_dir that could silently start another build.
        game_dir = str(BOL_DATA / "games/release" / version)
    return Path(game_dir) / "Minecraft.Windows.exe"


# --------------------------------------------------------------------------
# Harness
# --------------------------------------------------------------------------
def run(cmd: list[str], log_path: Path | None = None, env: dict | None = None) -> int:
    if log_path:
        log_path.parent.mkdir(parents=True, exist_ok=True)
        with log_path.open("w") as fh:
            fh.write("$ " + " ".join(cmd) + "\n")
            fh.flush()
            rc = subprocess.call(cmd, stdout=fh, stderr=subprocess.STDOUT, env=env)
            fh.write(f"\n[exit {rc}]\n")
        return rc
    return subprocess.call(cmd, env=env)


def latest_run(harness: Path) -> str:
    runs = sorted(p.name for p in (harness / "runs").glob("*") if p.is_dir())
    return runs[-1] if runs else ""


def run_mod(harness: Path, dll_dir: Path, mod: str, settle: int, menu_timeout: int,
            log_path: Path) -> tuple[int, str]:
    before = latest_run(harness)
    mods_arg = "CheckSig" if mod == "CheckSig" else f"CheckSig {mod}"
    rc = run(
        ["bash", str(harness / "run-test.sh"), "--wayland", "--dll-dir", str(dll_dir),
         "--mods", mods_arg, "--settle", str(settle), "--menu-timeout", str(menu_timeout)],
        log_path,
    )
    after = latest_run(harness)
    return rc, after if after != before else ""


def stage_checksig(version_profile: dict, profile_src: Path, out_dir: Path) -> list[str]:
    staged = []
    users = glob.glob(str(BOL_DATA / "compatdata/pfx/drive_c/users/*/"))
    if not users:
        raise SystemExit("no BOL Wine users found; is BedrockOnLinux installed?")
    for user in users:
        cmd_dir = Path(user) / "Documents/PEXData/CheckSig/commands"
        cmd_dir.mkdir(parents=True, exist_ok=True)
        for old in cmd_dir.glob("*.json"):
            old.unlink()
        shutil.copy(profile_src, cmd_dir / "profile.json")
        job = {
            "schema": 1, "kind": "checksig-job", "arch": "x64", "profile": "profile.json",
            "actions": [{"op": "identity"}, {"op": "detect"}, {"op": "audit"}, {"op": "list"}],
        }
        (cmd_dir / "full-audit.json").write_text(json.dumps(job, indent=2) + "\n")
        staged.append(str(cmd_dir))
    return staged


# --------------------------------------------------------------------------
# Judging
# --------------------------------------------------------------------------
# Per-Mod live expectations. "fail" decides a hard failure, "partial" is a
# known subsystem-level failure inside a Mod that otherwise starts, and
# "ready" is positive evidence that initialisation completed.
MOD_RULES: dict[str, dict] = {
    # "fail"     -- the Mod reports it could not start or could not enable.
    # "partial"  -- the Mod started but one subsystem reported unavailable.
    # "ready"    -- positive evidence that initialisation completed.
    "AutoMine": {
        "fail": [r"startup failed"],
        "partial": [r"automation controls"],
        "ready": [r"\bready\b", r"initialized", r"hooks? active",
                  r"/mine .* registered in CommandRegistry"],
    },
    "BlockProbe": {
        "fail": [r"startup failed"],
        "ready": [r"bindings ready", r"hook subscribed", r"BlockProbe ready",
                  r"bindings: load\(\) ok", r"BlockProbe attached"],
    },
    "CraftProbe": {
        "fail": [r"startup failed"],
        "partial": [r"installSend failed", r"installReceive failed"],
        "ready": [r"hook subscribed", r"CraftProbe attached", r"\bready\b"],
    },
    "HitBox": {
        "fail": [r"startup failed"],
        "partial": [r"world renderer install failed", r"install failed"],
        "ready": [r"config ready", r"workers? .*ready", r"observation active"],
    },
    "InputProbe": {
        "fail": [r"startup failed"],
        "ready": [r"\bready\b", r"hook subscribed", r"input probe: subscribed"],
    },
    "SpeedBuilder": {
        "fail": [r"startup failed"],
        "ready": [r"capture ready", r"world identity ready", r"ready;"],
    },
    "StackProbe": {
        "fail": [r"startup failed"],
        "partial": [r"waiting for sender resolution"],
        "ready": [r"hook subscribed", r"\bready\b", r"StackProbe attached"],
    },
    "Top": {
        "fail": [r"startup failed"],
        "ready": [r"\bready\b", r"command registered"],
    },
    "ClientInfoProbe": {
        "fail": [r"start failed", r"startup failed"],
        "ready": [r"sampler installed", r"\bfps\b"],
    },
    "Diet": {
        "fail": [r"startup failed", r"WorldAccess unavailable", r"Mod enable failed"],
        "ready": [r"hooks active", r"ready;", r"facades ready"],
    },
    "DynamicClient": {
        "fail": [r"Cannot enable DynamicClient", r"Cannot start SDK client host",
                 r"hooks install failed", r"startup failed"],
        "partial": [r"TabList: ", r"Fullbright: ", r"Mod Settings runtime unavailable"],
        "ready": [r"SDK profile ready"],
    },
    "Fake": {
        "fail": [r"startup failed", r"registration failed"],
        "ready": [r"Fake ready"],
    },
    "GlobalResourcePack": {
        "fail": [r"Initialization failed", r"startup failed"],
        "ready": [r"Hooks installed", r"\bready\b"],
    },
    "ModSettingsDemo": {
        "fail": [r"startup failed"],
        "ready": [r"Register ->"],
    },
    "CheckSig": {
        "fail": [r"startup failed"],
        "ready": [r"ready"],
    },
}


def mod_key_from_dll(name: str) -> str:
    stem = Path(name).stem
    if stem.startswith("Bedrock"):
        stem = stem[len("Bedrock"):]
    return stem


def read_text(path: Path) -> str:
    try:
        return path.read_text(errors="replace")
    except OSError:
        return ""


def pexdata(run_dir: Path) -> Path | None:
    cand = run_dir / "evidence" / "PEXData"
    return cand if cand.is_dir() else None


def prune_checksig_evidence(run_dir: Path | None, keep_detect: bool) -> int:
    """Drop CheckSig's multi-gigabyte per-run evidence, return bytes reclaimed.

    CheckSig appends every runtime event to ``events.jsonl`` (several GB per
    boot), which is what fills the host disk during an all-Mod sweep. Judging
    never reads it: Mods are judged from ``<Mod>/<Mod>.log`` and the signature
    verdict comes from ``CheckSig/detect/result.json``. Keep that file for the
    CheckSig run (``rejudge`` reads it too); other runs only need their own log.
    """
    if not run_dir:
        return 0
    root = pexdata(run_dir)
    if not root:
        return 0
    check = root / "CheckSig"
    if not check.is_dir():
        return 0
    freed = 0
    if keep_detect:
        targets = [check / "events.jsonl"]
    else:
        targets = [check]
    for target in targets:
        if target.is_dir():
            freed += sum(p.stat().st_size for p in target.rglob("*") if p.is_file())
            shutil.rmtree(target, ignore_errors=True)
        elif target.exists():
            freed += target.stat().st_size
            target.unlink(missing_ok=True)
    return freed


LOG_PREFIX = re.compile(r"^\[\d\d:\d\d:\d\d\]\s*\[(?:INFO|WARN|ERROR|DEBUG)\]\s*\[[^\]]+\]\s*")


def clean_reason(line: str) -> str:
    return LOG_PREFIX.sub("", line).strip()


def first_match(lines: list[str], patterns: list[str]) -> str:
    for line in lines:
        if any(re.search(p, line, re.I) for p in patterns):
            return clean_reason(line)
    return ""


def evaluate_checksig(run_dir: Path | None, expected_names: list[str]) -> dict:
    expected_symbols = len(expected_names)
    res = {"verdict": "FAIL", "reason": "", "symbols": expected_symbols,
           "entry_match": 0, "active": 0, "hook_ready": 0, "verified": 0,
           "exe_sha256": "", "text_match": False, "state": "", "missing": [],
           "mismatched": [], "rows": []}
    if not run_dir or not pexdata(run_dir):
        res["reason"] = "no evidence directory"
        return res
    p = pexdata(run_dir) / "CheckSig/detect/result.json"
    if not p.exists():
        res["reason"] = "CheckSig detect/result.json missing"
        return res
    try:
        d = json.loads(p.read_text(errors="replace"))
    except json.JSONDecodeError as exc:
        res["reason"] = f"detect/result.json unreadable: {exc}"
        return res
    res["state"] = d.get("state", "")
    res["exe_sha256"] = d.get("loaded_exe_sha256", "")
    active = d.get("active_symbols") or []
    res["active"] = len(active)
    res["entry_match"] = sum(1 for s in active if s.get("state") == "entry-match")
    res["hook_ready"] = sum(1 for s in active if s.get("hook_ready_for_explicit_test"))
    res["verified"] = sum(1 for s in active if s.get("verification_status") == "complete")
    by_name = {s.get("symbol"): s for s in active}
    res["missing"] = sorted(n for n in expected_names if n not in by_name)
    res["mismatched"] = sorted(
        n for n in expected_names
        if n in by_name and by_name[n].get("state") != "entry-match")
    res["rows"] = [
        {"symbol": s.get("symbol"), "rva": s.get("rva"), "state": s.get("state"),
         "verification": s.get("verification_status"),
         "hook_ready": bool(s.get("hook_ready_for_explicit_test"))}
        for s in active if s.get("symbol") in set(expected_names)
    ]
    detection = next((p for p in d.get("profiles", []) if p.get("active_profile")), None)
    if detection:
        res["text_match"] = bool(detection.get("text_sha256_matches"))
        res["file_match"] = bool(detection.get("file_sha256_matches"))
        res["profile_symbols"] = len(detection.get("symbols", []))
        res["entry_guard_hit_count"] = detection.get("entry_guard_hit_count")
    if res["state"] != "ready":
        res["reason"] = f"CheckSig state={res['state']}"
    elif res["missing"]:
        res["reason"] = f"{len(res['missing'])} profile symbol(s) absent from CheckSig: {res['missing'][:3]}"
    elif res["mismatched"]:
        res["reason"] = f"{len(res['mismatched'])} entry-guard mismatch(es): {res['mismatched'][:3]}"
    elif res["entry_match"] < expected_symbols:
        res["reason"] = f"entry-match {res['entry_match']}/{expected_symbols}"
    elif not res["text_match"]:
        res["reason"] = "profile .text hash does not match the loaded EXE"
    else:
        matched = expected_symbols - len(res["missing"]) - len(res["mismatched"])
        res["verdict"] = "PASS"
        res["reason"] = (f"entry-match {matched}/{expected_symbols} profile symbols "
                         f"(+{max(0, res['entry_match'] - matched)} derived layout entries); "
                         f"hook-eligible {res['hook_ready']}")
    return res


def evaluate_mod(mod: str, run_dir: Path | None) -> dict:
    entry = {"mod": mod, "verdict": "NO-LOG", "reason": "", "log": "", "run_dir": str(run_dir or ""),
             "lines": 0, "evidence": []}
    if not run_dir:
        entry["verdict"] = "FAIL"
        entry["reason"] = "harness produced no run directory"
        return entry
    inj = run_dir / "inject-results.txt"
    if inj.exists():
        text = inj.read_text(errors="replace")
        entry["inject"] = " | ".join(l.strip() for l in text.splitlines() if l.strip())
        if "FAIL" in text.upper():
            entry["verdict"] = "FAIL"
            entry["reason"] = "injection failed: " + " | ".join(
                l for l in text.splitlines() if l.strip().upper().startswith("FAIL"))
            return entry
    ev = pexdata(run_dir)
    if not ev:
        entry["verdict"] = "FAIL"
        entry["reason"] = "no PEXData evidence collected"
        return entry
    # Prefer <Mod>/<Mod>.log; fall back to any log under the Mod's folder,
    # then to logs some Mods write next to their DLL in the run directory.
    candidates = []
    exact = ev / mod / f"{mod}.log"
    if exact.exists():
        candidates = [exact]
    else:
        candidates = [Path(p) for p in glob.glob(str(ev / mod / "*.log"))]
    if not candidates:
        beside_dll = run_dir / "dlls" / f"{mod}.log"
        candidates = [beside_dll] if beside_dll.exists() else [
            Path(p) for p in glob.glob(str(run_dir / "dlls" / f"{mod}*.log"))]
    lines: list[str] = []
    for p in candidates:
        lines += [l.rstrip() for l in read_text(p).splitlines() if l.strip()]
    if not lines:
        # Some probes only log on demand; if the injector succeeded we still
        # report LOADED instead of pretending the Mod ran.
        entry["verdict"] = "LOADED"
        entry["reason"] = "injected; no log output (menu-only run)"
        return entry
    entry["lines"] = len(lines)
    try:
        entry["log"] = str(candidates[0].relative_to(ev))
    except ValueError:
        entry["log"] = candidates[0].name
    entry["evidence"] = lines[:12]
    rules = MOD_RULES.get(mod, {})
    fail = first_match(lines, rules.get("fail", [r"startup failed"]))
    partial = first_match(lines, rules.get("partial", []))
    ready = first_match(lines, rules.get("ready", [r"\bready\b"]))
    if fail:
        entry["verdict"] = "FAIL"
        entry["reason"] = fail
    elif partial:
        entry["verdict"] = "PARTIAL"
        entry["reason"] = partial
    elif ready:
        entry["verdict"] = "PASS"
        entry["reason"] = ready
    else:
        entry["verdict"] = "LOADED"
        entry["reason"] = "log present, no explicit ready marker"
    if mod == "ModSettingsDemo" and entry["verdict"] == "PASS":
        # Registration is verified; the OreUI page itself is not exercised by a
        # menu-only harness run, so do not claim UI coverage.
        entry["verdict"] = "LOADED"
        entry["reason"] = ready + " (settings registered; OreUI page not exercised)"
    return entry


# --------------------------------------------------------------------------
# API coverage
# --------------------------------------------------------------------------
def api_coverage(out_dir: Path, mods: list[dict]) -> dict:
    inv = out_dir / "api-inventory.json"
    if not inv.exists():
        return {"available": False, "reason": "api-inventory.json not generated"}
    data = json.loads(inv.read_text())
    verdict = {}
    reason = {}
    for m in mods:
        verdict[m["mod"]] = m["verdict"]
        reason[m["mod"]] = m["reason"]
    rows = []
    for it in data.get("cpp", []):
        users = [u for u in it.get("used_by", []) if u in verdict]
        states = {u: verdict[u] for u in users}
        if not users:
            state = "UNEXERCISED"
        elif any(s == "PASS" for s in states.values()):
            state = "PASS"
        elif any(s in ("PARTIAL", "LOADED") for s in states.values()):
            state = "PARTIAL"
        else:
            state = "BLOCKED"
        note = next((reason[u] for u in users if verdict[u] in ("FAIL", "PARTIAL", "BLOCKED")), "")
        if not users and it.get("used_by"):
            note = ("only referenced by " + ", ".join(it["used_by"]) +
                    " (not in this run's default-dist set)")
        rows.append({
            "name": it["type"], "header": it["header"], "kind": it["kind"],
            "members": len(it.get("members", [])), "used_by": users,
            "raw_used_by": it.get("used_by", []), "state": state, "reason": note,
        })
    counts: dict[str, int] = {}
    for r in rows:
        counts[r["state"]] = counts.get(r["state"], 0) + 1
    ts_rows = []
    for it in data.get("ts", []):
        users = [u for u in it.get("used_by", []) if u in verdict]
        state = "UNEXERCISED"
        if users:
            state = "PASS" if any(verdict[u] == "PASS" for u in users) else "BLOCKED"
        ts_rows.append({"name": it["name"], "kind": it["kind"], "used_by": users,
                        "raw_used_by": it.get("used_by", []), "state": state})
    return {"available": True, "cpp": rows, "cpp_counts": counts,
            "ts": ts_rows, "ts_files": data.get("ts_files", [])}


# --------------------------------------------------------------------------
# Re-judge an existing out dir (no game launch)
# --------------------------------------------------------------------------
def rejudge(out_dir: Path) -> int:
    """Re-run the judging + report stages over an existing out dir.

    The out dir keeps one symlink per live run (``runs/<timestamp>``) and the
    profile it staged, so improving the judge rules does not require spending
    another 20 minutes of game boots.
    """
    results_path = out_dir / "results.json"
    if not results_path.exists():
        raise SystemExit(f"not an auto-verify out dir (no results.json): {out_dir}")
    results = json.loads(results_path.read_text(encoding="utf-8"))
    profile = json.loads((out_dir / "profile.json").read_text(encoding="utf-8"))
    expected = sorted(profile.get("symbols", {}))
    runs = sorted(p for p in (out_dir / "runs").iterdir() if p.is_dir() or p.is_symlink())
    results["generated_utc"] = now()
    results["mods"] = []
    results["signatures"] = {}
    for run_dir in runs:
        names = sorted(p.stem for p in (run_dir / "dlls").glob("*.dll"))
        if names == ["CheckSig"] and not results["signatures"]:
            results["signatures"] = evaluate_checksig(run_dir, expected)
            results["signatures"]["expected"] = len(expected)
            results["signatures"]["run_dir"] = str(run_dir)
            continue
        mod = next((mod_key_from_dll(n) for n in names if n != "CheckSig"), "")
        if mod:
            results["mods"].append(evaluate_mod(mod, run_dir))
    signature_failed = results["signatures"].get("verdict") != "PASS"
    ap_rc = run([sys.executable, str(REPO / "tools/api_inventory.py"), "--out-dir", str(out_dir)],
                out_dir / "api-inventory.log")
    if ap_rc != 0:
        results["api"] = {"available": False, "reason": f"api_inventory.py exit {ap_rc}"}
    else:
        results["api"] = api_coverage(out_dir, results["mods"])
    mod_failed = any(m["verdict"] in ("FAIL", "PARTIAL") for m in results["mods"])
    results["exit_code"] = 1 if (signature_failed or mod_failed) else 0
    results["verdict"] = "PASS" if results["exit_code"] == 0 else "FAIL"
    write_report(out_dir, results)
    results_path.write_text(json.dumps(results, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")
    print(f"re-judged {len(results['mods'])} Mods from {len(runs)} run dir(s)")
    print(f"verdict: {results['verdict']} (exit {results['exit_code']})")
    return results["exit_code"]


# --------------------------------------------------------------------------
# Report
# --------------------------------------------------------------------------
def now() -> str:
    return _dt.datetime.now(_dt.timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ")


def write_report(out_dir: Path, results: dict) -> None:
    sig = results["signatures"]
    mods = results["mods"]
    api = results["api"]
    lines: list[str] = []
    w = lines.append
    w(f"# Auto-verify report — BedrockDynamicSDK {results['version']}\n")
    w(f"- generated: {results['generated_utc']}")
    w(f"- harness: `{results['harness']}`")
    w(f"- dist: `{results['dll_dir']}`")
    w(f"- profile: `{results['profile']['manifest']}` (sha256 of parts verified)")
    w(f"- staged EXE: `{results['identity']['exe_path']}`")
    w(f"  - file sha256: `{results['identity']['file_sha256']}`")
    w(f"  - .text sha256: `{results['identity']['text_sha256']}`")
    w(f"  - profile target file sha256: `{results['identity']['target_file_sha256']}`")
    w(f"  - profile target .text sha256: `{results['identity']['target_text_sha256']}`")
    w(f"  - match: file={results['identity']['file_match']} text={results['identity']['text_match']}\n")
    w("## Summary\n")
    w("| area | PASS | FAIL/PARTIAL | detail |")
    w("|---|---|---|---|")
    matched = sig['expected'] - len(sig.get('missing', [])) - len(sig.get('mismatched', []))
    w(f"| signatures | {matched}/{sig['expected']} | {sig['expected'] - matched} | "
      f"state={sig['state']}; {sig['entry_match']} entries incl. derived layouts |")
    passed = sum(1 for m in mods if m["verdict"] == "PASS")
    failed = [m for m in mods if m["verdict"] in ("FAIL", "PARTIAL")]
    w(f"| Mods | {passed}/{len(mods)} | {len(failed)} | CheckSig first in every run |")
    if api.get("available"):
        c = api["cpp_counts"]
        w(f"| public C++ API items | {c.get('PASS', 0)} | {c.get('BLOCKED', 0) + c.get('PARTIAL', 0)} | "
          f"{c.get('UNEXERCISED', 0)} unexercised |")
    w("")
    w("## Signature checks (CheckSig full profile)\n")
    w(f"- expected symbols in profile: **{sig['expected']}**")
    w(f"- entry-guard matches: **{sig['entry_match']}**")
    w(f"- hook-eligible: {sig['hook_ready']}; verification complete: {sig['verified']}")
    w(f"- identity: loaded EXE sha256 `{sig['exe_sha256']}`; profile .text match: {sig['text_match']}")
    w(f"- verdict: **{sig['verdict']}** — {sig['reason']}\n")
    w("## Mods\n")
    w("| Mod | Verdict | Reason | Run |")
    w("|---|---|---|---|")
    for m in mods:
        reason = (m["reason"] or "").replace("|", "\\|")[:180]
        w(f"| {m['mod']} | {m['verdict']} | {reason} | `{Path(m['run_dir']).name if m['run_dir'] else '—'}` |")
    w("\n## API coverage\n")
    if api.get("available"):
        w(f"C++ inventory: {len(api['cpp'])} public items; states: {api['cpp_counts']}.\n")
        w("| state | count | meaning |")
        w("|---|---|---|")
        w("| PASS | {} | used by a Mod whose live run passed |".format(api["cpp_counts"].get("PASS", 0)))
        w("| PARTIAL | {} | used only by a Mod that started with a subsystem failure |".format(api["cpp_counts"].get("PARTIAL", 0)))
        w("| BLOCKED | {} | used only by a Mod that failed to start (reason below) |".format(api["cpp_counts"].get("BLOCKED", 0)))
        w("| UNEXERCISED | {} | no default-dist consumer references it |".format(api["cpp_counts"].get("UNEXERCISED", 0)))
        blocked = [r for r in api["cpp"] if r["state"] == "BLOCKED"]
        if blocked:
            w("\n### Blocked API items (grouped by failure reason)\n")
            groups: dict[str, list[str]] = {}
            for r in blocked:
                groups.setdefault(r["reason"] or "unknown", []).append(f"{r['name']}")
            for reason, names in sorted(groups.items(), key=lambda kv: -len(kv[1])):
                w(f"- **{reason[:200]}** ({len(names)}): {', '.join(names[:12])}"
                  + (" …" if len(names) > 12 else ""))
        w("\n### Unexercised API items\n")
        for r in api["cpp"]:
            if r["state"] == "UNEXERCISED":
                extra = f" — {r['reason']}" if r.get("reason") else ""
                w(f"- `{r['header']}` {r['name']} ({r['kind']}){extra}")
        w("\n### TypeScript surface\n")
        used = [t for t in api["ts"] if t.get("raw_used_by")]
        w(f"{len(api['ts'])} declarations; {len(used)} referenced by a script source"
          + (f" ({', '.join(sorted({u for t in used for u in t['raw_used_by']}))})" if used else "")
          + "; none exercised by a default-dist run." )
    else:
        w(f"not available: {api.get('reason')}")
    w("\n## Evidence\n")
    w(f"- machine-readable: `{out_dir/'results.json'}`")
    w(f"- per-run logs: `{out_dir/'runs'}`")
    (out_dir / "REPORT.md").write_text("\n".join(lines) + "\n", encoding="utf-8")


# --------------------------------------------------------------------------
# Main
# --------------------------------------------------------------------------
def main(argv: list[str]) -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--version", default=default_version())
    ap.add_argument("--harness", default=str(Path.home() / "WorkSpace/BedrockAutoTest"))
    ap.add_argument("--dll-dir", default="")
    ap.add_argument("--out", default="")
    ap.add_argument("--build", action="store_true", help="build dist/<version> first")
    ap.add_argument("--mods", default="", help="comma list; default = every DLL in dist")
    ap.add_argument("--settle", type=int, default=30)
    ap.add_argument("--menu-timeout", type=int, default=180)
    ap.add_argument("--skip-api", action="store_true")
    ap.add_argument("--dry-run", action="store_true")
    ap.add_argument("--report-only", default="",
                    help="re-judge an existing out dir from its run symlinks (no game launch)")
    args = ap.parse_args(argv[1:])

    version = args.version
    harness = Path(args.harness).expanduser()
    dll_dir = Path(args.dll_dir).expanduser() if args.dll_dir else REPO / "dist" / version
    stamp = _dt.datetime.now().strftime("%Y%m%d-%H%M%S")
    out_dir = Path(args.out).expanduser() if args.out else REPO / "auto-verify-out" / f"{version}-{stamp}"
    out_dir.mkdir(parents=True, exist_ok=True)
    (out_dir / "runs").mkdir(exist_ok=True)

    if args.report_only:
        return rejudge(Path(args.report_only).expanduser())

    if not (harness / "run-test.sh").exists():
        raise SystemExit(f"harness not found: {harness}/run-test.sh")
    if args.build:
        rc = run(["bash", str(REPO / "build-linux.sh")], out_dir / "build.log")
        if rc != 0:
            raise SystemExit("build failed; see build.log")

    # ---- profile + EXE identity -----------------------------------------
    manifest = profile_manifest(version)
    if not manifest.exists():
        raise SystemExit(f"no profile data for {version}: {manifest}")
    profile = load_version_profile(version)
    profile_path = out_dir / "profile.json"
    profile_path.write_text(json.dumps(profile, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
    target = profile.get("target", {})

    settings = set_bol_build(version)
    exe = staged_exe(settings, version)
    if not exe.exists():
        raise SystemExit(f"staged EXE missing: {exe}")
    file_sha, text_sha = pe_text_digest(exe)
    identity = {
        "exe_path": str(exe),
        "file_sha256": file_sha,
        "text_sha256": text_sha,
        "target_file_sha256": target.get("sha256", ""),
        "target_text_sha256": target.get("text_sha256", ""),
        "file_match": file_sha.lower() == str(target.get("sha256", "")).lower(),
        "text_match": text_sha.lower() == str(target.get("text_sha256", "")).lower(),
    }
    if not (identity["file_match"] or identity["text_match"]):
        raise SystemExit(
            "staged EXE does not match the profile target; refusing to run "
            f"(file {file_sha}, text {text_sha})")
    staged_dirs = stage_checksig(profile, profile_path, out_dir)
    print(f"staged profile into {len(staged_dirs)} user dir(s)")

    # ---- Mod list --------------------------------------------------------
    all_dlls = sorted(p.name for p in dll_dir.glob("*.dll")) if dll_dir.is_dir() else []
    if not all_dlls:
        raise SystemExit(f"no DLLs in {dll_dir}")
    if args.mods:
        wanted = [m.strip() for m in args.mods.split(",") if m.strip()]
        mods = [m for m in wanted if m in {mod_key_from_dll(d) for d in all_dlls} or m == "CheckSig"]
    else:
        mods = [mod_key_from_dll(d) for d in all_dlls]
    mods = ["CheckSig"] + [m for m in dict.fromkeys(mods) if m != "CheckSig"]
    expected_symbols = len(profile.get("symbols", {}))
    print(f"version={version} symbols={expected_symbols} mods={mods}")

    if args.dry_run:
        print(f"dry run: out={out_dir}")
        return 0

    # ---- CheckSig + per-Mod runs ----------------------------------------
    results: dict = {
        "version": version, "generated_utc": now(), "harness": str(harness),
        "dll_dir": str(dll_dir), "profile": {"manifest": str(manifest), "symbols": expected_symbols,
                                             "layouts": sorted(profile.get("layouts", {}))},
        "identity": identity, "dist_dlls": all_dlls, "signatures": {}, "mods": [], "api": {},
    }
    for mod in mods:
        log = out_dir / "runs" / f"{mod}.log"
        print(f"--- {mod}")
        rc, run_dir = run_mod(harness, dll_dir, mod, args.settle, args.menu_timeout, log)
        run_path = harness / "runs" / run_dir if run_dir else None
        if mod == "CheckSig":
            results["signatures"] = evaluate_checksig(run_path, sorted(profile.get("symbols", {})))
            results["signatures"]["expected"] = expected_symbols
            results["signatures"]["run_dir"] = str(run_path or "")
            s = results["signatures"]
            print(f"    signatures: {s['verdict']} ({s['reason']})")
        else:
            entry = evaluate_mod(mod, run_path)
            results["mods"].append(entry)
            print(f"    {entry['verdict']}: {entry['reason'][:120]}")
        freed = prune_checksig_evidence(run_path, keep_detect=(mod == "CheckSig"))
        if freed:
            print(f"    pruned {freed // (1024 * 1024)} MiB of CheckSig evidence")
        _ = rc

    signature_failed = results["signatures"].get("verdict") != "PASS"

    # ---- API coverage ----------------------------------------------------
    if args.skip_api:
        results["api"] = {"available": False, "reason": "--skip-api"}
    else:
        ap_rc = run([sys.executable, str(REPO / "tools/api_inventory.py"), "--out-dir", str(out_dir)],
                    out_dir / "api-inventory.log")
        if ap_rc != 0:
            results["api"] = {"available": False, "reason": f"api_inventory.py exit {ap_rc}"}
        else:
            results["api"] = api_coverage(out_dir, results["mods"])

    mod_failed = any(m["verdict"] in ("FAIL", "PARTIAL") for m in results["mods"])
    results["exit_code"] = 1 if (signature_failed or mod_failed) else 0
    results["verdict"] = "PASS" if results["exit_code"] == 0 else "FAIL"

    # Persist evidence references.
    for m in results["mods"]:
        if m["run_dir"]:
            dst = out_dir / "runs" / Path(m["run_dir"]).name
            if not dst.exists():
                try:
                    os.symlink(m["run_dir"], dst)
                except OSError:
                    pass
    sig_run = results["signatures"].get("run_dir", "")
    if sig_run:
        dst = out_dir / "runs" / Path(sig_run).name
        if not dst.exists():
            try:
                os.symlink(sig_run, dst)
            except OSError:
                pass

    write_report(out_dir, results)
    (out_dir / "results.json").write_text(json.dumps(results, indent=2, ensure_ascii=False) + "\n",
                                          encoding="utf-8")
    print(f"\nverdict: {results['verdict']} (exit {results['exit_code']})")
    print(f"report: {out_dir/'REPORT.md'}")
    return results["exit_code"]


if __name__ == "__main__":
    sys.exit(main(sys.argv))
