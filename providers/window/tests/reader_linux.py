"""usage: python3 reader_linux.py PROGRAM
Uses the window of tests/projects/ui-access as a screen reader of Linux does, through AT-SPI. It needs
a screen and a session bus: run it with dbus-run-session and Xvfb. Exits with 77 when the
libraries of AT-SPI are missing, and with an error after a minute."""
import signal
import subprocess
import sys
import time

try:
    import gi

    gi.require_version("Atspi", "2.0")
    from gi.repository import Atspi, GLib
except (ImportError, ValueError) as error:
    print(f"AT-SPI is missing: {error}")
    sys.exit(77)

# A window goes on the bus only while something asks for it.
subprocess.run(
    ["gdbus", "call", "--session", "--dest", "org.a11y.Bus", "--object-path", "/org/a11y/bus", "--method",
     "org.freedesktop.DBus.Properties.Set", "org.a11y.Status", "IsEnabled", "<true>"],
    check=True, stdout=subprocess.DEVNULL)
Atspi.init()
Atspi.set_timeout(2000, 5000)
heard = []
step = "the window"


def hear(event):
    try:
        name = event.source.get_name() if event.source else ""
        value = event.any_data if isinstance(event.any_data, (str, int)) else ""
        heard.append((event.type, name, event.detail1, value))
    except GLib.Error:
        pass


listener = Atspi.EventListener.new(hear)
for kind in ("object:state-changed", "object:property-change", "object:text-changed", "object:text-caret-moved",
             "object:children-changed", "object:announcement", "window:activate"):
    listener.register(kind)


def wait(what, done, seconds=8):
    end = time.monotonic() + seconds
    while time.monotonic() < end:
        while GLib.MainContext.default().iteration(False):
            pass
        found = done()
        if found:
            return found
        time.sleep(0.02)
    raise AssertionError(f"{what}: heard {heard[-12:]}")


def window():
    desktop = Atspi.get_desktop(0)
    for at in range(desktop.get_child_count()):
        program = desktop.get_child_at_index(at)
        if program and program.get_child_count() and program.get_name() == "Access":
            return program.get_child_at_index(0)
    return None


def walk(node, depth=0):
    yield node, depth
    for at in range(node.get_child_count()):
        child = node.get_child_at_index(at)
        if child:
            yield from walk(child, depth + 1)


def role_of(node):
    """The role of a component, with the name that the newest readers give to it."""
    role = node.get_role_name()
    return "button" if role == "push button" else role


def find(name, role=None):
    global step
    step = name
    frame = window()
    frame.clear_cache()
    for node, _ in walk(frame):
        if node.get_name() == name and role in (None, role_of(node)):
            return node
    return None


def has(node, state):
    node.clear_cache()
    return node.get_state_set().contains(state)


def did(words):
    wait(f"the program says {words}", lambda: find("Last: " + words))


def press(name, role=None):
    node = find(name, role)
    assert node, f"there is no {name}"
    assert node.get_n_actions() == 1, name
    assert node.do_action(0), name


def late(number, frame):
    raise AssertionError(f"the test did not end within a minute, and it was at: {step}")


