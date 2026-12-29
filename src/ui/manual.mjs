const base = [['Radius', 'Option<i32>', 'How round the corners are. Without it the theme decides.'], ['Cut', 'Option<i32>', 'How much of one corner is cut away. 0 cuts nothing.']];
const fill = ['Fill', 'Fill', '.Accent, .Plain or a color of your own with .Own(0xCF430C).'];
const height = ['Height', 'i32', 'The least height. 44 is easy to touch on a phone.'];
export const controls = {
    button: { title: 'Button', about: 'Something happens when somebody presses it. The call gives back true in the frame of the press.',
        code: `if ui.Button("Save") {\n    save()\n}\n\nif ui.Button("Cancel", tokens = ButtonTokens { Fill = .Plain }) {\n    close()\n}`,
        tokens: [fill, ...base, height, ['Pad', 'i32', 'The space between the text and the sides.'], ['Effect', 'Effect', 'What it does when somebody uses it: .None, .Light, .Wave, .Burst, .Fold or .Hold.']] },
    switch: { title: 'Switch', about: 'It turns one thing on or off, at once. For a choice that counts only after a button, use Checklist.',
        code: `ui.Switch("Wi-Fi", &settings.Wifi)`, tokens: [['On', 'Fill', 'The color while it is on.'], ['Slant', 'i32', '1 leans the switch and 0 keeps it straight.']] },
    slider: { title: 'Slider', about: 'It picks a number between two others. The arrow keys move it by one step.',
        code: `ui.Slider("Volume", &volume, low = 0, high = 100)`, tokens: [fill, ['Thick', 'i32', 'How thick the line is.'], ['Slant', 'i32', 'Leans the handle, as in Switch.']] },
    field: { title: 'Field', about: 'It takes a line of text. Give it a check and it says what is wrong while somebody writes.',
        code: `ui.Field("Email", &mail, check = fn(value String) String {\n    if text.Contains(value, "@") return ""\n    "It needs an @"\n})`, tokens: [...base, height, ['Line', 'i32', 'How thick the line under the text is.']] },
    segments: { title: 'Choice', about: 'It picks one of a few things that all fit side by side. For more than five, use Menu.',
        code: `ui.Choice(&period, ["Day", "Week", "Month", "Year"])`, tokens: [fill, height, ['Slant', 'i32', 'Leans the parts.']] },
    check: { title: 'Checklist', about: 'Each line can be checked or not. The bar shows how many are done.',
        code: `for &task in tasks {\n    ui.Check(task.Name, &task.Done)\n}\nui.Progress(done, len(tasks))`, tokens: [fill, ...base] },
    tabs: { title: 'Tabs', about: 'They show one page at a time in the same place. The left and right keys go from one tab to the next.',
        code: `ui.Tabs(&page, ["Profile", "Team", "Billing"])\nmatch page {\n    0: profile(&ui)\n    1: team(&ui)\n    _: billing(&ui)\n}`, tokens: [fill, ...base, height] },
    menu: { title: 'Menu', about: 'A button that opens a list. Escape closes it and gives the focus back to the button.',
        code: `if ui.Menu("Sort by " + order) {\n    for name in ["name", "date", "size"] {\n        if ui.Item("Sort by " + name) { order = name }\n    }\n}`, tokens: [fill, ...base, height] },
    search: { title: 'Command search', about: 'Somebody writes a few letters and the list keeps only what has them.',
        code: `if const command = ui.Search(&words, commands) {\n    run(command)\n}`, tokens: [...base, ['Row', 'i32', 'The height of each line.']] },
    calendar: { title: 'Calendar', about: 'It picks a day of a month. The arrow keys go from day to day.',
        code: `ui.Calendar(&date, month = .January, year = 2027)`, tokens: [fill, ...base, ['Day', 'i32', 'The size of a day.']] },
    table: { title: 'Table', about: 'Rows and columns. A press on a name puts the rows in the order of that column.',
        code: `ui.Table(goods, columns = [\n    Column { Name = "Item" },\n    Column { Name = "Price" Right = true },\n    Column { Name = "Left" Right = true },\n])`, tokens: [['Row', 'i32', 'The height of each row.'], ['Line', 'i32', 'The line between two rows.']] },
    chart: { title: 'Chart', about: 'One bar for each number. A press on a bar shows its value.',
        code: `ui.Bars(&day, orders, names = ["M", "T", "W", "T", "F", "S", "S"])`, tokens: [fill, ...base, ['Gap', 'i32', 'The space between two bars.']] },
    toast: { title: 'Message', about: 'It says that something was done and goes away by itself. A screen reader reads it too.',
        code: `if ui.Button("Copy link") {\n    copy(link)\n    ui.Message("Link copied")\n}`, tokens: [...base, ['Stay', 'i32', 'How long it stays, in milliseconds.']] },
};
export const guides = {
    '': { title: 'Start', parts: [
        ['', 'A window in Foundation UI is a function. It runs for every frame that has something new to show, and it says which controls are there.'],
        ['Make a window', 'Every control is a call. What it changes, you give with <code>&amp;</code>.', `import foundation.ui\n\nfn main() void {\n    var many = 1\n    ui.Run("Your order", fn(&ui ui.Window) void {\n        ui.Text("Coffee beans, 250 g")\n        ui.Stepper("Bags", &many, low = 1, high = 9)\n        if ui.Button("Buy for " + money(many * 12)) {\n            order(many)\n        }\n    })\n}`],
        ['Run it', 'On a computer it opens a window. For a web page, see <a href="/ui/docs/web/">In a web page</a>.', `foundationc run app.fn`]] },
    themes: { title: 'Themes and tokens', parts: [
        ['', 'A token is a value that decides how a control looks, such as its color or its height. A theme is the list of all of them.'],
        ['Use another theme', 'Every control in the window follows it.', `const night = Theme {\n    Accent = 0x4BE3A5\n    Surface = 0x10241D\n    Text = 0xE8F7F0\n    Radius = 3\n    Cut = 12\n}\nui.Use(night)`],
        ['Change one control', 'Write only the tokens that are different. The rest comes from the theme.', `ui.Button("Send", tokens = ButtonTokens { Height = 72 Cut = .Some(30) })`]] },
    effects: { title: 'Effects', parts: [
        ['', 'An effect is what a control does when somebody uses it. It is a token, so a theme can set one for every button.'],
        ['The ones that are there', '<code>.Light</code> follows the pointer. <code>.Wave</code> starts where the finger is. <code>.Burst</code> throws pieces. <code>.Fold</code> turns the button to show an answer. <code>.Hold</code> waits until somebody has held it for a second.', `ui.Button("Delete", tokens = ButtonTokens { Effect = .Hold })`],
        ['For people who want less motion', 'When the system asks for less motion, the effects that move things are off. <code>.Hold</code> still waits, because it protects from a mistake.']] },
    own: { title: 'Your own controls', parts: [
        ['', 'When you need the same button in many places, make a control from it. It can do all that <code>Button</code> does.'],
        ['Give it styles', 'Whoever uses it picks a style and not the colors.', `enum BuyStyle {\n    Calm\n    Loud\n}\n\nfn buyTokens(style BuyStyle) ButtonTokens {\n    match style {\n        Calm: ButtonTokens { Height = 48 }\n        Loud: ButtonTokens { Fill = .Own(0xCF430C) Effect = .Burst Height = 64 }\n    }\n}`],
        ['Take the rest from Button', '<code>delegate</code> passes on everything that you do not write yourself.', `struct BuyButton implements Component {\n    base Button\n    delegate base as Component\n}`]] },
    web: { title: 'In a web page', parts: [
        ['', 'There are two ways, and the code of the window is the same for both.'],
        ['With Vite', 'Each control becomes an HTML element and its tokens become CSS variables. Search engines and screen readers can read it, and you can change it with your CSS.', `import { Order } from './order.fn'\n\nOrder(document.querySelector('#order'))`],
        ['With WebAssembly', 'The program draws the window by itself on a canvas. Use it when the page is a whole app, or when the controls are part of a 3D scene, as the <a href="/ui/#carousel">seven cards</a> are.', `foundationc build app.fn --target wasm`]] },
    games: { title: 'In a game', parts: [
        ['', '<a href="/strata/">Strata</a> is my toolkit for 3D games. Its package Strata UI takes these controls and gives them the blocks of Strata.'],
        ['Make the buttons of your game', 'You start from <code>StrataButton</code> as you would from <code>Button</code>.', `struct NightmareButton implements Component {\n    base StrataButton\n    delegate base as Component\n}`]] },
};
