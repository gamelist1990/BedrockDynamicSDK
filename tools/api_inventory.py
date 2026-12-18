#!/usr/bin/env python3
"""Inventory the public SDK surface and map it to example consumers.

Reads ``sdk/include/bedrock/sdk/*.hpp`` (public C++ surface) and the two
ScriptClient entry points (@minecraft/server and @bedrock/client), then greps
the example Mod/Probe sources for each declaration.

Output (JSON + Markdown) is consumed by ``tools/auto_verify.py`` to turn live
Mod verdicts into per-API coverage.

Usage:
    python3 tools/api_inventory.py [--out-dir DIR]
"""
from __future__ import annotations

import argparse
import glob
import json
import os
import re
import sys
from pathlib import Path

REPO = Path(__file__).resolve().parent.parent
INC = REPO / "sdk/include/bedrock/sdk"

# Mods shipped in the default dist/ output of build-linux.sh.
DIST_MODS = {
    "AutoMine": "exsample/AutoMine",
    "HitBox": "exsample/HitBox",
    "SpeedBuilder": "exsample/SpeedBuilder",
    "Diet": "exsample/Diet",
    "DynamicClient": "exsample/DynamicClient",
    "CheckSig": "exsample/DevClient/CheckSig",
    "BlockProbe": "exsample/DevClient/BlockProbe",
    "CraftProbe": "exsample/DevClient/CraftProbe",
    "InputProbe": "exsample/DevClient/InputProbe",
    "StackProbe": "exsample/DevClient/StackProbe",
    "Fake": "exsample/DevClient/Fake",
    "Top": "exsample/DevClient/Top",
    "GlobalResourcePack": "exsample/DevClient/GlobalResourcePack",
    "ModSettingsDemo": "exsample/DevClient/ModSettingsDemo",
    "ClientInfoProbe": "exsample/DevClient/ClientInfoProbe",
    # Stage B only (./build-linux.sh --stage-b); not part of the default dist set.
    "ScriptClient": "exsample/ScriptClient",
}


def strip_comments(text: str) -> str:
    text = re.sub(r"/\*.*?\*/", "", text, flags=re.S)
    return re.sub(r"//[^\n]*", "", text)


def consumer_sources(exts: tuple[str, ...]) -> dict[str, str]:
    out = {}
    for name, rel in DIST_MODS.items():
        buf = []
        for path in glob.glob(os.path.join(REPO, rel, "**", "*"), recursive=True):
            if not os.path.isfile(path) or not path.endswith(exts):
                continue
            if "/build" in path or "/node_modules/" in path:
                continue
            try:
                buf.append(Path(path).read_text(errors="replace"))
            except OSError:
                pass
        out[name] = "\n".join(buf)
    return out


def match_body(text: str, start: int) -> str:
    depth = 0
    i = text.find("{", start)
    if i < 0:
        return ""
    j = i
    while j < len(text):
        if text[j] == "{":
            depth += 1
        elif text[j] == "}":
            depth -= 1
            if depth == 0:
                return text[i + 1 : j]
        j += 1
    return text[i + 1 :]


def cpp_surface() -> list[dict]:
    items: list[dict] = []
    for hdr in sorted(glob.glob(str(INC / "*.hpp"))):
        text = strip_comments(Path(hdr).read_text(errors="replace"))
        hname = os.path.basename(hdr)
        for m in re.finditer(r"^\s*(?:class|struct)\s+([A-Za-z_]\w*)\s*(?::[^;{]*)?\{", text, re.M):
            name = m.group(1)
            kind = "struct" if m.group(0).strip().startswith("struct") else "class"
            body = match_body(text, m.end() - 1)
            members: list[str] = []
            access = "public" if kind == "struct" else "private"
            for line in body.splitlines():
                ls = line.strip()
                if re.match(r"^(public|private|protected)\s*:", ls):
                    access = ls.split(":")[0]
                    continue
                if access != "public":
                    continue
                if ls.startswith(("friend ", "using ", "typedef ", "static_assert", "template")):
                    continue
                fm = re.match(
                    r"(?:\[\[[^\]]*\]\]\s*)*(?:virtual\s+|static\s+|inline\s+|constexpr\s+|explicit\s+)*"
                    r"(?:[A-Za-z_][\w:<>,\s\*&]*?)\s+(~?[A-Za-z_]\w*)\s*\(",
                    ls,
                )
                if fm and fm.group(1) not in (name, "~" + name):
                    members.append(fm.group(1))
            items.append({"header": hname, "type": name, "kind": kind,
                          "members": sorted(set(members))})
        for m in re.finditer(r"^\s*enum\s+(?:class\s+)?([A-Za-z_]\w*)", text, re.M):
            items.append({"header": hname, "type": m.group(1), "kind": "enum", "members": []})
        for m in re.finditer(r"^\s*using\s+([A-Za-z_]\w*)\s*=", text, re.M):
            items.append({"header": hname, "type": m.group(1), "kind": "using", "members": []})
        for m in re.finditer(
            r"^\s*(?:\[\[nodiscard\]\]\s*)?(?:inline\s+)?(?:constexpr\s+)?"
            r"[A-Za-z_][\w:<>,\s\*&]*?\s+([A-Za-z_]\w*)\s*\([^;{]*\)\s*(?:noexcept\s*)?\{",
            text, re.M,
        ):
            nm = m.group(1)
            if nm in ("if", "for", "while", "switch", "return", "catch"):
                continue
            if any(it["type"] == nm for it in items):
                continue
            items.append({"header": hname, "type": nm, "kind": "function", "members": []})

    # A type can be forward declared in several headers; merge its rows.
    merged: dict[tuple[str, str], dict] = {}
    for it in items:
        key = (it["type"], it["kind"])
        if key in merged:
            merged[key]["members"] = sorted(set(merged[key]["members"]) | set(it["members"]))
            if it["header"] not in merged[key]["header"]:
                merged[key]["header"] += "," + it["header"]
        else:
            merged[key] = it
    return list(merged.values())


