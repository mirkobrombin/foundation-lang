"""Show Foundation values in gdb. Load it with: source foundation_gdb.py"""

import codecs
import pathlib
import re

import gdb
import gdb.printing

WORD = (1 << 64) - 1
# The most bytes of a text and the most items of a list, even without a limit in gdb: a length can
# be garbage.
MOST = 1 << 20
# No list or text ends above this. ARM64 ignores the upper byte of an address, so a place above it
# can look like memory of the program.
ROOM = 1 << 56
TEXT = ["data", "length", "state"]
LOST = "<optimized out>"
BROKEN = "<invalid>"


def sdk():
    """The folder with the sources of the standard library, which debug info names without it."""
    for folder in pathlib.Path(__file__).resolve().parents:
        if (folder / "std").is_dir() and (folder / "foundation").is_dir():
            return folder
    return None


def word(value):
    """A number of the program, or nothing where the program no longer has it."""
    try:
        return int(value) & WORD
    except gdb.error:
        return None


def missing(value):
    """Why a number has no value."""
    try:
        int(value)
    except gdb.MemoryError:
        return BROKEN
    except gdb.error:
        pass
    return LOST


def fits(text):
    """The text with every character that gdb can print."""
    charset = gdb.target_charset()
    try:
        return text.encode(charset, "backslashreplace").decode(charset)
    except LookupError:
        return text.encode("ascii", "backslashreplace").decode("ascii")


def quoted(data, cut):
    """Bytes as a literal. A cut can lie inside of a character, which is left out then."""
    text = codecs.getincrementaldecoder("utf-8")("surrogateescape").decode(data, not cut)
    shown = ""
    for sign in text:
        if sign in "\\\"":
            shown += "\\" + sign
        elif sign == "\n":
            shown += "\\n"
        elif 0xDC80 <= ord(sign) <= 0xDCFF:
            shown += "\\x%02x" % (ord(sign) - 0xDC00)
        elif sign.isprintable():
            shown += sign
        else:
            shown += "\\u{%x}" % ord(sign)
    return fits('"%s"%s' % (shown, "..." if cut else ""))


def text_of(value):
    """The literal of a String. A short one keeps its bytes in its own three words."""
    words = [word(value[name]) for name in TEXT]
    if None in words:
        return missing(value[TEXT[words.index(None)]])
    limit = min(gdb.parameter("print elements") or MOST, MOST)
    if words[2] >> 63:
        length = words[2] >> 56 & 0x7F
        if length > 23:
            return BROKEN
        inside = b"".join(part.to_bytes(8, "little") for part in words)
        return quoted(inside[:min(length, limit)], length > limit)
    if words[1] == 0:
        return '""'
    if words[0] % ROOM + words[1] > ROOM:
        return BROKEN
    try:
        # A length that is wrong leads out of the memory of the program.
        gdb.selected_inferior().read_memory(words[0] + words[1] - 1, 1)
        data = gdb.selected_inferior().read_memory(words[0], min(words[1], limit))
    except (gdb.error, OverflowError):
        return BROKEN
    return quoted(data.tobytes(), words[1] > limit)


class Text:
    def __init__(self, value):
        self.value = value

    def to_string(self):
        return text_of(self.value)


class Loan:
    """A String that belongs to somebody else."""

    def __init__(self, value):
        self.value = value

    def to_string(self):
        place = word(self.value)
        if place is None:
            return LOST
        if place == 0:
            return "null"
        return "0x%x %s" % (place, text_of(self.value.dereference()))


def readable(items, count):
    """Whether the last item lies in memory of the program."""
    size = items.type.strip_typedefs().target().sizeof
    if count == 0 or size == 0:
        return True
    if word(items) % ROOM + count * size > ROOM:
        return False
    try:
        gdb.selected_inferior().read_memory(word(items) + count * size - 1, 1)
        return True
    except (gdb.error, OverflowError):
        return False


def state_of(value, count, items):
    """How many items there are to show, and what to say about them."""
    names = [field.name for field in value.type.strip_typedefs().fields()]
    length = word(value[count])
    if length is None:
        return 0, "length " + LOST
    if "room" in names:
        room = word(value["room"])
        if room is not None and length > room:
            return 0, BROKEN
    if None in [word(value[name]) for name in items]:
        return 0, "length %d, items %s" % (length, LOST)
    if not all(readable(value[name], length) for name in items):
        return 0, BROKEN
    return length, "length %d" % length


class List:
    """Values that lie one behind the other."""

    def __init__(self, value, items, count):
        self.items = value[items]
        self.count, self.text = state_of(value, count, [items])

    def to_string(self):
        return self.text

    def children(self):
        for i in range(min(self.count, MOST)):
            yield "[%d]" % i, (self.items + i).dereference()

    def display_hint(self):
        return "array"


