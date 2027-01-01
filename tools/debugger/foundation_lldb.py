"""Show Foundation values in lldb. Load it with: command script import foundation_lldb.py"""

import codecs
import pathlib

import lldb

WORD = (1 << 64) - 1
# The most bytes of a text, and the most keys of a map to look for a name.
MOST = 1024
# No list or text ends above this. ARM64 ignores the upper byte of an address, so a place above it
# can look like memory of the program.
ROOM = 1 << 56
TEXT = ["data", "length", "state"]
LOST = "<not available>"
BROKEN = "<invalid>"


def sdk():
    """The folder with the sources of the standard library, which debug info names without it."""
    for folder in pathlib.Path(__file__).resolve().parents:
        if (folder / "std").is_dir() and (folder / "foundation").is_dir():
            return folder
    return None


def word(value):
    """A number of the program, or nothing where the program no longer has it."""
    error = lldb.SBError()
    number = value.GetValueAsUnsigned(error, 0)
    return number & WORD if value.IsValid() and error.Success() else None


def field(value, name):
    return value.GetChildMemberWithName(name)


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
    return '"%s"%s' % (shown, "..." if cut else "")


def text_of(value):
    """The literal of a String. A short one keeps its bytes in its own three words."""
    words = [word(field(value, name)) for name in TEXT]
    if None in words:
        return LOST
    if words[2] >> 63:
        length = words[2] >> 56 & 0x7F
        inside = b"".join(part.to_bytes(8, "little") for part in words)
        return quoted(inside[:length], False) if length <= 23 else BROKEN
    if words[1] == 0:
        return '""'
    if words[0] % ROOM + words[1] > ROOM:
        return BROKEN
    error = lldb.SBError()
    # A length that is wrong leads out of the memory of the program.
    last = (words[0] + words[1] - 1) & (1 << 64) - 1
    value.GetProcess().ReadMemory(last, 1, error)
    if not error.Success():
        return BROKEN
    data = value.GetProcess().ReadMemory(words[0], min(words[1], MOST), error)
    return quoted(data, words[1] > MOST) if error.Success() and data else BROKEN


def is_text(kind, _):
    """Whether a type is the String of Foundation, and not one of C with the same name."""
    if kind.IsPointerType():
        kind = kind.GetPointeeType()
    return kind.GetName() == "String" and [member.GetName() for member in fields_of(kind)] == TEXT


def text_summary(value, _):
    value = value.GetNonSyntheticValue()
    if not value.GetType().IsPointerType():
        return text_of(value)
    place = word(value)
    if place is None:
        return LOST
    return text_of(value.Dereference()) if place else "null"


def readable(value, items, count):
    """Whether the last item lies in memory of the program."""
    size = items.GetType().GetPointeeType().GetByteSize()
    if count == 0 or size == 0:
        return True
    if word(items) % ROOM + count * size > ROOM:
        return False
    last = word(items) + count * size - 1
    error = lldb.SBError()
    if last <= WORD:
        value.GetProcess().ReadMemory(last, 1, error)
    return last <= WORD and error.Success()


def state_of(value, count, items):
    """How many items there are to show, and what to say about them."""
    length = word(field(value, count))
    if length is None:
        return 0, "length " + LOST
    room = field(value, "room")
    if room.IsValid() and word(room) is not None and length > word(room):
        return 0, BROKEN
    if None in [word(field(value, name)) for name in items]:
        return 0, "length %d, items %s" % (length, LOST)
    if not all(readable(value, field(value, name), length) for name in items):
        return 0, BROKEN
    return length, "length %d" % length


class List:
    """Values that lie one behind the other."""

    count_name = "count"
    names = ("items",)

    def __init__(self, value, _):
        self.value = value
        self.count = 0

    def update(self):
        self.count, _ = state_of(self.value, self.count_name, self.names)
        self.items = field(self.value, self.names[-1])
        self.item = self.items.GetType().GetPointeeType()
        return False

    def num_children(self, limit=WORD):
        return min(self.count, limit)

    def has_children(self):
        return self.count != 0

    def name_of(self, index):
        return "[%d]" % index

    def get_child_index(self, name):
        plain = name.strip("[]")
        return int(plain) if plain.isdecimal() and int(plain) < self.count else -1

    def get_child_at_index(self, index):
        if index < 0 or index >= self.count:
            return None
        return self.items.CreateChildAtOffset(
            self.name_of(index), index * self.item.GetByteSize(), self.item)


class Slice(List):
    count_name = "length"
    names = ("data",)


class Map(List):
    """The values of a map, each under its key."""

    names = ("keys", "values")

    def name_of(self, index):
        keys = field(self.value, "keys")
        kind = keys.GetType().GetPointeeType()
        key = keys.CreateChildAtOffset("key", index * kind.GetByteSize(), kind)
        return "[%s]" % (key.GetSummary() or key.GetValue() or "key %d" % index)

    def get_child_index(self, name):
        wanted = "[%s]" % name.strip("[]")
        for index in range(min(self.count, MOST)):
            if self.name_of(index) == wanted:
                return index
        return -1


def summary_for(form):
    """The summary of the lists that a class shows."""
    def show(value, _):
        return state_of(value.GetNonSyntheticValue(), form.count_name, form.names)[1]
    return show


list_summary = summary_for(List)
slice_summary = summary_for(Slice)
map_summary = summary_for(Map)


