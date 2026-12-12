#!/usr/bin/env python3
"""Extract three boot-relative frame reports without sharing a device log.

First run tools/archive_firmware.py verify on the original archive. This tool
matches the serial ELF prefix to the manifest. It does not reread the binaries.
"""

import argparse
import json
from pathlib import Path
import re

PROJECT = "FoloToy-AI-Passport"
FLASH_BYTES = 8 * 1024 * 1024
SHA = re.compile(r"[0-9a-f]{64}")
ANSI = re.compile(r"\x1b\[[0-9;]*m")
BOOT_ELF = re.compile(r"\bapp_init:\s+ELF file SHA256:\s*([0-9a-fA-F]{8,64})(?:\.\.\.)?$")
FAILURE = re.compile(
    r"Guru Meditation|panic(?:'ed)?\b|abort\(|assert failed|backtrace:|brownout|"
    r"watchdog (?:got triggered|timeout)|WDT.*RESET|\breboot(?:ing)?\b|pelican:\s+LCD stopped",
    re.IGNORECASE,
)
REPORT = re.compile(
    r"\bI\s+\(([0-9]+)\)\s+pelican:\s+([0-9]+\.[0-9]) fps, ([0-9]+) late, "
    r"min heap ([0-9]+) B, largest block ([0-9]+) B$"
)


class InvalidEvidence(ValueError):
    """Only fixed messages may cross the privacy boundary to stderr."""


def unique_keys(pairs):
    result = {}
    for key, value in pairs:
        if key in result:
            raise InvalidEvidence("Duplicate manifest key.")
        result[key] = value
    return result


def firmware(manifest):
    desc = manifest["app_descriptor"]
    if (manifest["schema_version"] != 1 or manifest["target"] != "esp32c3"
            or manifest["flash_size_bytes"] != FLASH_BYTES
            or desc["idf_version"] != "v5.5.3" or desc["project_name"] != PROJECT):
        raise InvalidEvidence("Expected an ESP32-C3 8 MB AI Passport build with ESP-IDF v5.5.3.")

    files = manifest["files"]
    full = files[PROJECT + "-full.bin"]
    app = files[PROJECT + ".bin"]
    elf = files[PROJECT + ".elf"]
    if (not all(SHA.fullmatch(item["sha256"]) for item in (full, app, elf))
            or full["sha256"] != manifest["full_bin_sha256"]
            or elf["sha256"] != manifest["app_elf_sha256"]
            or elf["sha256"] != desc["embedded_elf_sha256"]):
        raise InvalidEvidence("Invalid or inconsistent firmware and ELF hashes.")

    offset = manifest["image_offsets"][PROJECT + ".bin"]
    if (not all(type(n) is int and n > 0 for n in (offset, app["size"], full["size"]))
            or offset + app["size"] > full["size"] or full["size"] > FLASH_BYTES):
        raise InvalidEvidence("Invalid firmware sizes or application offset.")
    return {"full_sha256": full["sha256"], "elf_sha256": elf["sha256"],
            "merged_bytes": full["size"], "app_bytes": app["size"]}


def samples(lines, elf_sha256):
    result = []
    reset_seen = elf_seen = False
    for raw in lines:
        line = ANSI.sub("", raw).strip()
        if FAILURE.search(line):
            raise InvalidEvidence("Crash or restart in capture. Record a clean boot.")
        if re.search(r"\brst:0x[0-9a-f]+", line, re.IGNORECASE):
            if reset_seen or elf_seen:
                raise InvalidEvidence("Multiple boots in capture.")
            reset_seen = True
        if elf_seen and ("ESP-ROM:" in line or "2nd stage bootloader" in line):
            raise InvalidEvidence("Multiple boots in capture.")
        if "app_init: ESP-IDF:" in line and line.split()[-1] != "v5.5.3":
            raise InvalidEvidence("Boot ESP-IDF version differs from the manifest.")
        if "ELF file SHA256:" in line:
            match = BOOT_ELF.search(line)
            if elf_seen or not match or not elf_sha256.startswith(match[1].lower()):
                raise InvalidEvidence("Missing, repeated or mismatched boot ELF identity.")
            elf_seen = True
        # Continue checking for restarts after the third sample. Never select
        # a faster interval later in the run or omit a malformed first report.
        if len(result) == 3 or "pelican:" not in line or "fps" not in line:
            continue
        match = REPORT.search(line)
        if not elf_seen or not match:
            raise InvalidEvidence("Expected an ELF boot line followed by complete pelican reports.")
        at_ms, fps, late, heap, largest = match.groups()
        at_ms = int(at_ms)
        previous = result[-1]["at_ms"] if result else 0
        if (abs(at_ms - (len(result) + 1) * 10000) > 1000
                or abs(at_ms - previous - 10000) > 1000):
            raise InvalidEvidence("Expected consecutive frame reports at 10, 20 and 30 seconds.")
        # A 1 kHz scheduler and at least one tick per frame bound this counter.
        if not 0 < float(fps) <= 1000:
            raise InvalidEvidence("Invalid frame rate.")
        result.append({"at_ms": at_ms, "fps": float(fps), "late": int(late),
                       "min_heap_bytes": int(heap), "largest_block_bytes": int(largest)})
    if len(result) != 3:
        raise InvalidEvidence("Capture the boot and three complete frame reports.")
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("log", type=Path, help="local serial capture starting at boot")
    parser.add_argument("manifest", type=Path, help="verified firmware archive manifest.json")
    args = parser.parse_args()
    try:
        metadata = json.loads(args.manifest.read_text(encoding="utf-8"), object_pairs_hook=unique_keys)
        evidence = firmware(metadata)
        with args.log.open(encoding="utf-8", errors="replace") as lines:
            evidence["samples"] = samples(lines, evidence["elf_sha256"])
    except InvalidEvidence as error:
        parser.error(str(error))
    except (OSError, ValueError, KeyError, TypeError, RecursionError):
        parser.error("Unreadable input or malformed archive manifest or log.")
    print(json.dumps(evidence, indent=2))


if __name__ == "__main__":
    main()