class Map:
    def __init__(self, value):
        self.value = value
        self.count, self.text = state_of(value, "count", ["keys", "values"])

    def to_string(self):
        return self.text

    def children(self):
        for i in range(min(self.count, MOST)):
            yield "key %d" % i, (self.value["keys"] + i).dereference()
            yield "value %d" % i, (self.value["values"] + i).dereference()

    def display_hint(self):
        return "map"


class Code:
    """A function value, by the name of its function."""

    def __init__(self, value):
        self.value = value["code"]

    def to_string(self):
        place = word(self.value)
        if not place:
            return missing(self.value) if place is None else "null"
        shown = self.value.format_string(raw=True, symbols=True)
        name = re.search(r"<(.+?)(\.callable|\[callable\])?>$", shown)
        return name.group(1) if name else shown


def is_plain(kind):
    """Whether a payload fits on the line of its variant."""
    kind = kind.strip_typedefs()
    return kind.code not in (gdb.TYPE_CODE_STRUCT, gdb.TYPE_CODE_ARRAY) or kind.tag == "String"


class Variant:
    """An enum. Only the payload of its variant means something."""

    def __init__(self, name, payload):
        self.name = name
        self.payload = payload

    def to_string(self):
        if self.payload is None or not is_plain(self.payload.type):
            return self.name
        return "%s(%s)" % (self.name, self.payload.format_string())

    def children(self):
        if self.payload is not None and not is_plain(self.payload.type):
            yield "value", self.payload


def tag_of(value, fields):
    """The name of the variant. A payload can be called tag too, and gdb only finds that one."""
    variants = fields[0].type.strip_typedefs().fields()
    if [field.name for field in fields].count("tag") > 1:
        shown = re.match(r"{tag = (\w+)",
                         value.format_string(raw=True, pretty_structs=False))
        if not shown:
            return LOST
        known = shown.group(1) in [variant.name for variant in variants]
        return shown.group(1) if known else BROKEN
    tag = word(value["tag"])
    if tag is None:
        return LOST
    return next((variant.name for variant in variants if variant.enumval == tag), BROKEN)


def variant_of(value, fields):
    name = tag_of(value, fields)
    payload = [field for field in fields[1:] if field.name == name]
    return Variant(name, value[name] if payload else None)


def is_empty(field):
    """Whether a field stands for the variant without a payload of an enum without a tag."""
    kind = field.type.strip_typedefs()
    return kind.code == gdb.TYPE_CODE_STRUCT and kind.tag == "<empty>"


def owner_of(value, fields):
    """An enum of one owner or nothing, which needs no tag: an owner is never null."""
    empty = [field for field in fields if is_empty(field)][0]
    full = [field for field in fields if not is_empty(field)][0]
    owner = word(value[full])
    if owner is None:
        return Variant(LOST, None)
    return Variant(full.name, value[full]) if owner else Variant(empty.name, None)


def has_tag(fields):
    """An enum has a tag first, and then only fields with the names of variants."""
    kind = fields[0].type.strip_typedefs() if fields else None
    if kind is None or fields[0].name != "tag" or kind.code != gdb.TYPE_CODE_ENUM:
        return False
    names = [variant.name for variant in kind.fields()]
    return all(field.name in names for field in fields[1:])


def is_text(kind):
    """Whether a type is the String of Foundation, and not one of C with the same name."""
    return (kind.code == gdb.TYPE_CODE_STRUCT and kind.tag == "String"
            and [field.name for field in kind.fields()] == TEXT)


def printer_for(value):
    kind = value.type.strip_typedefs()
    if kind.code == gdb.TYPE_CODE_PTR and is_text(kind.target().strip_typedefs()):
        return Loan(value)
    if kind.code != gdb.TYPE_CODE_STRUCT or not kind.tag:
        return None
    if kind.tag.startswith("[]"):
        return List(value, "data", "length")
    fields = kind.fields()
    generic = kind.tag.split("<")[0]
    if is_text(kind):
        return Text(value)
    if generic in ("std.array.Array", "std.sequence.Part"):
        return List(value, "items", "count")
    if generic == "std.map.Map":
        return Map(value)
    if kind.tag.startswith("fn(") and fields[0].name == "captures":
        return Code(value)
    if has_tag(fields):
        return variant_of(value, fields)
    if len(fields) == 2 and [is_empty(field) for field in fields].count(True) == 1:
        return owner_of(value, fields)
    return None


printer_for.name = "foundation"
printer_for.enabled = True
gdb.printing.register_pretty_printer(gdb.current_objfile(), printer_for, replace=True)
if sdk():
    folder = str(sdk()).replace("\\", "\\\\").replace('"', '\\"')
    gdb.execute('directory "%s"' % folder, to_string=True)
