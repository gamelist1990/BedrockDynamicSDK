"""Verify the public ScriptClient distribution, not the developer checkout."""

import json
from pathlib import Path
import shutil
from zipfile import ZipFile

import pytest

import stage_scriptclient as release


PACKAGES = {"@minecraft/server", "@minecraft/server-net", "@bedrock/client", "@bedrock/vanilla-data"}
PUBLIC_FILES = {"tsconfig.base.json", "node_modules/@bedrock/vanilla-data/index.js"} | {
    f"node_modules/{name}/{file}"
    for name in PACKAGES
    for file in ("index.d.ts", "package.json")
}


def test_stage_only_public_modules(tmp_path, monkeypatch):
    source = tmp_path / "source"
    for path in PUBLIC_FILES:
        relative = Path("sdk/ts") / path
        (source / relative).parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(release.ROOT / relative, source / relative)
    for name in ("EffectFake", "OfficialStyle"):
        relative = Path("exsample/ScriptClient/examples") / name
        shutil.copytree(release.ROOT / relative, source / relative,
                        ignore=shutil.ignore_patterns("node_modules", "dist", "build"))
    (source / "data").mkdir()
    shutil.copyfile(release.ROOT / "data/manifest.json", source / "data/manifest.json")
    metadata = json.loads((source / "data/manifest.json").read_text(encoding="utf-8"))
    version = metadata["default_version"]
    catalog = metadata["versions"][version]["windows-x64"]["vanilla_data"]
    assert Path(catalog).parent == Path("data/vanilla")
    (source / catalog).parent.mkdir(parents=True, exist_ok=True)
    shutil.copyfile(release.ROOT / catalog, source / catalog)

    # A checkout upgraded in-place can have the retired runtime and local
    # editor/build output. Nothing other than the public files should ship.
    stale = source / "sdk/ts/node_modules/@bedrock/sdk"
    stale.mkdir(parents=True, exist_ok=True)
    (stale / "index.js").write_text("stale", encoding="utf-8")
    (source / "sdk/ts/local.txt").write_text("not public", encoding="utf-8")

    monkeypatch.setattr(release, "ROOT", source)
    bundle = tmp_path / "ScriptClientSDK"
    release.stage(bundle, version)
    sdk = bundle / "sdk/ts"
    assert {p.relative_to(sdk).as_posix() for p in sdk.rglob("*") if p.is_file()} == PUBLIC_FILES
    base = json.loads((sdk / "tsconfig.base.json").read_text(encoding="utf-8"))
    paths = base["compilerOptions"]["paths"]
    assert set(paths) == PACKAGES
    for name in PACKAGES:
        package = sdk / "node_modules" / name
        info = json.loads((package / "package.json").read_text(encoding="utf-8"))
        assert info["name"] == name
        assert (package / info["types"]).resolve() == package / "index.d.ts"
        assert [sdk / path for path in paths[name]] == [package]
    for name in ("EffectFake", "OfficialStyle"):
        example = bundle / "examples" / name
        config = json.loads((example / "tsconfig.json").read_text(encoding="utf-8"))
        assert (example / config["extends"]).resolve() == sdk / "tsconfig.base.json"
        assert (example / "src/index.ts").is_file()
    with pytest.raises(FileExistsError):
        release.stage(bundle, version)


@pytest.mark.parametrize("defect", [
    None, "missing", "changed", "extra", "duplicate", "case-alias", "dot-alias",
])
def test_archive_requires_exact_sdk_contents(tmp_path, defect):
    bundle = tmp_path / "ScriptClientSDK"
    config = bundle / "sdk/ts/tsconfig.base.json"
    config.parent.mkdir(parents=True)
    config.write_bytes(b"{}")
    archive = tmp_path / "ScriptClient.zip"
    key = config.relative_to(tmp_path).as_posix()
    with ZipFile(archive, "w") as z:
        # Release assets and directory entries are legitimate, including
        # separators emitted by older Windows Compress-Archive versions.
        z.writestr("ScriptClient.dll", b"dll")
        z.writestr("profile/manifest.json", b"{}")
        z.writestr("README.md", b"read me")
        z.writestr("ScriptClientSDK/sdk/", b"")
        z.writestr("ScriptClientSDK\\sdk\\ts\\", b"")
        if defect != "missing":
            z.writestr(key.replace("/", "\\"), b"[]" if defect == "changed" else b"{}")
        if defect == "extra":
            z.writestr("ScriptClientSDK/sdk/ts/node_modules/@bedrock/sdk/index.js", b"retired")
        if defect == "duplicate":
            z.writestr(key, b"{}")
        if defect == "case-alias":
            z.writestr(key.lower(), b"stale")
        if defect == "dot-alias":
            z.writestr("./" + key, b"stale")
    if defect is None:
        release.verify(bundle, archive)
    else:
        with pytest.raises(ValueError):
            release.verify(bundle, archive)
