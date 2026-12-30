#!/usr/bin/env python3
"""Writes std/unicode/properties.fn from the files of the Unicode Character Database.

usage: generate.py FOLDER

The folder holds LineBreak.txt, EastAsianWidth.txt, BidiBrackets.txt, DerivedBidiClass.txt,
DerivedGeneralCategory.txt, DerivedCoreProperties.txt, GraphemeBreakProperty.txt,
WordBreakProperty.txt and emoji-data.txt of the version that std.unicode names.
"""
import pathlib
import re
import sys

COUNT = 0x110000
LINE = ("AK AL AP AS B2 BA BB BK CB CL CM CP CR EB EM EX GL H2 H3 HH HL HY ID IN IS JL JT JV LF NL NS "
        "NU OP PO PR QU RI SP SY VF VI WJ ZW ZWJ").split()
LINE_FLAGS = ["Wide", "Initial", "Final", "Pictures", "Circle"]
CLUSTER = ["Control", "CR", "LF", "Extend", "ZWJ", "Regional_Indicator", "Prepend", "SpacingMark",
           "L", "V", "T", "LV", "LVT", "Picture", "Consonant", "Linker", "Joiner"]
WORD = ["CR", "LF", "Newline", "Extend", "ZWJ", "Format", "Regional_Indicator", "Katakana",
        "Hebrew_Letter", "ALetter", "Single_Quote", "Double_Quote", "MidNumLet", "MidLetter",
        "MidNum", "Numeric", "ExtendNumLet", "WSegSpace"]
BIDI = "L R AL EN ES ET AN CS NSM BN B S WS ON LRE LRO RLE RLO PDF LRI RLI FSI PDI".split()
LONG = {"Left_To_Right": "L", "Right_To_Left": "R", "Arabic_Letter": "AL", "European_Terminator": "ET"}


def rows(path):
    for line in path.read_text(encoding="utf-8").splitlines():
        missing = re.match(r"# @missing: (\S+)\.\.(\S+?); (.*)", line)
        fields = missing.groups() if missing else None
        if fields:
            yield int(fields[0], 16), int(fields[1], 16), [f.strip() for f in fields[2].split(";")]
            continue
        parts = [part.strip() for part in line.split("#")[0].split(";")]
        if len(parts) > 1:
            first, _, last = parts[0].partition("..")
            yield int(first, 16), int(last or first, 16), parts[1:]


def read(path, default, wanted=None):
    values = [default] * COUNT
    for first, last, fields in rows(path):
        if wanted is None:
            if len(fields) != 1:
                continue
            value = fields[0]
        elif fields[0] != wanted or first == 0 and last == COUNT - 1:
            continue
        else:
            value = fields[-1]
        values[first:last + 1] = [value] * (last + 1 - first)
    return values


def line_bits(kind, category, width, picture, code):
    wide = width in "FWH"
    if kind == "SA":
        kind = "CM" if category in ("Mn", "Mc") else "AL"
    kind = {"AI": "AL", "SG": "AL", "XX": "AL", "CJ": "NS"}.get(kind, kind)
    flags = {"Wide": wide, "Initial": category == "Pi", "Final": category == "Pf",
             "Pictures": picture and category == "Cn", "Circle": code == 0x25CC}
    bits = 1 << LINE.index(kind)
    for index, name in enumerate(LINE_FLAGS):
        if flags[name]:
            bits |= 1 << (len(LINE) + index)
    return bits


def text_bits(cluster, picture, conjunct, word, direction):
    bits = 0
    if cluster != "Other":
        bits |= 1 << CLUSTER.index(cluster)
    if picture:
        bits |= 1 << CLUSTER.index("Picture")
    if conjunct:
        bits |= 1 << CLUSTER.index({"Extend": "Joiner"}.get(conjunct, conjunct))
    if word != "Other":
        bits |= 1 << (20 + WORD.index(word))
    return bits | 1 << (40 + BIDI.index(LONG.get(direction, direction)))


def digits(value, count):
    """A number with digits of six bits, from 0 to o in ASCII."""
    return "".join(chr(48 + (value >> 6 * at & 63)) for at in reversed(range(count)))


def quoted(text, width=88):
    lines = [text[at:at + width].replace("\\", "\\\\") for at in range(0, len(text), width)]
    return " +\n        ".join('"%s"' % line for line in lines)


