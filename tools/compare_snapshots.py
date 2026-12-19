#!/usr/bin/env python3
"""Diff two book-snapshot CSVs (apps/day_audit vs tools/reference_book.py).

    python tools/compare_snapshots.py snapshots_cpp.csv snapshots_py.csv

Exits 0 only if every row matches. Prints a per-symbol summary and the first mismatches.
"""
import csv
import sys
from collections import Counter


def load(path):
    with open(path, newline="") as f:
        return {
            (r["msg_count"], r["symbol"], r["side"], r["level"]): (r["ts"], r["price"], r["qty"], r["orders"])
            for r in csv.DictReader(f)
        }


def main():
    a_path, b_path = sys.argv[1], sys.argv[2]
    a, b = load(a_path), load(b_path)
    keys = sorted(set(a) | set(b), key=lambda k: (int(k[0]), k[1], k[2], int(k[3])))
    rows = Counter()
    bad = Counter()
    shown = 0
    for k in keys:
        rows[k[1]] += 1
        if a.get(k) != b.get(k):
            bad[k[1]] += 1
            if shown < 10:
                print(f"MISMATCH {k}: {a_path}={a.get(k)} {b_path}={b.get(k)}")
                shown += 1
    snapshots = len({k[0] for k in keys})
    print(f"{snapshots} snapshots, {len(keys)} level rows compared (top 5 levels per side)")
    for sym in sorted(rows):
        print(f"  {sym:6} {rows[sym]:6} rows  {'OK' if bad[sym] == 0 else f'{bad[sym]} MISMATCHES'}")
    total_bad = sum(bad.values())
    print("ALL MATCH" if total_bad == 0 else f"{total_bad} mismatching rows")
    return 0 if total_bad == 0 else 1


if __name__ == "__main__":
    sys.exit(main())