def code_summary(value, _):
    """A function value, by the name of its function."""
    place = word(field(value.GetNonSyntheticValue(), "code"))
    if not place:
        return LOST if place is None else "null"
    target = value.GetTarget()
    address = target.ResolveLoadAddress(place)
    if address.GetSymbol().GetStartAddress().GetLoadAddress(target) != place:
        return "0x%x" % place
    # LLVM has the name from the source only in the debug info, Forge only in the symbol.
    name = address.GetFunction().GetName() or address.GetSymbol().GetName()
    return name.replace(".callable", "")


def fields_of(kind):
    kind = kind.GetCanonicalType()
    if kind.GetTypeClass() != lldb.eTypeClassStruct:
        return []
    return [kind.GetFieldAtIndex(i) for i in range(kind.GetNumberOfFields())]


def variants_of(kind):
    members = kind.GetCanonicalType().GetEnumMembers()
    return [members.GetTypeEnumMemberAtIndex(i) for i in range(members.GetSize())]


def is_empty(member):
    """Whether a field stands for the variant without a payload of an enum without a tag."""
    return (member.GetType().GetName() or "").endswith("<empty>")


def has_tag(fields):
    """An enum has a tag first, and then only fields with the names of variants."""
    if not fields or fields[0].GetName() != "tag":
        return False
    kind = fields[0].GetType().GetCanonicalType()
    if kind.GetTypeClass() != lldb.eTypeClassEnumeration:
        return False
    names = [variant.GetName() for variant in variants_of(kind)]
    return all(member.GetName() in names for member in fields[1:])


def has_owner(fields):
    """An enum of one owner or nothing needs no tag: an owner is never null."""
    return len(fields) == 2 and [is_empty(member) for member in fields].count(True) == 1


def is_variant(kind, _):
    fields = fields_of(kind)
    return has_tag(fields) or has_owner(fields)


def variant_of(value):
    """The name of the variant and its payload, if it has one."""
    fields = fields_of(value.GetType())
    if has_owner(fields):
        full = 1 if is_empty(fields[0]) else 0
        owner = word(value.GetChildAtIndex(full))
        if owner is None:
            return LOST, None
        if owner == 0:
            return fields[1 - full].GetName(), None
        return fields[full].GetName(), value.GetChildAtIndex(full)
    tag = value.GetChildAtIndex(0)
    number = word(tag)
    if number is None:
        return LOST, None
    for variant in variants_of(tag.GetType()):
        if variant.GetValueAsUnsigned() == number:
            for i in range(1, len(fields)):
                if fields[i].GetName() == variant.GetName():
                    return variant.GetName(), value.GetChildAtIndex(i)
            return variant.GetName(), None
    return BROKEN, None


def variant_summary(value, _):
    name, payload = variant_of(value.GetNonSyntheticValue())
    shown = payload.GetSummary() or payload.GetValue() if payload else None
    return "%s(%s)" % (name, shown) if shown else name


class Variant:
    """An enum. Only the payload of its variant means something."""

    def __init__(self, value, _):
        self.value = value
        self.payload = None

    def update(self):
        _, payload = variant_of(self.value)
        plain = payload and (payload.GetValue() or payload.GetTypeName() == "String")
        self.payload = None if plain else payload
        return False

    def num_children(self):
        return 1 if self.payload else 0

    def has_children(self):
        return self.num_children() != 0

    def get_child_index(self, name):
        return 0 if self.payload and name == self.payload.GetName() else -1

    def get_child_at_index(self, index):
        return self.payload if index == 0 else None


def find_sources(debugger, *_):
    """Say where the standard library is. Debug info looks for it where the program was built."""
    module = debugger.GetSelectedTarget().GetModuleAtIndex(0)
    for i in range(module.GetNumCompileUnits() if sdk() else 0):
        built = module.GetCompileUnitAtIndex(i).GetFileSpec()
        if (built.GetFilename() or "").endswith(".fn"):
            for name in ("std", "foundation"):
                places = ["%s/%s" % (folder, name) for folder in (built.GetDirectory(), sdk())]
                quoted = ['"%s"' % place.replace("\\", "\\\\").replace('"', '\\"')
                          for place in places]
                debugger.HandleCommand("settings append target.source-map " + " ".join(quoted))
            return


def __lldb_init_module(debugger, _):
    def run(command):
        result = lldb.SBCommandReturnObject()
        debugger.GetCommandInterpreter().HandleCommand("type %s -w foundation" % command, result)
        return result.Succeeded()

    ready = run("summary add -F foundation_lldb.text_summary "
                "--recognizer-function foundation_lldb.is_text")
    if not ready:
        print("foundation: this lldb is too old to show enums by their variant")
        run("summary add -F foundation_lldb.text_summary String")
    for name, summary, form in (("^\\[\\]", "slice_summary", "Slice"),
                                ("^std\\.array\\.Array<", "list_summary", "List"),
                                ("^std\\.sequence\\.Part<", "list_summary", "List"),
                                ("^std\\.map\\.Map<", "map_summary", "Map")):
        run("summary add -e -F foundation_lldb.%s -x '%s'" % (summary, name))
        run("synthetic add -l foundation_lldb.%s -x '%s'" % (form, name))
    run("summary add -F foundation_lldb.code_summary -x '^fn\\('")
    run("summary add -e -F foundation_lldb.variant_summary "
        "--recognizer-function foundation_lldb.is_variant")
    run("synthetic add -l foundation_lldb.Variant "
        "--recognizer-function foundation_lldb.is_variant")
    find_sources(debugger)
    # For a program that comes after this script, as in an editor.
    debugger.HandleCommand("command script add -o -f foundation_lldb.find_sources "
                           "foundation-sources")
    debugger.HandleCommand("type category enable foundation")
