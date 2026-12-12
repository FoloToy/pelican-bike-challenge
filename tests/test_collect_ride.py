#!/usr/bin/env python3
"""Synthetic local evidence. Never check an actual serial log into source."""

import contextlib
import io
import json
from pathlib import Path
import sys
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import collect_ride as ride  # noqa: E402


BOOT = "rst:0x15 (USB_UART_CHIP_RESET)\nI (102) app_init: ELF file SHA256:  abcdefabc...\n"


def report(ms, fps="43.2"):
    return (f"\x1b[0;32mI ({ms}) pelican: {fps} fps, 120 late, min heap 270000 B, "
            "largest block 145000 B\x1b[0m\n")


LOG = BOOT + report(10279) + report(20292) + report(30282)


def manifest():
    elf = "abcdef" * 10 + "abcd"
    return {
        "schema_version": 1, "target": "esp32c3", "flash_size_bytes": 8388608,
        "full_bin_sha256": "1" * 64, "app_elf_sha256": elf,
        "app_descriptor": {
            "embedded_elf_sha256": elf, "project_name": ride.PROJECT,
            "idf_version": "v5.5.3", "version": "local-private-marker",
        },
        "image_offsets": {ride.PROJECT + ".bin": 65536},
        "files": {
            ride.PROJECT + "-full.bin": {"size": 430720, "sha256": "1" * 64},
            ride.PROJECT + ".bin": {"size": 365184, "sha256": "2" * 64},
            ride.PROJECT + ".elf": {"size": 1000000, "sha256": elf},
        },
    }


class CollectRideTest(unittest.TestCase):
    def test_cli_returns_only_public_metrics(self):
        capture = "private-marker\n" + LOG + report(40300, "50.0")
        output = io.StringIO()
        with patch.object(sys, "argv", ["collect_ride.py", "log", "manifest"]), \
                patch.object(Path, "read_text", return_value=json.dumps(manifest())), \
                patch.object(Path, "open", return_value=io.StringIO(capture)), \
                contextlib.redirect_stdout(output):
            ride.main()
        data = json.loads(output.getvalue())
        self.assertEqual(set(data), {"full_sha256", "elf_sha256", "app_bytes", "merged_bytes", "samples"})
        self.assertNotIn("private-marker", output.getvalue())
        self.assertEqual(data["samples"], [
            {"at_ms": at_ms, "fps": 43.2, "late": 120,
             "min_heap_bytes": 270000, "largest_block_bytes": 145000}
            for at_ms in (10279, 20292, 30282)
        ])

    def test_reject_mismatched_or_bad_metadata(self):
        for key, value in (("target", "esp32s3"), ("app_elf_sha256", "b" * 64),
                           ("full_bin_sha256", "x" * 64), ("flash_size_bytes", 123)):
            with self.subTest(key=key), self.assertRaises(ride.InvalidEvidence):
                ride.firmware({**manifest(), key: value})
        for key, value in (("idf_version", "v5.5.2"), ("embedded_elf_sha256", "d" * 64)):
            fixture = manifest()
            fixture["app_descriptor"][key] = value
            with self.assertRaises(ride.InvalidEvidence):
                ride.firmware(fixture)
        for size in (0, -1, True, 430721):
            fixture = manifest()
            fixture["files"][ride.PROJECT + ".bin"]["size"] = size
            with self.assertRaises(ride.InvalidEvidence):
                ride.firmware(fixture)
        with self.assertRaises(ride.InvalidEvidence):
            json.loads('{"target":1,"target":2}', object_pairs_hook=ride.unique_keys)

    def test_reject_spliced_or_incomplete_sessions(self):
        for capture in (
            LOG.replace(BOOT, ""), LOG.replace("abcdefabc", "a"),
            LOG.replace("abcdefabc", "000000000"), LOG + BOOT,
            LOG + "ESP-ROM:esp32c3", LOG + "I (31582) app_init: ESP-IDF: v5.4.1",
            LOG + "Guru Meditation Error", LOG + "Rebooting...",
            LOG + "Task watchdog got triggered", LOG + "rst:0x15",
            LOG.replace("20292", "40292"), LOG.replace("20292", "19001"),
            LOG.replace(report(30282), ""), LOG.replace("43.2", "0.0"),
            LOG.replace("120 late", "bad late", 1) + report(40300),
        ):
            with self.subTest(capture=capture), self.assertRaises(ride.InvalidEvidence):
                ride.samples(capture.splitlines(), manifest()["app_elf_sha256"])

    def test_error_does_not_echo_private_content(self):
        output, errors = io.StringIO(), io.StringIO()
        with patch.object(sys, "argv", ["collect_ride.py", "private-marker", "manifest"]), \
                patch.object(Path, "read_text", side_effect=OSError("private-marker")), \
                contextlib.redirect_stdout(output), contextlib.redirect_stderr(errors), \
                self.assertRaises(SystemExit) as error:
            ride.main()
        self.assertNotEqual(error.exception.code, 0)
        self.assertFalse(output.getvalue())
        self.assertNotIn("private-marker", errors.getvalue())


if __name__ == "__main__":
    unittest.main()
