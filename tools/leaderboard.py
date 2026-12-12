#!/usr/bin/env python3
"""Validate run evidence and update the GitHub table and standalone page data."""
import argparse
from datetime import date
import json
from pathlib import Path
import re
from statistics import median

ROOT = Path(__file__).resolve().parents[1]
BENCH = ROOT / "docs/benchmark"
START = "<!-- BEGIN RIDE RESULTS -->"
END = "<!-- END RIDE RESULTS -->"


def require(ok, message):
    if not ok:
        raise ValueError(message)


def label(value):
    require(isinstance(value, str) and re.fullmatch(r"[\w .()+:/@-]{1,80}", value),
            "Invalid public label")
    return value


def summarize(data, key):
    require(re.fullmatch(r"[a-z0-9][a-z0-9-]*", key), "Use a lowercase result ID")
    require(set(data) == {"model", "harness", "date", "source", "protocol", "snapshot",
                          "harness_version", "visual_review", "controls_review", "samples",
                          "full_sha256", "elf_sha256", "merged_bytes", "app_bytes"},
            "Unexpected or missing run fields")
    for field in ("model", "harness"):
        label(data[field])
    for field in ("snapshot", "harness_version"):
        if data[field] is not None:
            label(data[field])
    require(data["protocol"] in ("baseline", "v1"), "Unknown protocol")
    if data["protocol"] == "v1":
        require(data["harness_version"] and data["snapshot"], "Record exact versions for v1")
    require(all(data[k] in ("pending", "pass", "fail") for k in ("visual_review", "controls_review")),
            "Invalid inspection state")
    require(date.fromisoformat(data["date"]).isoformat() == data["date"], "Use YYYY-MM-DD")
    require(re.fullmatch(r"https://github\.com/[\w.-]+/[\w.-]+/(tree|commit)/[0-9a-f]{40}", data["source"]),
            "Link a pinned GitHub source revision")
    for field in ("full_sha256", "elf_sha256"):
        require(re.fullmatch("[a-f0-9]{64}", data[field]), "Invalid SHA256")
    app, full = data["app_bytes"], data["merged_bytes"]
    require(type(app) is int and type(full) is int and 0 < app and app + 65536 <= full <= 8388608,
            "Implausible firmware sizes")

    samples = data["samples"]
    require(len(samples) == 3, "Expected the first three samples")
    prev = 0
    for i, s in enumerate(samples, 1):
        require(set(s) == {"at_ms", "fps", "late", "min_heap_bytes", "largest_block_bytes"},
                "Unexpected sample fields")
        require(all(type(s[k]) is int and s[k] >= 0 for k in s if k != "fps"), "Invalid counters")
        require(type(s["fps"]) in (float, int) and 0 < s["fps"] <= 1000, "Invalid FPS")
        require(abs(s["at_ms"] - 10000*i) <= 1000 and abs(s["at_ms"] - prev - 10000) <= 1000,
                "Expected boot-relative 10 s samples")
        prev = s["at_ms"]
    rates = [s["fps"] for s in samples]
    return dict(data, id=key, fps=median(rates), low=min(rates), high=max(rates),
                heap=min(s["min_heap_bytes"] for s in samples),
                late=sum(s["late"] for s in samples))


def ranked(rows):
    require(len({r["id"] for r in rows}) == len(rows), "Duplicate run ID")
    seen = set()
    for row in rows:
        require(row["full_sha256"] not in seen, "Firmware is already represented")
        seen.add(row["full_sha256"])
    return sorted(rows, key=lambda r: (-r["fps"], r["id"]))


def table(rows, pending):
    lines = ["| 序位 | 模型 | Harness | 中位 FPS ↓ | FPS 范围 | 最小可用堆 | 合并固件 | 证据 |",
             "| ---: | --- | --- | ---: | ---: | ---: | ---: | --- |"]
    for i, row in enumerate(rows):
        if not i or row["fps"] != rows[i - 1]["fps"]:
            rank = i + 1
        key = row["id"]
        stage = "基线" if row["protocol"] == "baseline" else "v1"
        lines.append(f'| {rank} | {row["model"]} | {row["harness"]} · {stage} | **{row["fps"]:.1f}** '
                     f'| {row["low"]:.1f}–{row["high"]:.1f} | {row["heap"]/1024:.1f} KiB '
                     f'| {row["merged_bytes"]/1024:.1f} KiB | [动画](assets/images/pelican/{key}.gif) · '
                     f'[源码]({row["source"]}) · [样本](docs/benchmark/results/{key}.json) |')
    if pending:
        lines.extend(["", "待测 Harness 为 " + "、".join(pending) + "。具体模型与版本在开跑时登记，待测项不参与排序。"])
    return "\n".join(lines)


def generate():
    rows = []
    for path in sorted((BENCH / "results").glob("*.json")):
        row = summarize(json.loads(path.read_text(encoding="utf-8")), path.stem)
        for ext in ("png", "gif"):
            art = ROOT / "assets/images/pelican" / (path.stem + "." + ext)
            require(art.is_file() and not art.is_symlink(), f"Missing preview {art.name}")
        rows.append(row)
    require(rows, "Missing baseline")
    rows = ranked(rows)
    pending = [label(x) for x in json.loads((BENCH / "pending.json").read_text(encoding="utf-8"))]
    require(not set(pending).intersection(r["harness"] for r in rows), "Remove measured harness from pending list")
    readme = ROOT / "README.md"
    text = readme.read_text(encoding="utf-8")
    require(text.count(START) == text.count(END) == 1, "Missing README markers")
    updated = text.split(START)[0] + START + "\n\n" + table(rows, pending) + "\n\n" + END + text.split(END)[1]
    payload = json.dumps(dict(rows=rows, pending=pending), indent=2, ensure_ascii=False, allow_nan=False)
    return {readme: updated, BENCH / "data.js": "// Generated by tools/leaderboard.py\nconst board = " + payload + ";\n"}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--check", action="store_true")
    args = parser.parse_args()
    try:
        for path, text in generate().items():
            if args.check:
                require(path.exists() and path.read_text(encoding="utf-8") == text,
                        f"{path.name} is stale. Run python3 tools/leaderboard.py")
            else:
                path.write_text(text, encoding="utf-8")
    except (ValueError, KeyError, TypeError, OSError) as err:
        parser.error(str(err))
    print("Leaderboard: PASS")


if __name__ == "__main__":
    main()
