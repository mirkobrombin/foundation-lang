const base = [['Radius', 'Option<i32>', 'Corner radius. The default comes from the theme.'], ['Cut', 'Option<i32>', 'Size of the cut corner. 0 disables it.']];
const fill = ['Fill', 'Fill', 'Background color: .Accent, .Plain or .Own(0xCF430C).'];
const height = ['Height', 'i32', 'Minimum height. Use at least 44 for touch screens.'];
export const controls = {
    button: { title: 'Button', about: 'A button that runs an action. The call returns true when it is pressed.',
        code: `if ui.Button("Save") {\n    save()\n}\n\nif ui.Button("Cancel", tokens = ButtonTokens { Fill = .Plain }) {\n    close()\n}`,
        tokens: [fill, ...base, height, ['Pad', 'i32', 'Horizontal padding.'], ['Effect', 'Effect', 'Animation on press: .None, .Light, .Wave, .Burst, .Fold or .Hold.']] },
    switch: { title: 'Switch', about: 'Turns a setting on or off immediately. In a form that has a submit button, use Checklist.',
        code: `ui.Switch("Wi-Fi", &settings.Wifi)`, tokens: [['On', 'Fill', 'Color when the switch is on.'], ['Slant', 'i32', '1 for the slanted shape, 0 for a rectangle.']] },
    slider: { title: 'Slider', about: 'Selects a number in a range. The arrow keys change it by one step.',
        code: `ui.Slider("Volume", &volume, low = 0, high = 100)`, tokens: [fill, ['Thick', 'i32', 'Thickness of the track.'], ['Slant', 'i32', '1 for the slanted handle, 0 for a rectangle.']] },
    field: { title: 'Field', about: 'A single line text input. The check function validates the text while the user types, and its result is shown as an error message.',
        code: `ui.Field("Email", &mail, check = fn(value String) String {\n    if text.Contains(value, "@") return ""\n    "It needs an @"\n})`, tokens: [...base, height, ['Line', 'i32', 'Thickness of the bottom line.']] },
    segments: { title: 'Choice', about: 'Selects one option from a short list shown in a row. For more than five options, use Menu.',
        code: `ui.Choice(&period, ["Day", "Week", "Month", "Year"])`, tokens: [fill, height, ['Slant', 'i32', '1 for slanted segments, 0 for rectangles.']] },
    check: { title: 'Checklist', about: 'A list of items with a checkbox each. The progress bar shows how many are checked.',
        code: `for &task in tasks {\n    ui.Check(task.Name, &task.Done)\n}\nui.Progress(done, len(tasks))`, tokens: [fill, ...base] },
    tabs: { title: 'Tabs', about: 'Switches between pages in the same area. The left and right arrow keys move between tabs.',
        code: `ui.Tabs(&page, ["Profile", "Team", "Billing"])\nmatch page {\n    0: profile(&ui)\n    1: team(&ui)\n    _: billing(&ui)\n}`, tokens: [fill, ...base, height] },
    menu: { title: 'Menu', about: 'A button that opens a list of actions. Escape closes the list and returns the focus to the button.',
        code: `if ui.Menu("Sort by " + order) {\n    for name in ["name", "date", "size"] {\n        if ui.Item("Sort by " + name) { order = name }\n    }\n}`, tokens: [fill, ...base, height] },
    search: { title: 'Command search', about: 'A list of commands with a search field that filters them.',
        code: `if const command = ui.Search(&words, commands) {\n    run(command)\n}`, tokens: [...base, ['Row', 'i32', 'Height of each row.']] },
    calendar: { title: 'Calendar', about: 'Selects a date. The arrow keys move between days.',
        code: `ui.Calendar(&date, month = .January, year = 2027)`, tokens: [fill, ...base, ['Day', 'i32', 'Size of each day.']] },
    table: { title: 'Table', about: 'Shows data in rows and columns. Press a column header to sort by that column.',
        code: `ui.Table(goods, columns = [\n    Column { Name = "Item" },\n    Column { Name = "Price" Right = true },\n    Column { Name = "Left" Right = true },\n])`, tokens: [['Row', 'i32', 'Height of each row.'], ['Line', 'i32', 'Thickness of the line between rows.']] },
    chart: { title: 'Chart', about: 'A bar chart. Press a bar to show its value.',
        code: `ui.Bars(&day, orders, names = ["M", "T", "W", "T", "F", "S", "S"])`, tokens: [fill, ...base, ['Gap', 'i32', 'Space between the bars.']] },
    toast: { title: 'Message', about: 'A temporary notification. Screen readers announce it.',
        code: `if ui.Button("Copy link") {\n    copy(link)\n    ui.Message("Link copied")\n}`, tokens: [...base, ['Stay', 'i32', 'Duration in milliseconds.']] },
};
export const guides = {
    '': { title: 'Start', parts: [
        ['', 'In Foundation UI a window is a function that declares its components. It runs again each time the window needs an update.'],
        ['Make a window', 'Each component is a function call. Pass the values it can change with <code>&amp;</code>.', `import foundation.ui\n\nfn main() void {\n    var many = 1\n    ui.Run("Your order", fn(&ui ui.Window) void {\n        ui.Text("Coffee beans, 250 g")\n        ui.Stepper("Bags", &many, low = 1, high = 9)\n        if ui.Button("Buy for " + money(many * 12)) {\n            order(many)\n        }\n    })\n}`],
        ['Run it', 'This command opens the window on Linux, Windows and macOS. For the web, see <a href="/ui/docs/web/">Web output</a>.', `foundationc run app.fn`]] },
    themes: { title: 'Themes and tokens', parts: [
        ['', 'A token is a style value of a component, such as its color or its height. A theme sets the default value of the tokens.'],
        ['Set a theme', 'The theme applies to every component in the window.', `const night = Theme {\n    Accent = 0xFF5FA2\n    Surface = 0x2D2632\n    Text = 0xFDF4F8\n    Radius = 3\n    Cut = 12\n}\nui.Use(night)`],
        ['Override tokens', 'Pass the tokens you want to change. The others keep the value of the theme.', `ui.Button("Send", tokens = ButtonTokens { Height = 72 Cut = .Some(30) })`]] },
    effects: { title: 'Effects', parts: [
        ['', 'An effect is the animation a component plays when it is pressed. You set it with the <code>Effect</code> token, on one component or in the theme.'],
        ['Available effects', '<code>.Light</code> is a highlight under the pointer. <code>.Wave</code> is a ripple from the point you press. <code>.Burst</code> breaks the button into pieces. <code>.Fold</code> flips the button to show a result. <code>.Hold</code> asks for a press of one second before it runs the action.', `ui.Button("Delete", tokens = ButtonTokens { Effect = .Hold })`],
        ['Reduced motion', 'If the system is set to reduce motion, these animations are disabled. <code>.Hold</code> still asks for the long press.']] },
    own: { title: 'Custom components', parts: [
        ['', 'You can extend a component to add your own styles or behavior.'],
        ['Add styles', 'Define an enum for the styles and a function that returns the tokens of each one.', `enum BuyStyle {\n    Calm\n    Loud\n}\n\nfn buyTokens(style BuyStyle) ButtonTokens {\n    match style {\n        Calm: ButtonTokens { Height = 48 }\n        Loud: ButtonTokens { Fill = .Own(0xCF430C) Effect = .Burst Height = 64 }\n    }\n}`],
        ['Extend Button', '<code>delegate</code> uses the functions of <code>Button</code> for everything you do not define.', `struct BuyButton implements Component {\n    base Button\n    delegate base as Component\n}`]] },
    web: { title: 'Web output', parts: [
        ['', 'There are two ways to use Foundation UI on the web. The code of the window is the same for both.'],
        ['With Vite', 'Components compile to HTML elements and tokens compile to CSS variables. Search engines and screen readers can read the page, and you can style it with your own CSS.', `import { Order } from './order.fn'\n\nOrder(document.querySelector('#order'))`],
        ['With WebAssembly', 'The window is drawn on a canvas. Use it for full page apps or for interfaces in a 3D scene, like the <a href="/ui/#carousel">Strata UI example</a>.', `foundationc build app.fn --target wasm`]] },
    games: { title: 'Strata UI', parts: [
        ['', '<a href="/strata/">Strata</a> is my toolkit for 3D games. Strata UI is its package for game interfaces. It extends the components of Foundation UI and draws them in 3D.'],
        ['Extend a component', 'Use <code>StrataButton</code> as the base for the buttons of your game.', `struct NightmareButton implements Component {\n    base StrataButton\n    delegate base as Component\n}`]] },
};
