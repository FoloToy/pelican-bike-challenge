#!/usr/bin/env python3
"""Host tests for ranking, evidence validation and generated leaderboard files."""

import contextlib
import io
import json
from pathlib import Path
import sys
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import leaderboard as board  # noqa: E402


def evidence():
    return {
        "model": "Example", "harness": "Runner", "date": "2026-12-12",
        "source": "https://github.com/example/ride/commit/" + "a" * 40,
        "protocol": "v1", "snapshot": "example-v1", "harness_version": "1.0",
        "visual_review": "pending", "controls_review": "pending",
        "full_sha256": "a" * 64, "elf_sha256": "d" * 64,
        "merged_bytes": 415536, "app_bytes": 350000,
        "samples": [
            {"at_ms": n * 10000 + 280, "fps": fps, "late": n,
             "min_heap_bytes": 280000 - n * 1000, "largest_block_bytes": 145000}
            for n, fps in enumerate((49.1, 30.2, 48.0), 1)
        ],
    }


class LeaderboardTest(unittest.TestCase):
    def test_median_and_tie_order(self):
        row = board.summarize(evidence(), "beta")
        self.assertEqual((row["fps"], row["low"], row["high"]), (48.0, 30.2, 49.1))
        self.assertEqual((row["heap"], row["late"]), (277000, 6))
        tie = dict(row, id="alpha", full_sha256="b" * 64)
        slower = dict(row, id="aaa", full_sha256="c" * 64, fps=47.5)
        rows = board.ranked([slower, row, tie])
        self.assertEqual([r["id"] for r in rows], ["alpha", "beta", "aaa"])
        lines = board.table(rows, ["Future Runner"]).splitlines()
        ranked = [line for line in lines if line.startswith("| ")][2:]
        self.assertEqual([line.split("|")[1].strip() for line in ranked], ["1", "1", "3"])
        self.assertIn("Future Runner", lines[-1])
        self.assertNotIn("Future Runner", "".join(ranked))

    def test_reject_duplicate_identity_or_firmware(self):
        row = board.summarize(evidence(), "sample")
        for duplicate in (dict(row, id="other"), dict(row, full_sha256="b" * 64)):
            with self.subTest(id=duplicate["id"]), self.assertRaises(ValueError):
                board.ranked([row, duplicate])

    def test_invalid_windows_and_measurements(self):
        for field, value in (("fps", False), ("fps", 0), ("fps", float("nan")),
                             ("late", -1), ("at_ms", 19200), ("at_ms", 30280),
                             ("min_heap_bytes", 0.5), ("private_note", "must not appear")):
            run = evidence()
            run["samples"][1][field] = value
            with self.subTest(field=field, value=value), self.assertRaises(ValueError):
                board.summarize(run, "sample")
        for samples in (evidence()["samples"][:2], evidence()["samples"] * 2):
            with self.assertRaises(ValueError):
                board.summarize(dict(evidence(), samples=samples), "sample")

    def test_versions_and_pinned_source(self):
        for field, value in (("snapshot", None), ("harness_version", None),
                             ("source", "https://github.com/example/ride/tree/main"),
                             ("full_sha256", "bad"), ("merged_bytes", 350001)):
            with self.subTest(field=field), self.assertRaises(ValueError):
                board.summarize({**evidence(), field: value}, "sample")
        baseline = dict(evidence(), protocol="baseline", snapshot=None, harness_version=None)
        self.assertEqual(board.summarize(baseline, "base")["protocol"], "baseline")


class GenerationTest(unittest.TestCase):
    def setUp(self):
        # Keep all input and generated files in memory, including the CLI check.
        result = board.BENCH / "results/sample.json"
        self.readme = board.ROOT / "README.md"
        self.data = board.BENCH / "data.js"
        self.pending = board.BENCH / "pending.json"
        self.files = {
            result: json.dumps(dict(evidence(), protocol="baseline")),
            self.pending: '["Future Runner"]',
            self.readme: f"Intro\n{board.START}\n{board.END}\nOutro\n",
        }
        stack = contextlib.ExitStack()
        self.addCleanup(stack.close)
        stack.enter_context(patch.object(Path, "glob", return_value=[result]))
        stack.enter_context(patch.object(Path, "is_file", return_value=True))
        stack.enter_context(patch.object(Path, "is_symlink", return_value=False))
        stack.enter_context(patch.object(Path, "exists", return_value=True))
        stack.enter_context(patch.object(Path, "read_text", lambda path, **kw: self.files[path]))
        self.write = stack.enter_context(patch.object(Path, "write_text"))

    def test_pending_separate_from_results(self):
        files = board.generate()
        payload = json.loads(files[self.data].split("const board = ", 1)[1].rstrip(";\n"))
        self.assertEqual(payload["pending"], ["Future Runner"])
        self.assertEqual([row["id"] for row in payload["rows"]], ["sample"])
        self.files[self.pending] = '["Runner"]'
        with self.assertRaises(ValueError):
            board.generate()

    def test_check_fails_on_either_stale_output_without_rewriting(self):
        expected = board.generate()
        self.files.update(expected)
        with patch.object(sys, "argv", ["leaderboard.py", "--check"]), \
                contextlib.redirect_stdout(io.StringIO()), contextlib.redirect_stderr(io.StringIO()):
            board.main()
            for path in (self.data, self.readme):
                self.files[path] = expected[path].replace("48.0", "41.0")
                with self.subTest(file=path.name), self.assertRaises(SystemExit) as error:
                    board.main()
                self.assertNotEqual(error.exception.code, 0)
                self.files[path] = expected[path]
        self.write.assert_not_called()


if __name__ == "__main__":
    unittest.main()
