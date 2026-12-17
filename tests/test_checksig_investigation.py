"""Regression test for checksig_investigation.py version parameterization.

Verifies that the tool accepts --version and --old arguments and that
the generated catalog targets the correct version/SHA.
"""
import json
import subprocess
import sys
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parents[1]
TOOL = ROOT / "tools" / "checksig_investigation.py"


def test_checksig_investigation_accepts_version_args():
    """Tool should accept --version and --old arguments."""
    result = subprocess.run(
        [sys.executable, str(TOOL), "--help"],
        capture_output=True,
        text=True,
        cwd=ROOT,
    )
    assert result.returncode == 0
    assert "--version" in result.stdout
    assert "--old" in result.stdout


def test_requirements_file_exists_for_1_26_71_1():
    """Requirements file for 1.26.71.1 should exist with correct target."""
    req_path = ROOT / "exsample/DevClient/CheckSig/investigation/requirements-1.26.71.1.json"
    assert req_path.exists(), f"Missing {req_path}"

    data = json.loads(req_path.read_text(encoding="utf-8"))
    assert data["target"]["version"] == "1.26.71.1"
    assert data["target"]["sha256"] == "3c3ccf16e2b170511f01d88a4d06f69caed861619a7466f63a4f50bf15556b56"
    assert data["reference_version"] == "1.26.70.3"
    assert len(data["requirements"]) > 0
    assert len(data["groups"]) > 0
    assert len(data["mods"]) > 0


def test_cmakelists_uses_1_26_71_1_requirements():
    """CMakeLists.txt should reference the 1.26.71.1 requirements file."""
    cmake_path = ROOT / "exsample/DevClient/CheckSig/CMakeLists.txt"
    content = cmake_path.read_text(encoding="utf-8")
    assert "requirements-1.26.71.1.json" in content
    # Should not reference old version
    assert "requirements-1.26.60.5.json" not in content
