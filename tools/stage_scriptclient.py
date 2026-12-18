"""Stage only supported ScriptClient SDK sources and examples for a Windows artifact."""

import argparse
import json
from pathlib import Path, PurePosixPath
from shutil import copyfile
from zipfile import ZipFile

from generate_ts_sdk import generate_all

ROOT = Path(__file__).resolve().parents[1]


def stage(bundle: Path, version: str) -> None:
    # Fail on a stale directory rather than shipping unrelated local files.
    bundle.mkdir(parents=True, exist_ok=False)
    generate_all(ROOT, bundle / "sdk/ts", None, version)
    for name in ("OfficialStyle", "EffectFake"):
        source = ROOT / "exsample/ScriptClient/examples" / name
        target = bundle / "examples" / name
        (target / "src").mkdir(parents=True)
        manifest = json.loads((source / "manifest.json").read_text(encoding="utf-8"))
        if not {"*", version}.intersection(manifest["gameVersions"]):
            raise ValueError(f"{name} does not support {version}")
        for path in ("manifest.json", "src/index.ts", "README.md"):
            if path != "README.md" or (source / path).is_file():
                copyfile(source / path, target / path)
        config = json.loads((source / "tsconfig.json").read_text(encoding="utf-8"))
        config["extends"] = "../../sdk/ts/tsconfig.base.json"
        (target / "tsconfig.json").write_text(json.dumps(config, indent=2) + "\n", encoding="utf-8")


def verify(bundle: Path, archive: Path) -> None:
    if not (bundle / "sdk/ts/tsconfig.base.json").is_file():
        raise ValueError("ScriptClient SDK was not staged")
    expected = {
        path.relative_to(bundle.parent).as_posix(): path
        for path in bundle.rglob("*") if path.is_file()
    }
    with ZipFile(archive) as z:
        # DLLs, the game profile and release notes live beside the SDK. Only
        # the SDK subtree must exactly match the staged public package.
        for item in z.infolist():
            raw = item.filename.replace("\\", "/")
            key = PurePosixPath(raw).as_posix()
            if key.partition("/")[0].casefold() != bundle.name.casefold():
                continue
            if raw.endswith("/") and not item.file_size:
                continue  # Compress-Archive may write explicit directory entries.
            path = expected.pop(key, None)
            if path is None:
                raise ValueError(f"Unexpected or duplicate ScriptClient archive entry: {key}")
            if item.file_size != path.stat().st_size or z.read(item) != path.read_bytes():
                raise ValueError(f"Stale ScriptClient archive entry: {key}")
    if expected:
        raise ValueError(f"Missing ScriptClient archive entry: {min(expected)}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("bundle", type=Path)
    mode = parser.add_mutually_exclusive_group(required=True)
    mode.add_argument("--version")
    mode.add_argument("--verify", type=Path)
    args = parser.parse_args()
    if args.verify:
        verify(args.bundle, args.verify)
    else:
        stage(args.bundle, args.version)
