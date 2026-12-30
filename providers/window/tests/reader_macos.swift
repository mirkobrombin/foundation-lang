// usage: swift reader_macos.swift PROGRAM
// Uses the window of tests/projects/ui-access as VoiceOver does, through the accessibility of macOS.
// Exits with 77 when the system does not let this program use others, and with 1 after a minute.
import ApplicationServices
import Foundation

func fail(_ words: String) -> Never {
    print("this is not so: \(words)")
    kill(running.processIdentifier, SIGKILL)
    exit(1)
}

func value(_ element: AXUIElement, _ name: String) -> AnyObject? {
    var found: AnyObject?
    return AXUIElementCopyAttributeValue(element, name as CFString, &found) == .success ? found : nil
}

func children(_ element: AXUIElement) -> [AXUIElement] {
    value(element, kAXChildrenAttribute) as? [AXUIElement] ?? []
}

func name(_ element: AXUIElement) -> String {
    let words = [kAXDescriptionAttribute, kAXTitleAttribute].compactMap { value(element, $0) as? String }
    return words.first { !$0.isEmpty } ?? (value(element, kAXValueAttribute) as? String ?? "")
}

func role(_ element: AXUIElement) -> String { value(element, kAXRoleAttribute) as? String ?? "" }

func walk(_ element: AXUIElement) -> [AXUIElement] { [element] + children(element).flatMap(walk) }

func elements() -> [AXUIElement] {
    (value(program, kAXWindowsAttribute) as? [AXUIElement] ?? []).flatMap(walk)
}

func seen() -> [String] { elements().map { "\(role($0)) \(name($0))" } }

func find(_ wanted: String, _ kind: String? = nil) -> AXUIElement? {
    step = wanted
    return elements().first { name($0) == wanted && (kind == nil || role($0) == kind) }
}

@discardableResult func wait<Found>(_ what: String, _ done: () -> Found?) -> Found {
    for _ in 0..<400 {
        if let found = done() { return found }
        if !running.isRunning { fail("the program runs while the test waits: \(what)") }
        usleep(25_000)
    }
    fail("\(what), in \(seen())")
}

func press(_ wanted: String, _ kind: String? = nil) {
    guard let element = find(wanted, kind) else { fail("there is \(wanted), in \(seen())") }
    let result = AXUIElementPerformAction(element, kAXPressAction as CFString)
    if result != .success { fail("\(wanted) can be pressed: \(result.rawValue)") }
}

func did(_ words: String) { wait("the program says \(words)") { find("Last: \(words)") } }

func set(_ element: AXUIElement, _ name: String, _ to: CFTypeRef) {
    let result = AXUIElementSetAttributeValue(element, name as CFString, to)
    if result != .success { fail("\(name) can be written: \(result.rawValue)") }
}

func has(_ element: AXUIElement?, _ name: String) -> Bool {
    element.flatMap { value($0, name) as? Bool } ?? false
}

if !AXIsProcessTrusted() {
    print("the system does not let this test use other programs")
    exit(77)
}
let running = Process()
running.executableURL = URL(fileURLWithPath: CommandLine.arguments[1])
try running.run()
let program = AXUIElementCreateApplication(running.processIdentifier)
var step = "the window"
DispatchQueue.global().asyncAfter(deadline: .now() + 60) {
    fail("the test ends within a minute, and it was at \(step)")
}

wait("its components are there") { find("Buy") }
let roles = ["Buy": "AXButton", "Gift": "AXCheckBox", "Fast": "AXCheckBox", "Share": "AXSlider", "Middle": "AXRadioButton",
             "Days": "AXRadioButton", "More": "AXPopUpButton", "Done": "AXProgressIndicator", "Name": "AXTextField"]
for (wanted, kind) in roles where find(wanted, kind) == nil {
    fail("\(wanted) is a \(kind) and not a \(find(wanted).map(role) ?? "nothing")")
}
press("Buy")
did("bought")
press("Gift", "AXCheckBox")
did("gift true")
if !has(find("Gift", "AXCheckBox"), kAXValueAttribute) { fail("the switch is on") }
press("Large")
did("size 2")
set(find("Share")!, kAXValueAttribute, 70 as CFNumber)
did("share 70")

// The text of a field, its caret and its words.
let field = find("Name", "AXTextField")!
set(field, kAXFocusedAttribute, kCFBooleanTrue)
wait("the field has the keyboard") { has(field, kAXFocusedAttribute) ? true : nil }
set(field, kAXValueAttribute, "Ada Lovelac\u{E8}" as CFString)
did("name Ada Lovelac\u{E8}")
var part = CFRange(location: 4, length: 8)
set(field, kAXSelectedTextRangeAttribute, AXValueCreate(.cfRange, &part)!)
wait("the word is chosen") { value(field, kAXSelectedTextAttribute) as? String == "Lovelac\u{E8}" ? true : nil }

// What comes and goes, and where the keyboard is.
press("Sales", "AXRadioButton")
did("page 1")

// A list, a table and a tree tell where a row is among all, and only those in sight are there.
press("Files", "AXRadioButton")
did("page 2")
guard let letters = find("Letters", "AXList") else { fail("the list is a list") }
if children(letters).count >= 20 { fail("only the lines in sight are there, and not \(children(letters).count)") }
// A line is one text: its name and what stands at its end.
press("Letter 2, 2 kB")
did("letter 2")
if !has(find("Letter 2, 2 kB"), kAXSelectedAttribute) { fail("the line is chosen") }
guard let flights = find("Flights", "AXTable") else { fail("the table is a table") }
let size = [kAXRowCountAttribute, kAXColumnCountAttribute].map { value(flights, $0) as? Int ?? -1 }
if size != [1001, 2] { fail("the table counts all its rows, and says \(size)") }
let place = [1, 3].map { NSNumber(value: $0) } as CFArray
var cell: AnyObject?
AXUIElementCopyParameterizedAttributeValue(
    flights, kAXCellForColumnAndRowParameterizedAttribute as CFString, place, &cell)
if cell.map({ name($0 as! AXUIElement) }) != "A2" { fail("a cell is at its place") }
let heads = value(flights, kAXColumnHeaderUIElementsAttribute) as? [AXUIElement] ?? []
if heads.map(name) != ["City", "Gate"] { fail("the columns have their heads, and not \(heads.map(name))") }
guard let source = find("Source", "AXRow") else { fail("the branch is a row of the outline") }
if has(source, kAXDisclosingAttribute) { fail("the branch is closed") }
press("Source", "AXRow")
did("source")
wait("the branch opens") { find("Source one", "AXRow") }
if !has(find("Source", "AXRow"), kAXDisclosingAttribute) { fail("the branch says that it is open") }
press("More", "AXPopUpButton")
wait("the menu opens") { find("Paste") }
wait("the menu has the keyboard") { has(find("Copy"), kAXFocusedAttribute) ? true : nil }
press("Paste")
did("command 1")
press("Ask")
wait("the dialog opens") { find("Yes") }
if find("Buy") != nil { fail("what is under a dialog is out of reach") }
press("Yes")
did("said yes")

// A window at rest closes when the system asks the program to end.
running.terminate()
for _ in 0..<200 where running.isRunning { usleep(25_000) }
if running.isRunning { fail("the program ends when the system asks for it") }
print("reader ok")
