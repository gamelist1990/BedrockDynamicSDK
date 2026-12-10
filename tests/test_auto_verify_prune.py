"""auto_verify must not let CheckSig's per-run evidence fill the host disk.

A single boot appends several GB to CheckSig/events.jsonl. Judging reads only
<Mod>/<Mod>.log and CheckSig/detect/result.json, so the sweep prunes the rest
as soon as a run is judged.
"""
from pathlib import Path

import auto_verify


def make_run(tmp_path: Path) -> Path:
    run = tmp_path / "runs" / "20261210-000000"
    check = run / "evidence" / "PEXData" / "CheckSig"
    (check / "detect").mkdir(parents=True)
    (check / "detect" / "result.json").write_text('{"state": "ready"}')
    (check / "events.jsonl").write_bytes(b"x" * 4096)
    (check / "result").mkdir()
    (check / "result" / "commands").mkdir()
    (check / "result" / "commands" / "full-audit.result.json").write_text("{}")
    mod = run / "evidence" / "PEXData" / "AutoMine"
    mod.mkdir()
    (mod / "AutoMine.log").write_text("ready\n")
    return run


def test_signature_run_keeps_detect_and_drops_events(tmp_path):
    run = make_run(tmp_path)
    freed = auto_verify.prune_checksig_evidence(run, keep_detect=True)
    check = run / "evidence" / "PEXData" / "CheckSig"
    assert freed == 4096
    assert not (check / "events.jsonl").exists()
    assert (check / "detect" / "result.json").read_text() == '{"state": "ready"}'
    assert (check / "result" / "commands" / "full-audit.result.json").exists()
    assert (run / "evidence" / "PEXData" / "AutoMine" / "AutoMine.log").exists()


def test_mod_run_drops_the_whole_checksig_tree(tmp_path):
    run = make_run(tmp_path)
    auto_verify.prune_checksig_evidence(run, keep_detect=False)
    assert not (run / "evidence" / "PEXData" / "CheckSig").exists()
    assert (run / "evidence" / "PEXData" / "AutoMine" / "AutoMine.log").exists()


def test_missing_run_is_a_no_op(tmp_path):
    assert auto_verify.prune_checksig_evidence(None, keep_detect=True) == 0
    assert auto_verify.prune_checksig_evidence(tmp_path / "absent", keep_detect=False) == 0
