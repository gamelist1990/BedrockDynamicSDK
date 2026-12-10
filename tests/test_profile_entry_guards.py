"""Every native entry guard must satisfy the runtime's own guard rule.

``bedrock::world_native::Bindings::checked`` (internal/include/bedrock/detail/
native_world_access.hpp) refuses a profile whose ``entry_check`` is shorter than
23 characters, longer than 191, or not made of 3-character byte triples. A
truncated guard therefore does not degrade gracefully: it aborts Mod startup
with "bad native guard" after the profile itself passed every hash check.

The 1.26.70.3 profile shipped two such guards (``ClientInstance::getRegion`` and
``ClientInstance::onPlayerLoaded`` held only 6 bytes) and every layout that
referenced them through ``{"symbol": ...}`` failed to load. Keep this test so a
short guard is caught from the data, not from a 20-minute live run.
"""
import re
from pathlib import Path

from bedrock_symbols.profile_parts import load_profile

TRIPLES = re.compile(r"^[0-9A-Fa-f]{2}( [0-9A-Fa-f]{2})*$")
MIN_GUARD_CHARS = 23
MAX_GUARD_CHARS = 191


def iter_entry_checks(node, path):
    if isinstance(node, dict):
        guard = node.get("entry_check")
        if isinstance(guard, str):
            yield path, guard
        for key, value in node.items():
            yield from iter_entry_checks(value, f"{path}/{key}")
    elif isinstance(node, list):
        for index, value in enumerate(node):
            yield from iter_entry_checks(value, f"{path}[{index}]")


def shipping_version(root: Path) -> str:
    """The version the SDK embeds by default (build-linux.sh LATEST)."""
    text = (root / "build-linux.sh").read_text(encoding="utf-8")
    match = re.search(r"^LATEST=([0-9][0-9.]*)$", text, re.M)
    assert match, "build-linux.sh has no LATEST= line"
    return match.group(1)


def test_shipping_profile_entry_checks_fit_the_native_guard_rule():
    root = Path(__file__).resolve().parents[1]
    version = shipping_version(root)
    manifest = root / "data" / version / "windows-x64/manifest.json"
    assert manifest.exists(), f"shipping profile missing: {manifest}"
    profile = load_profile(manifest)
    assert profile["target"]["version"] == version
    offenders = []
    checked = 0
    for path, guard in iter_entry_checks(profile, ""):
        checked += 1
        size = len(guard)
        if not (MIN_GUARD_CHARS <= size <= MAX_GUARD_CHARS and (size + 1) % 3 == 0):
            offenders.append(f"{path} = {guard!r} ({size} chars)")
        elif not TRIPLES.match(guard):
            offenders.append(f"{path} = {guard!r} (not byte triples)")
    assert checked, "shipping profile contains no entry guards at all"
    assert not offenders, (
        f"{version} entry guards rejected by the native runtime:\n" + "\n".join(offenders)
    )
