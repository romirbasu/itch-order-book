#!/usr/bin/env python3
"""Plot live orders across all books through the trading day, from day_audit's activity.csv.

Writes a self-contained SVG (no plotting library needed; GitHub renders it in the README).

    python tools/plot_activity.py <activity.csv> <out.svg> [--mark HH:MM=label ...]
"""
import argparse
import csv

W, H = 900, 360
L, R, T, B = 70, 20, 40, 50  # margins


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("activity_csv")
    ap.add_argument("out_svg")
    ap.add_argument("--title", default="Live orders on Nasdaq through the day")
    ap.add_argument("--mark", action="append", default=[], help="HH:MM=label, e.g. 14:00=FOMC")
    args = ap.parse_args()

    pts = []
    with open(args.activity_csv, newline="") as f:
        for r in csv.DictReader(f):
            pts.append((int(r["ts"]) / 3.6e12, int(r["live_orders"]) / 1e6))  # hours, millions
    if not pts:
        raise SystemExit("no rows")

    x0, x1 = 4.0, 20.0
    y1 = max(y for _, y in pts) * 1.1
    sx = lambda h: L + (h - x0) / (x1 - x0) * (W - L - R)
    sy = lambda v: H - B - v / y1 * (H - T - B)

    out = [f'<svg xmlns="http://www.w3.org/2000/svg" width="{W}" height="{H}" '
           f'viewBox="0 0 {W} {H}" font-family="Helvetica, Arial, sans-serif" font-size="12">',
           f'<rect width="{W}" height="{H}" fill="white"/>',
           f'<text x="{L}" y="24" font-size="15" font-weight="bold">{args.title}</text>']
    # regular session shading
    out.append(f'<rect x="{sx(9.5):.1f}" y="{T}" width="{sx(16) - sx(9.5):.1f}" '
               f'height="{H - T - B}" fill="#f2f5fa"/>')
    # grid and axes
    step = 0.5 if y1 <= 3 else 1.0
    v = 0.0
    while v <= y1:
        y = sy(v)
        out.append(f'<line x1="{L}" y1="{y:.1f}" x2="{W - R}" y2="{y:.1f}" stroke="#e3e3e3"/>')
        out.append(f'<text x="{L - 8}" y="{y + 4:.1f}" text-anchor="end">{v:.1f}M</text>')
        v += step
    for h in range(4, 21, 2):
        x = sx(h)
        out.append(f'<line x1="{x:.1f}" y1="{H - B}" x2="{x:.1f}" y2="{H - B + 5}" stroke="#555"/>')
        out.append(f'<text x="{x:.1f}" y="{H - B + 18}" text-anchor="middle">{h:02d}:00</text>')
    out.append(f'<line x1="{L}" y1="{H - B}" x2="{W - R}" y2="{H - B}" stroke="#555"/>')
    out.append(f'<text x="{(L + W - R) / 2}" y="{H - 10}" text-anchor="middle" fill="#555">'
               f'ITCH timestamp (US Eastern). Shaded: regular session 09:30-16:00</text>')
    # marks
    for mk in args.mark:
        hhmm, label = mk.split("=", 1)
        hh, mm = hhmm.split(":")
        x = sx(int(hh) + int(mm) / 60)
        out.append(f'<line x1="{x:.1f}" y1="{T}" x2="{x:.1f}" y2="{H - B}" stroke="#c0392b" '
                   f'stroke-dasharray="4,3"/>')
        out.append(f'<text x="{x + 4:.1f}" y="{T + 12}" fill="#c0392b">{label}</text>')
    # series
    path = " ".join(f"{'M' if i == 0 else 'L'}{sx(h):.1f},{sy(v):.1f}" for i, (h, v) in enumerate(pts))
    out.append(f'<path d="{path}" fill="none" stroke="#1f5fa8" stroke-width="1.8"/>')
    out.append("</svg>")
    with open(args.out_svg, "w", newline="\n") as f:
        f.write("\n".join(out) + "\n")
    print(f"wrote {args.out_svg} ({len(pts)} points, peak {max(v for _, v in pts):.2f}M)")


if __name__ == "__main__":
    main()
