#!/usr/bin/env python3
"""Independent reference order book for Nasdaq TotalView-ITCH 5.0.

Shares no code with the C++ implementation: its own parser, written from the spec (section 4
message layouts), and the simplest possible book (dicts of price -> [shares, orders]). It is
slow on purpose and easy to read, so it can be trusted as an oracle.

It replays the whole file, tracks only the chosen symbols, and writes the top 5 levels of
each side after every N messages and once at the end, in exactly the CSV format that
apps/day_audit writes. tools/compare_snapshots.py then diffs the two files.

    python tools/reference_book.py <itch-file> <out.csv> [--every N] [--symbols A,B,...]
"""
import argparse
import mmap
import struct
import sys
import time

# Field layouts after the 11-byte common header (type, locate, tracking number, timestamp).
ADD = struct.Struct(">QcI8sI")      # A, F: order ref, side, shares, stock, price
EXEC = struct.Struct(">QI")         # E, C: order ref, executed shares
CANCEL = struct.Struct(">QI")       # X: order ref, cancelled shares
DELETE = struct.Struct(">Q")        # D: order ref
REPLACE = struct.Struct(">QQII")    # U: original ref, new ref, shares, price

A, F, E, C, X, D, U, R = (ord(c) for c in "AFECXDUR")


class Book:
    def __init__(self):
        self.bids = {}  # price -> [shares, orders]
        self.asks = {}

    def side(self, is_buy):
        return self.bids if is_buy else self.asks


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("itch_file")
    ap.add_argument("out_csv")
    ap.add_argument("--every", type=int, default=25_000_000)
    ap.add_argument("--symbols", default="AAPL,MSFT,AMZN,GOOGL,FB,TSLA,NVDA,SPY,QQQ,IWM")
    args = ap.parse_args()

    symbols = [s for s in args.symbols.split(",") if s]
    wanted = {s.encode().ljust(8): s for s in symbols}
    locate_of = {}                # symbol -> locate
    tracked = bytearray(65536)    # locate -> 1 if tracked
    books = {}                    # locate -> Book
    orders = {}                   # order ref -> [locate, is_buy, price, shares]
    unknown = 0

    def add(loc, ref, is_buy, price, shares):
        orders[ref] = [loc, is_buy, price, shares]
        levels = books[loc].side(is_buy)
        lvl = levels.get(price)
        if lvl is None:
            levels[price] = [shares, 1]
        else:
            lvl[0] += shares
            lvl[1] += 1

    def reduce(ref, shares):
        """Take `shares` off an order; remove it if nothing is left. False if ref unknown."""
        o = orders.get(ref)
        if o is None:
            return False
        loc, is_buy, price, left = o
        levels = books[loc].side(is_buy)
        lvl = levels[price]
        take = min(shares, left)
        lvl[0] -= take
        o[3] = left - take
        if o[3] == 0:
            del orders[ref]
            lvl[1] -= 1
            if lvl[1] == 0:
                del levels[price]
        return True

    out = open(args.out_csv, "w", newline="\n")
    out.write("msg_count,ts,symbol,side,level,price,qty,orders\n")

    def snapshot(n, ts):
        for sym in symbols:
            loc = locate_of.get(sym)
            if loc is None or loc not in books:
                continue
            b = books[loc]
            for side_char, levels, rev in (("B", b.bids, True), ("S", b.asks, False)):
                for i, price in enumerate(sorted(levels, reverse=rev)[:5]):
                    shares, count = levels[price]
                    out.write(f"{n},{ts},{sym},{side_char},{i},{price},{shares},{count}\n")

    t0 = time.perf_counter()
    with open(args.itch_file, "rb") as f, mmap.mmap(f.fileno(), 0, access=mmap.ACCESS_READ) as buf:
        size = len(buf)
        pos = 0
        n = 0
        countdown = args.every
        last = 0  # start of the last message, for its timestamp
        while pos + 2 <= size:
            length = (buf[pos] << 8) | buf[pos + 1]
            m = pos + 2
            if m + length > size:
                break
            pos = m + length
            last = m
            n += 1
            t = buf[m]
            loc = (buf[m + 1] << 8) | buf[m + 2]
            if t == R:
                sym = buf[m + 11:m + 19]
                if sym in wanted:
                    locate_of[wanted[sym]] = loc
                    tracked[loc] = 1
                    books.setdefault(loc, Book())
            elif tracked[loc]:
                if t == A or t == F:
                    ref, side, shares, _stock, price = ADD.unpack_from(buf, m + 11)
                    add(loc, ref, side == b"B", price, shares)
                elif t == E or t == C:
                    ref, shares = EXEC.unpack_from(buf, m + 11)
                    unknown += not reduce(ref, shares)
                elif t == X:
                    ref, shares = CANCEL.unpack_from(buf, m + 11)
                    unknown += not reduce(ref, shares)
                elif t == D:
                    (ref,) = DELETE.unpack_from(buf, m + 11)
                    o = orders.get(ref)
                    if o is None:
                        unknown += 1
                    else:
                        reduce(ref, o[3])
                elif t == U:
                    old, new, shares, price = REPLACE.unpack_from(buf, m + 11)
                    o = orders.get(old)
                    if o is None:
                        unknown += 1
                    else:
                        is_buy = o[1]
                        reduce(old, o[3])
                        add(loc, new, is_buy, price, shares)
            countdown -= 1
            if countdown == 0:
                countdown = args.every
                snapshot(n, int.from_bytes(buf[m + 5:m + 11], "big"))
                print(f"  {n / 1e6:6.0f}M messages, {time.perf_counter() - t0:7.1f} s",
                      file=sys.stderr, flush=True)
        if n % args.every != 0:
            snapshot(n, int.from_bytes(buf[last + 5:last + 11], "big"))

    out.close()
    secs = time.perf_counter() - t0
    print(f"messages {n} in {secs:.1f} s ({n / secs / 1e6:.2f} M msg/s)")
    print(f"tracked symbols {len(locate_of)} of {len(symbols)}, live tracked orders {len(orders)}, "
          f"unknown order refs {unknown}")


if __name__ == "__main__":
    main()
