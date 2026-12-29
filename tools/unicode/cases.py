#!/usr/bin/env python3
"""Writes the cases of tests/std/unicode.fn from the test files of the Unicode Character Database.

usage: cases.py FOLDER [SHARE]

The folder holds GraphemeBreakTest.txt, WordBreakTest.txt, LineBreakTest.txt, BidiTest.txt and
BidiCharacterTest.txt of the version that std.unicode names. One case of every SHARE is written for
lines and directions, and all of them for 1.
"""
import pathlib
import sys

BIDI = {"L": 0x61, "R": 0x5D0, "AL": 0x627, "EN": 0x30, "ES": 0x2B, "ET": 0x23, "AN": 0x660, "CS": 0x2C,
        "NSM": 0x300, "BN": 0xAD, "B": 0x2029, "S": 0x9, "WS": 0x20, "ON": 0x21, "LRE": 0x202A,
        "LRO": 0x202D, "RLE": 0x202B, "RLO": 0x202E, "PDF": 0x202C, "LRI": 0x2066, "RLI": 0x2067,
        "FSI": 0x2068, "PDI": 0x2069}


def lines(path):
    for line in path.read_text(encoding="utf-8").splitlines():
        line = line.split("#")[0].strip()
        if line:
            yield line


def breaks(path, kind, share):
    for at, line in enumerate(lines(path)):
        parts = line.split()
        if at % share == 0 and "D800" not in parts:
            text = "".join({"÷": "/", "×": "."}.get(part, part.lower()) for part in parts[1:-1])
            yield "%s %s" % (kind, text)


def directions(folder, share):
    count = 0
    levels = order = ""
    for line in lines(folder / "BidiTest.txt"):
        if line.startswith("@Levels:"):
            levels = line.split(":")[1].split()
        elif line.startswith("@Reorder:"):
            order = line.split(":")[1].split()
        elif not line.startswith("@"):
            kinds, bases = line.split(";")
            for bit, base in ((1, "2"), (2, "0"), (4, "1")):
                if int(bases, 16) & bit:
                    count += 1
                    if count % share == 0:
                        codes = ".".join("%x" % BIDI[kind] for kind in kinds.split())
                        yield "way %s %s %s %s" % (codes, base, ".".join(levels), ".".join(order) or "-")
    for line in lines(folder / "BidiCharacterTest.txt"):
        count += 1
        if count % share == 0:
            codes, base, _, levels, order = line.split(";")
            yield "way %s %s %s %s" % (codes.lower().replace(" ", "."), base, levels.replace(" ", "."),
                                       order.strip().replace(" ", ".") or "-")


def main():
    folder = pathlib.Path(sys.argv[1])
    share = int(sys.argv[2]) if len(sys.argv) > 2 else 100
    cases = list(breaks(folder / "GraphemeBreakTest.txt", "cluster", 1))
    cases += breaks(folder / "WordBreakTest.txt", "word", 1)
    cases += breaks(folder / "LineBreakTest.txt", "line", max(1, share // 10))
    cases += directions(folder, share)
    target = pathlib.Path(__file__).resolve().parents[2] / "tests/std/unicode/cases.txt"
    target.write_text("\n".join(cases) + "\n")
    print("%d cases" % len(cases))


main()
