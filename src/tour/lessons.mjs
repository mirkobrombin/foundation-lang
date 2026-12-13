import { programs } from '../examples.mjs';

const browser = (id, title, explanation, exercise, expected, body) => ({
    id, title, explanation, exercise, expected,
    source: body.trim() + '\n',
    command: 'run', browser: true,
});
const sdk = (id, title, explanation, exercise, expected, source, command = 'run') => ({
    id, title, explanation, exercise, expected, source, command, browser: false,
});

export const chapters = [
    {
        title: 'The basics',
        lessons: [
            browser('hello', 'Your first program',
                'A function declares its return type after the parameter list. A final expression returns a value. The editor runs Lesson, and the download includes a main function for the SDK.',
                'Change the name passed to Greet and run the program again.',
                'Hello, Foundation!', `
fn Greet(name String) String {
    "Hello, " + name + "!"
}

fn Lesson() String {
    Greet("Foundation")
}
`),
            browser('bindings', 'Constants and variables',
                'Use const for a binding you will keep as it is. Use var when you need to reassign it. An if expression can produce a value.',
                'Can you make the counter print Ready by changing just one number?',
                'Ready', `
fn Lesson() String {
    const target = 3
    var count = 1
    count += 2
    if count == target { "Ready" } else { "Keep counting" }
}
`),
            browser('functions', 'Functions and control flow',
                'A function can return early. A while loop repeats as long as its condition is true.',
                'Change the threshold and see which label the sum gets.',
                'Goal reached', `
fn Label(total i32) String {
    if total < 10 return "Below goal"
    "Goal reached"
}

fn Lesson() String {
    var count = 1
    var sum = 0
    while count <= 4 {
        sum += count
        count += 1
    }
    Label(sum)
}
`),
            browser('arrays', 'Arrays, slices and iteration',
                'An array has a fixed length. A slice gives a function a view of a sequence. for visits the elements in order.',
                'Change one reading so the report finds an outlier.',
                'All readings in range', `
fn Check(readings [i32]) String {
    for reading in readings {
        if reading > 10 return "Outlier"
    }
    "All readings in range"
}

fn Lesson() String {
    const readings [3]i32 = [2, 5, 8]
    Check(readings)
}
`),
        ],
    },
    {
        title: 'Model data',
        lessons: [
            browser('structs', 'Structs and methods',
                'A struct puts related values under one type. A method can read that value through self.',
                'Change the stock and try the other branch.',
                'Keyboard is in stock', `
struct Item {
    name String
    stock i32

    fn Label(self) String {
        if self.stock == 0 return self.name + " is sold out"
        self.name + " is in stock"
    }
}

fn Lesson() String {
    const item = Item { name = "Keyboard" stock = 4 }
    item.Label()
}
`),
            browser('enums', 'Enums and match',
                'An enum describes alternatives. A variant can carry a payload, and match opens it only in the branch that handles that variant.',
                'Use Pending, then add a variant and see what the compiler asks you to handle.',
                'Delivered to Rome', `
enum Delivery {
    Pending
    Delivered(String)
}

fn Label(delivery Delivery) String {
    match delivery {
        Pending: "On the way"
        Delivered(city): "Delivered to " + city
    }
}

fn Lesson() String {
    Label(.Delivered("Rome"))
}
`),
            browser('results', 'Option and Result',
                'Option describes a value that may be absent. Result describes success or a named failure. An else binding can return early on failure.',
                'Try a quantity of zero, then try returning None from Stock.',
                'Reserved', `
fn Stock() Option<i32> {
    .Some(5)
}

fn Reserve(quantity i32) Result<void, String> {
    const available = match Stock() {
        Some(value): value
        None: { return .Err("Stock unavailable") }
    }
    if quantity <= 0 || quantity > available return .Err("Invalid quantity")
    .Ok
}

fn Lesson() String {
    Reserve(2) else reason { return reason }
    "Reserved"
}
`),
        ],
    },
    {
        title: 'Ownership and interfaces',
        lessons: [
            browser('ownership', 'Borrow or move',
                'A plain parameter reads a value. An ampersand grants an exclusive mutable borrow. A dollar sign transfers ownership to a new owner.',
                'Try reading note after calling Finish. The diagnostic points out the move.',
                'Draft saved', `
fn Revise(&note String) void {
    note += " saved"
}

fn Finish($note String) String {
    note
}

fn Lesson() String {
    var note = "Draft" + ""
    Revise(&note)
    Finish($note)
}
`),
            sdk('cleanup', 'Cleanup with drop',
                'A type can define drop. Foundation calls it when an owned value leaves scope.',
                'Move the ticket into another function and check when Closed prints.',
                'Opened demo\nClosed demo\n', `
struct Ticket {
    label String

    fn drop(&self) void {
        print("Closed " + self.label)
    }
}

fn main() i32 {
    const ticket = own Ticket { label = "demo" }
    print("Opened " + ticket.label)
    0
}
`.trim() + '\n'),
            browser('generics', 'Generic functions',
                'A type parameter lets one function work with different types. The compiler specializes the function for the types you use.',
                'Call First with an integer pair and choose a label based on the result.',
                'north', `
fn First<T>($left T, $right T) T {
    discard right
    left
}

fn Lesson() String {
    First("north", "south")
}
`),
            sdk('contracts', 'Contracts',
                'A contract states the methods a type must provide. A constrained generic can call those methods while preserving the concrete type.',
                'Add a second type with a different Label and pass it to Describe.',
                'Notebook\n', `
contract Named {
    fn Label(self) String
}

struct Notebook implements Named {
    fn Label(self) String {
        "Notebook"
    }
}

fn Describe<T Named>(value T) String {
    value.Label()
}

fn main() i32 {
    print(Describe(Notebook {}))
    0
}
`.trim() + '\n'),
            browser('closures', 'Function values and closures',
                'A function can be passed as a value. A closure can also capture values from its enclosing scope.',
                'Change the prefix, then try another function in the call to Apply.',
                'Draft: invoice', `
fn Apply(format fn(String) String, name String) String {
    format(name)
}

fn Lesson() String {
    const prefix = "Draft: "
    const format = fn(name String) String capture(prefix) {
        prefix + name
    }
    Apply(format, "invoice")
}
`),
        ],
    },
    {
        title: 'Build an application',
        lessons: [
            sdk('tasks', 'Tasks and bounded channels',
                'Spawn a task, pass it an owned channel endpoint, and wait for its result. A bounded channel keeps a fixed number of values available.',
                'Change the message, then try a buffer of zero with the receiver started before you wait.',
                'hello from a task\n', programs.channel),
            sdk('select', 'Wait on a channel',
                'select waits for one of its channel operations to complete. Its branch receives the value or channel error.',
                'Change the message, then add a second receive branch.',
                'received a message\n', `
task Send($sender Sender<String>) Result<void, ChannelError> {
    const sent = sender.send("received a message")
    sent
}

task Wait($receiver Receiver<String>) Result<String, ChannelError> {
    select {
        const value = receiver.receive(): { return .Ok(value) }
        else error: return .Err(error)
    }
}

fn main() i32 {
    const Channel { sender receiver } = channel<String>(1)
    const sending = spawn Send($sender)
    const waiting = spawn Wait($receiver)
    const sent = $sending.wait()
    sent else { return 1 }
    const result = $waiting.wait()
    const value = result else { return 1 }
    print(value)
    0
}
`.trim() + '\n'),
            sdk('state-machines', 'State machines',
                'Declare states and the events that connect them. The generated transition methods check whether each event is valid for the current state.',
                'Try cancelling after submission and inspect what happens when you pay afterwards.',
                'Submit the order before paying.\nOrder paid.\n', programs.order),
            sdk('pipelines', 'Pipelines',
                'A pipeline passes each successful step result into the next step. A failing step returns its error to the caller.',
                'Try a negative value so the validation step rejects it.',
                '42\n', `
import std.format

fn Validate(value i32) Result<i32, String> {
    if value < 0 return .Err("negative input")
    .Ok(value)
}

fn Double(value i32) Result<i32, String> {
    .Ok(value * 2)
}

pipeline Price(input i32) Result<i32, String> {
    step validate using Validate
    step double using Double
}

fn main() i32 {
    const total = Price(21) else error {
        print(error)
        return 1
    }
    print(format.I32(total))
    0
}
`.trim() + '\n'),
            sdk('workflows', 'Workflows and compensation',
                'A saga groups operations that may fail. A completed step can declare how to undo its work.',
                'Change rejectDispatch to false and check which compensation lines disappear.',
                'Stock reserved\nPayment charged\nPayment refunded\nStock released\nDispatch failed\n',
                programs.workflow),
            sdk('services', 'Services and dependency injection',
                'Services declare how the app creates them. An injected route parameter asks the compiler for a service that is already registered.',
                'Add an injected String parameter without registering a service for it and check the diagnostic.',
                'Application wiring checked.\n', `
package tour.services

import foundation.di
import foundation.web

@di.Scope(.Singleton)
service Greeter {
    ctor New() { Greeter {} }

    fn Hello(self) String {
        "Hello from a service"
    }
}

@web.Route(.GET, "/hello")
fn Hello(@web.Inject() greeter Greeter) web.Response {
    web.Text(200, greeter.Hello())
}

fn main() i32 {
    const app = BuildFoundationApplication()
    discard app
    print("Application wiring checked.")
    0
}
`.trim() + '\n'),
            sdk('http', 'HTTP routes and applications',
                'Route annotations let the compiler derive an application. Query parameters are bound to typed arguments.',
                'Start the server and request /health. Send a POST to /orders?quantity=0 to try the error path.',
                'GET /health returns 200. POST /orders?quantity=0 returns 422.', programs.http),
        ],
    },
    {
        title: 'Projects and native code',
        lessons: [
            sdk('packages', 'Packages and imports',
                'A package declaration gives a file its namespace. Imports name packages. In a project, foundation.package declares sources and dependencies, and foundation.lock keeps the selected versions.',
                'Run the file as it is. Then use foundationc package init to create a project and put the program in its source directory.',
                '42\n', `
package tour.measure

import std.format

fn main() i32 {
    print(format.I32(19 + 23))
    0
}
`.trim() + '\n'),
            sdk('tests', 'Write a test',
                'Name the behavior you want to keep. expect records a failure if the result differs from the value you expect.',
                'Change the expected answer and make the test fail.',
                '1 passed; 0 failed', `
fn Add(left i32, right i32) i32 {
    left + right
}

test "adds two numbers" {
    expect(Add(19, 23) == 42)
}
`.trim() + '\n', 'test'),
            sdk('targets', 'Targets and attributes',
                'An attribute can limit a declaration to a target. Every build uses the implementation selected for its platform.',
                'Try foundationc check with --target linux, macos or windows to check the selected declaration.',
                'Prints the selected platform.', `
@target(linux)
fn PlatformName() String { "Linux" }

@target(macos)
fn PlatformName() String { "macOS" }

@target(windows)
fn PlatformName() String { "Windows" }

fn main() i32 {
    print(PlatformName())
    0
}
`.trim() + '\n'),
            sdk('c-abi', 'Call a C function',
                'At a native boundary, extern c gives a Foundation declaration the C calling convention. The as clause names the linker symbol.',
                'Change the argument to Absolute. This example calls abs from the host C library.',
                '42\n', `
import std.format

extern c fn Absolute(value i32) i32 as abs

fn main() i32 {
    print(format.I32(Absolute(-42)))
    0
}
`.trim() + '\n'),
        ],
    },
];

export const lessons = chapters.flatMap(chapter => chapter.lessons);


export function sdkSource(lesson, source = lesson.source) {
    if (!lesson.browser) return source;
    return source.trimEnd() + '\n\nfn main() i32 {\n    print(Lesson())\n    0\n}\n';
}