def packed(line, text):
    """The two numbers of a kind with six digits. A digit of 63 says that there is no such property."""
    def place(bits, first, count):
        found = [at for at in range(count) if bits >> first + at & 1]
        assert len(found) < 2
        return found[0] if found else 63
    cluster = CLUSTER.index("Picture")
    return "".join(digits(value, 1) for value in (
        place(line, 0, len(LINE)), line >> len(LINE), place(text, 0, cluster), text >> cluster & 15,
        place(text, 20, len(WORD)), place(text, 40, len(BIDI))))


def name(prefix, value):
    return prefix + value.replace("_", "")


def source(kinds, codes, pairs):
    """The text of std/unicode/properties.fn."""
    # Equal blocks are written once, on three levels. All the numbers have two digits.
    levels, numbers = [], codes
    for size in (4, 8, 64):
        known, following = {}, []
        for at in range(0, len(numbers), size):
            following.append(known.setdefault(tuple(numbers[at:at + size]), len(known)))
        assert len(known) <= 4096
        levels.append([value for block in known for value in block])
        numbers = following
    levels.append(numbers)
    assert len(kinds) <= 4096
    blocks, middle, groups, top = ["".join(digits(value, 2) for value in level) for level in levels]

    out = ["package std.unicode", "",
           "// Made by tools/unicode/generate.py from the Unicode Character Database 17.0."]
    for prefix, names, first in (("line", LINE + LINE_FLAGS, 0), ("cluster", CLUSTER, 0),
                                 ("word", WORD, 20), ("way", BIDI, 40)):
        out.append("")
        for index, value in enumerate(names):
            out.append("fn %s() u64 { %d }" % (name(prefix, value), 1 << (first + index)))
    out += ["", "// The tables hold numbers with digits of six bits, from 0 to o in ASCII.",
            "", "// The kinds of character that differ, with six digits each: the bit of its line breaking and those",
            "// that follow it, the bit of its clusters and those that follow it, the bit of its words and the",
            "// one of its direction. 63 stands for none.",
            "fn propertyKinds() String {", "    " + quoted("".join(packed(*key) for key in kinds)), "}",
            "", "// The group of every 2048 code points, with two digits each.",
            "fn propertyTop() String {", "    " + quoted(top), "}",
            "", "// The line of blocks of every 32 code points of a group, with two digits each.",
            "fn propertyGroups() String {", "    " + quoted(groups), "}",
            "", "// The block of every 4 code points of a line, with two digits each.",
            "fn propertyMiddle() String {", "    " + quoted(middle), "}",
            "", "// The kind of every code point of a block, with two digits each.",
            "fn propertyBlocks() String {", "    " + quoted(blocks), "}"]
    # Two pairs of angle brackets are the same characters.
    same = {0x2329: 0x3008, 0x232A: 0x3009}
    out += ["", "// The brackets, in rising order, with three digits for each one, three for the opening one of its",
            "// pair, and 0 or 1 for one that opens or closes.",
            "fn bracketPairs() String {",
            "    " + quoted("".join(
                digits(code, 3) + digits(same.get(code if kind == "o" else other, code if kind == "o" else other), 3) +
                digits(int(kind == "c"), 1) for code, other, kind in pairs), 84), "}"]
    return "\n".join(out) + "\n"


def main():
    folder = pathlib.Path(sys.argv[1])
    line = read(folder / "LineBreak.txt", "XX")
    width = read(folder / "EastAsianWidth.txt", "N")
    category = read(folder / "DerivedGeneralCategory.txt", "Cn")
    cluster = read(folder / "GraphemeBreakProperty.txt", "Other")
    word = read(folder / "WordBreakProperty.txt", "Other")
    direction = read(folder / "DerivedBidiClass.txt", "L")
    picture = read(folder / "emoji-data.txt", "", "Extended_Pictographic")
    conjunct = read(folder / "DerivedCoreProperties.txt", "", "InCB")
    conjunct = ["" if value == "None" else value for value in conjunct]

    kinds, codes = {}, []
    for code in range(COUNT):
        key = (line_bits(line[code], category[code], width[code], picture[code], code),
               text_bits(cluster[code], picture[code], conjunct[code], word[code], direction[code]))
        codes.append(kinds.setdefault(key, len(kinds)))
    pairs = sorted((first, int(fields[0], 16), fields[1])
                   for first, _, fields in rows(folder / "BidiBrackets.txt") if len(fields) == 2)
    target = pathlib.Path(__file__).resolve().parents[2] / "std/unicode/properties.fn"
    target.write_text(source(kinds, codes, pairs))
    print("%d kinds, %d brackets" % (len(kinds), len(pairs)))


if __name__ == "__main__":
    main()