def annotate_usage(items: list[dict], sources: dict[str, str]) -> None:
    for it in items:
        used, comment_only = [], []
        pattern = re.compile(r"\b" + re.escape(it["type"] if "type" in it else it["name"]) + r"\b")
        for mod, text in sources.items():
            if not pattern.search(text):
                continue
            real = any(
                not line.strip().startswith(("//", "*", "/*")) and pattern.search(line)
                for line in text.splitlines()
            )
            (used if real else comment_only).append(mod)
        it["used_by"] = sorted(used)
        it["comment_only"] = sorted(comment_only)
        it["used_in_dist"] = any(m != "ScriptClient" for m in used)


def ts_surface() -> tuple[list[dict], list[str]]:
    # Missing declarations must fail the inventory, not report a valid empty SDK.
    paths = [str(REPO / "sdk/ts/node_modules" / module / "index.d.ts")
             for module in ("@minecraft/server", "@bedrock/client")]
    text = "\n".join(Path(p).read_text(errors="replace") for p in paths)
    items = []
    for m in re.finditer(r"^export\s+(?:declare\s+)?(class|interface|type|enum|function|const|let)\s+([A-Za-z_]\w*)", text, re.M):
        kind, name = m.group(1), m.group(2)
        members: list[str] = []
        if kind in ("class", "interface"):
            body = match_body(text, m.end())
            for line in body.splitlines():
                if line.strip().startswith(("//", "*", "/*")):
                    continue
                fm = re.match(r"\s*(?:(?:static|readonly|async|public)\s+)*([A-Za-z_]\w*)\s*[?(!<:]", line)
                if fm:
                    members.append(fm.group(1))
        items.append({"name": name, "kind": kind, "members": sorted(set(members))})
    return items, paths


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--out-dir", default=str(REPO / "auto-verify/latest"))
    args = ap.parse_args()
    out = Path(args.out_dir)
    out.mkdir(parents=True, exist_ok=True)

    cpp = cpp_surface()
    annotate_usage(cpp, consumer_sources((".cpp", ".hpp", ".h", ".cc", ".cxx", ".ts", ".js")))
    ts, ts_paths = ts_surface()
    annotate_usage(ts, consumer_sources((".ts", ".js")))

    (out / "api-inventory.json").write_text(
        json.dumps({"cpp": cpp, "ts": ts, "ts_files": ts_paths}, indent=1, ensure_ascii=False) + "\n",
        encoding="utf-8",
    )
    with (out / "api-inventory.md").open("w", encoding="utf-8") as fh:
        fh.write("# SDK public API inventory\n\n")
        fh.write(
            f"C++ public items: **{len(cpp)}** across {len({i['header'] for i in cpp})} headers. "
            f"Referenced by a default-dist consumer: **{sum(i['used_in_dist'] for i in cpp)}**; "
            f"never referenced: **{sum(not i['used_by'] for i in cpp)}**.\n\n"
        )
        fh.write("| header | type | kind | members | used by | in dist |\n|---|---|---|---|---|---|\n")
        for it in sorted(cpp, key=lambda x: (x["header"], x["type"])):
            fh.write(
                f"| {it['header']} | {it['type']} | {it['kind']} | {len(it['members'])} | "
                f"{', '.join(it['used_by']) or '—'} | {'yes' if it['used_in_dist'] else 'no'} |\n"
            )
        fh.write("\n## C++ items never referenced by any consumer source\n\n")
        for it in sorted(cpp, key=lambda x: (x["header"], x["type"])):
            if not it["used_by"]:
                fh.write(f"- `{it['header']}` **{it['type']}** ({it['kind']}, {len(it['members'])} members)\n")
        fh.write(
            f"\n## TypeScript surface\n\nTS declarations: **{len(ts)}** from {len(ts_paths)} .d.ts file(s). "
            f"Referenced by a script source: **{sum(bool(i['used_by']) for i in ts)}**.\n\n"
        )
        fh.write("| name | kind | members | used by |\n|---|---|---|---|\n")
        for it in sorted(ts, key=lambda x: x["name"]):
            fh.write(f"| {it['name']} | {it['kind']} | {len(it['members'])} | {', '.join(it['used_by']) or '—'} |\n")

    print(f"cpp={len(cpp)} dist={sum(i['used_in_dist'] for i in cpp)} unused={sum(not i['used_by'] for i in cpp)}")
    print(f"ts={len(ts)} referenced={sum(bool(i['used_by']) for i in ts)}")
    print(f"written: {out/'api-inventory.json'}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
