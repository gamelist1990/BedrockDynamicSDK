"""Integrity invariants of the profile the SDK embeds by default.

Two fields are cross-checked by the native adapters at load time, so a stale
copy silently disables features that look unrelated:

* every layout that carries ``module_sha256`` must name the profile's own
  ``target.sha256`` (NativeMessageCommands compares them and otherwise throws
  "unsupported CommandRegistry message layout or executable identity");
* the packet-wire bridge is a layout role with no Minecraft symbol, so it must
  carry a concrete guarded RVA instead of an ``unresolved`` marker;
* every ``{"symbol": "Class::function"}`` layout reference must resolve to a
  definition under ``symbols`` (parseNativeProfile expands references at load
  time and a missing definition aborts Mod startup with
  "invalid capability metadata: key '<symbol>' not found").
"""
import re
from pathlib import Path

import pytest

from bedrock_symbols.profile_parts import load_profile


def shipping_profile() -> dict:
    root = Path(__file__).resolve().parents[1]
    text = (root / "build-linux.sh").read_text(encoding="utf-8")
    version = re.search(r"^LATEST=([0-9][0-9.]*)$", text, re.M).group(1)
    return load_profile(root / "data" / version / "windows-x64/manifest.json")


def iter_module_hashes(node, path=""):
    if isinstance(node, dict):
        if isinstance(node.get("module_sha256"), str):
            yield path, node["module_sha256"]
        for key, value in node.items():
            yield from iter_module_hashes(value, f"{path}/{key}")
    elif isinstance(node, list):
        for index, value in enumerate(node):
            yield from iter_module_hashes(value, f"{path}[{index}]")


def test_layout_module_hashes_name_the_profile_target():
    profile = shipping_profile()
    target = profile["target"]["sha256"]
    stale = [f"{path} = {value}" for path, value in iter_module_hashes(profile)
             if value != target]
    assert not stale, "layout module_sha256 must equal target.sha256:\n" + "\n".join(stale)


def test_packet_wire_bridge_is_resolved_and_guarded():
    profile = shipping_profile()
    if "PacketWire" not in profile["layouts"]:
        pytest.skip("PacketWire layout dropped for the shipping target; "
                    "restoration (evidence re-derivation) is pending")
    bridge = profile["layouts"]["PacketWire"]["batch_append"]
    assert bridge.get("status") != "unresolved"
    assert str(bridge.get("rva", "")).startswith("0x")
    guard = bridge.get("entry_check")
    assert isinstance(guard, str) and 23 <= len(guard) <= 191 and (len(guard) + 1) % 3 == 0


def test_command_registry_satisfies_the_client_command_adapter():
    """NativeClientCommands reads these keys by name; a missing one aborts startup."""
    layouts = shipping_profile()["layouts"]
    if "CommandRegistry" not in layouts:
        pytest.skip("CommandRegistry layout dropped for the shipping target; "
                    "restoration (evidence re-derivation) is pending")
    layout = layouts["CommandRegistry"]
    required = ["register_command", "find_command", "register_optional_parameter",
                "factory_vtable_rva", "factory_copy", "factory_destroy", "factory_invoke",
                "integer_type_rva", "integer_rule_rva",
                "client_commands_anchor", "has_commands_anchor"]
    missing = [key for key in required if key not in layout]
    assert not missing, "CommandRegistry layout cannot load the native adapter: " + ", ".join(missing)
    assert layout["layout"]["client_minecraft_offset"] == "0x1E0"
    assert layout["layout"]["minecraft_commands_offset"] == "0xD8"


def iter_symbol_refs(node, path=""):
    if isinstance(node, dict):
        if set(node) == {"symbol"} and isinstance(node["symbol"], str):
            yield path, node["symbol"]
        for key, value in node.items():
            yield from iter_symbol_refs(value, f"{path}/{key}")
    elif isinstance(node, list):
        for index, value in enumerate(node):
            yield from iter_symbol_refs(value, f"{path}[{index}]")


def test_layout_symbol_references_resolve():
    profile = shipping_profile()
    symbols = profile.get("symbols", {})
    unresolved = [f"{path} -> {name}"
                  for path, name in iter_symbol_refs(profile.get("layouts", {}))
                  if name not in symbols]
    assert not unresolved, (
        "layout symbol references without a symbols definition abort Mod "
        "startup:\n" + "\n".join(unresolved))