signal.signal(signal.SIGALRM, late)
program = subprocess.Popen(sys.argv[1:], stdout=subprocess.PIPE, text=True)
signal.alarm(60)
try:
    frame = wait("the window is on the bus", window)
    wait("its components are there", lambda: find("Buy"))
    for node, depth in walk(frame):
        if "-v" in sys.argv:
            print("  " * depth + role_of(node), repr(node.get_name()))
    roles = {name: role_of(find(name)) for name in ("Buy", "Gift", "Fast", "Share", "Middle", "Days", "More", "Done")}
    assert roles == {"Buy": "button", "Gift": "toggle button", "Fast": "check box", "Share": "slider", "Middle": "radio button",
                     "Days": "page tab", "More": "button", "Done": "progress bar"}, roles
    names = [node.get_name() for node, _ in walk(frame)]
    assert names.count("Gift") == 1, "the label of a switch is not there twice"

    press("Buy")
    did("bought")
    wait("the status is said", lambda: [one for one in heard if one[0] == "object:announcement" and one[3] == "Last: bought"])
    press("Gift", "toggle button")
    did("gift true")
    gift = find("Gift", "toggle button")
    assert has(gift, Atspi.StateType.CHECKED) and gift.get_attributes()["xml-roles"] == "switch", gift.get_attributes()
    press("Fast")
    did("fast true")
    press("Large")
    did("size 2")
    assert has(find("Large"), Atspi.StateType.CHECKED) and not has(find("Middle"), Atspi.StateType.CHECKED)
    slider = find("Share", "slider")
    assert (slider.get_minimum_value(), slider.get_maximum_value(), slider.get_current_value()) == (0, 100, 50)
    slider.set_current_value(70)
    did("share 70")
    wait("the value is said", lambda: [one for one in heard if one[0] == "object:property-change:accessible-value"])

    # The text of a field, its caret and what changes in it.
    field = find("Name", "entry")
    assert field.grab_focus()
    wait("the field has the focus", lambda: has(field, Atspi.StateType.FOCUSED))
    assert Atspi.Text.get_text(field, 0, -1) == "Ada"
    assert Atspi.EditableText.insert_text(field, 3, " Lovelacè", 9)
    did("name Ada Lovelacè")
    assert Atspi.Text.get_character_count(field) == 12
    wait("the letters are said", lambda: [one for one in heard if one[0] == "object:text-changed:insert" and one[3] == " Lovelacè"])
    assert Atspi.Text.set_caret_offset(field, 5)
    wait("the caret goes there", lambda: Atspi.Text.get_caret_offset(field) == 5)
    word = Atspi.Text.get_string_at_offset(field, 5, Atspi.TextGranularity.WORD)
    assert (word.content, word.start_offset, word.end_offset) == ("Lovelacè", 4, 12), (word.content, word.start_offset)
    note = find("Note", "entry")
    assert note.grab_focus()
    wait("the note has the focus", lambda: has(note, Atspi.StateType.FOCUSED))
    lined = wait("its lines are known", lambda: Atspi.Text.get_string_at_offset(note, 9, Atspi.TextGranularity.LINE))
    assert lined.content == "three", lined.content
    assert has(note, Atspi.StateType.MULTI_LINE)

    # What comes and goes, and where the keyboard is.
    press("Sales", "page tab")
    did("page 1")
    table = find("Sales of the year")
    assert [node.get_name() for node, _ in walk(table)][1:] == ["", "Month", "Month", "Sold", "Sold", "", "May", "3"], \
        [node.get_name() for node, _ in walk(table)]
    press("June, 5")
    did("bar 1")

    # A list, a table and a tree tell where a row is among all, and only those in sight are there.
    press("Files", "page tab")
    did("page 2")
    letters = find("Letters", "list box")
    assert letters.get_child_count() < 20, letters.get_child_count()
    line = find("Letter 2", "list item")
    assert line.get_description() == "2 kB" and line.get_attributes()["posinset"] == "3" and line.get_attributes()["setsize"] == "1000"
    assert has(find("Letter 1"), Atspi.StateType.SELECTED) and not has(line, Atspi.StateType.SELECTED)
    press("Letter 2")
    did("letter 2")
    assert has(find("Letter 2"), Atspi.StateType.SELECTED)
    flights = find("Flights", "table")
    grid = flights.get_table_iface()
    assert (grid.get_n_rows(), grid.get_n_columns()) == (1001, 2)
    assert grid.get_accessible_at(3, 1).get_name() == "A2" and grid.get_accessible_at(900, 0) is None
    assert grid.get_column_description(1) == "Gate" and grid.get_column_header(0).get_name() == "City"
    assert list(grid.get_selected_rows()) == [3], grid.get_selected_rows()
    cell = find("A1", "table cell").get_table_cell()
    spot = Atspi.TableCell.get_position(cell)
    assert tuple(spot)[-2:] == (2, 1), spot
    assert [head.get_name() for head in cell.get_column_header_cells()] == ["Gate"] and Atspi.TableCell.get_table(cell).get_name() == "Flights"
    assert grid.add_row_selection(1)
    did("flight 0")
    source = find("Source", "tree item")
    assert has(source, Atspi.StateType.EXPANDABLE) and not has(source, Atspi.StateType.EXPANDED)
    press("Source")
    did("source")
    assert has(find("Source"), Atspi.StateType.EXPANDED) and find("Source one").get_attributes()["level"] == "2"
    assert not has(find("Source one"), Atspi.StateType.EXPANDABLE)
    assert find("Folders", "tree").grab_focus()
    wait("the line of the tree has the keyboard", lambda: has(find("Source"), Atspi.StateType.FOCUSED))
    press("More", "button")
    wait("the menu opens", lambda: find("Paste"))
    wait("the menu has the keyboard", lambda: has(find("Copy"), Atspi.StateType.FOCUSED))
    assert has(find("More", "button"), Atspi.StateType.EXPANDED)
    press("Paste")
    did("command 1")
    wait("the button has the keyboard again", lambda: has(find("More", "button"), Atspi.StateType.FOCUSED))
    press("Ask")
    wait("the dialog opens", lambda: find("Are you sure?", "dialog"))
    assert not find("Buy"), "what is under a dialog is out of reach"
    press("Yes")
    did("said yes")
    # Buttons with the hold effect wait for somebody who sees them, and a screen reader presses at once.
    press("Delete")
    did("deleted")
    # The page has moved up to its last button, so the first one is out of sight.
    assert has(find("Ask"), Atspi.StateType.SHOWING) and not has(find("Buy"), Atspi.StateType.SHOWING)
    box = find("Ask").get_extents(Atspi.CoordType.WINDOW)
    assert box.width > 40 and box.height == 44, (box.width, box.height)
    assert window().get_accessible_at_point(box.x + 5, box.y + 5, Atspi.CoordType.WINDOW).get_name() == "Ask"
    assert program.poll() is None
    # A window at rest closes when the system asks the program to end.
    program.terminate()
    program.wait(10)
    print("reader ok")
finally:
    program.kill()
    program.wait()
