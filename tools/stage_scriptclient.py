"""Stage only supported ScriptClient SDK sources and examples for a Windows artifact."""

import argparse
import json
from pathlib import Path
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
    with ZipFile(archive) as z:
        entries = {item.filename.replace("\\", "/"): item for item in z.infolist()}
        for path in bundle.rglob("*"):
            if path.is_file():
                key = path.relative_to(bundle.parent).as_posix()
                if key not in entries or z.read(entries[key]) != path.read_bytes():
                    raise ValueError(f"Missing or stale ScriptClient archive entry: {key}")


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
