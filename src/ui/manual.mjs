const base = [['Radius', 'Option<i32>', 'Corner radius. The default comes from the theme.'], ['Cut', 'Option<i32>', 'Size of the cut corner. 0 disables it.']];
const fill = ['Fill', 'Fill', 'Background color: .Accent, .Plain or .Own(ui.Rgb(0xCF430C)).'];
const height = ['Height', 'Option<i32>', 'Minimum height. Use at least 44 for touch screens.'];
const buttonTokens = [fill, ...base, ['Height', 'i32', 'Minimum height. Use at least 44 for touch screens.'], ['Pad', 'i32', 'Horizontal padding.'], ['Deep', 'i32', 'Thickness of the side, for a button that looks like a block. 0 disables it.'], ['Effect', 'Effect', 'Animation on press: .None, .Light, .Wave, .Burst, .Fold or .Hold.']];
const controlTokens = [fill, ...base, height];
export const controls = {
    button: { title: 'Button', about: 'A button that runs an action. The call returns true when it is pressed.',
        code: `if screen.Button("Save") {\n    save()\n}\n\nif screen.Add(ui.Button {\n    Label = "Cancel"\n    Tokens = ui.ButtonTokens { Fill = .Plain }\n}) {\n    close()\n}`,
        tokens: buttonTokens },
    switch: { title: 'Switch', about: 'Turns a setting on or off immediately. In a form that has a submit button, use Checklist.',
        code: `discard screen.Switch("Wi-Fi", &settings.Wifi)`, tokens: [fill] },
    slider: { title: 'Slider', about: 'Selects a number in a range. The arrow keys change it by one.',
        code: `discard screen.Slider("Volume", &app.Volume, 0, 100)`, tokens: [fill] },
    field: { title: 'Field', about: 'A single line text input. The call returns true when the text changes. Set Wrong to mark the text as an error.',
        code: `const mail = ui.Field {\n    Label = "Email"\n    Hint = "you@example.com"\n    Wrong = !text.Contains(app.Mail, "@")\n}\ndiscard mail.Draw(&screen, &app.Mail)`, tokens: [...base, height] },
    segments: { title: 'Choice', about: 'Selects one option from a short list shown in a row. For more than five options, use Menu.',
        code: `discard screen.Choice("Period", ["Day", "Week", "Month", "Year"], &app.Period)`, tokens: [fill, height, base[0]] },
    check: { title: 'Checklist', about: 'A list of items with a checkbox each. The progress bar shows how many are checked.',
        code: `discard screen.Check("Passport", &app.Passport)\ndiscard screen.Check("Tickets", &app.Tickets)\nscreen.Progress("Before the trip", done * 50)`, tokens: controlTokens },
    tabs: { title: 'Tabs', about: 'Switches between pages in the same area. End closes the page of the tab.',
        code: `discard screen.Tabs("Account", ["Profile", "Team", "Billing"], &app.Page)\nmatch app.Page {\n    0: { profile(&screen) }\n    1: { team(&screen) }\n    _: { billing(&screen) }\n}\nscreen.End()`, tokens: [] },
    menu: { title: 'Menu', about: 'A button that opens a list of actions. Escape closes the list. The call returns the action that was chosen.',
        code: `const names = ["Sort by name", "Sort by date", "Sort by size"]\nconst chosen = screen.Menu(names[app.Order], names, &app.Open)\nmatch chosen {\n    None: {}\n    Some(index): { app.Order = index }\n}`, tokens: [] },
    search: { title: 'Command search', about: 'A list of commands with a search field that filters them.',
        code: `discard screen.Field("Search", "Search a command", &app.Words)\nfor name in commands {\n    if text.Contains(name, app.Words) {\n        screen.Key(name)\n        if screen.Item(name, "") { run(name) }\n    }\n}`, tokens: [] },
    calendar: { title: 'Calendar', about: 'Selects a date. The call takes the place of day 1 in the week, and the number of days.',
        code: `const week = ["M", "T", "W", "T", "F", "S", "S"]\ndiscard screen.Calendar("January 2027", week, 4, 31, &app.Day)`, tokens: [] },
    table: { title: 'Table', about: 'Shows data in rows and columns. Press a column header to sort by that column.',
        code: `screen.Table("Goods")\nscreen.TableRow()\nif screen.Head("Item", app.Column == 0) { app.Column = 0 }\nif screen.Head("Price", app.Column == 1) { app.Column = 1 }\nscreen.End()\nfor item in goods {\n    screen.TableRow()\n    screen.Cell(item.Name)\n    screen.Cell(item.Price)\n    screen.End()\n}\nscreen.End()`, tokens: [] },
    chart: { title: 'Chart', about: 'A bar chart. Press a bar to show its value.',
        code: `discard screen.Bars("Orders", ["M", "T", "W"], [42, 68, 51], &app.Day)`, tokens: [] },
    toast: { title: 'Message', about: 'A temporary notification. Screen readers announce it.',
        code: `if screen.Button("Copy link") {\n    app.Message = "Link copied"\n    screen.Start("message", 2200)\n}\nif screen.Elapsed("message") { app.Message = "" }\nscreen.Message(app.Message)`, tokens: [] },
};
export const guides = {
    '': { title: 'Start', parts: [
        ['', 'In Foundation UI a program is a struct with its values and a function that draws them. The function runs again each time something changes.'],
        ['Make a program', 'Each component is a function call. Pass the values it can change with <code>&amp;</code>. A button returns <code>true</code> when somebody presses it.', `package order\n\nimport foundation.ui\nimport std.format\n\nstruct Order {\n    many i32\n}\n\nfn draw(&order Order, &screen ui.Screen) void {\n    screen.Card("Your order")\n    screen.Text("Bags: " + format.I32(order.many))\n    if screen.Button("One more") { order.many += 1 }\n    screen.End()\n}\n\nfn Main() void {\n    ui.Mount<Order>("#order", Order { many = 1 }, draw)\n}`],
        ['Run it', 'This program goes on a web page, in the element with the id <code>order</code>. See <a href="/ui/docs/web/">Web output</a>.']] },
    themes: { title: 'Themes and tokens', parts: [
        ['', 'A token is a style value of a component, such as its color or its height. The look of the screen sets the default value of the tokens.'],
        ['Set a look', 'The look applies to every component on the screen. Without one, the components use the colors of Foundation and follow the light or dark setting of the system.', `screen.Look = ui.Look {\n    Accent = ui.Rgb(0xB84300)\n    OnAccent = ui.Rgb(0xFFFFFF)\n    Surface = ui.Rgb(0xFFFAF6)\n    Text = ui.Rgb(0x331503)\n    Line = ui.Rgb(0xECD2C0)\n    Radius = 22\n    Cut = 0\n}`],
        ['Override tokens', 'Set the tokens you want to change. The others keep the value of the look.', `discard screen.Add(ui.Button {\n    Label = "Send"\n    Tokens = ui.ButtonTokens { Height = 72 Cut = .Some(30) }\n})`]] },
    effects: { title: 'Effects', parts: [
        ['', 'An effect is the animation a button plays when it is pressed. You set it with the <code>Effect</code> token.'],
        ['Available effects', '<code>.Light</code> is a highlight under the pointer. <code>.Wave</code> is a ripple from the point you press. <code>.Burst</code> breaks the button into pieces. <code>.Fold</code> flips the button to show a result. <code>.Hold</code> asks for a press of one second before it runs the action.', `discard screen.Add(ui.Button {\n    Label = "Delete"\n    Tokens = ui.ButtonTokens { Effect = .Hold }\n})`],
        ['Reduced motion', 'If the system is set to reduce motion, these animations are disabled. <code>.Hold</code> still asks for the long press.']] },
    own: { title: 'Custom components', parts: [
        ['', 'You can extend a component to add your own styles or behavior.'],
        ['Add styles', 'Define an enum for the styles and a function that returns the tokens of each one.', `enum BuyStyle {\n    Calm\n    Loud\n}\n\nfn buyTokens(style BuyStyle) ui.ButtonTokens {\n    match style {\n        Calm: ui.ButtonTokens { Height = 48 }\n        Loud: ui.ButtonTokens {\n            Fill = .Own(ui.Rgb(0xCF430C))\n            Effect = .Burst\n            Height = 64\n        }\n    }\n}`],
        ['Extend Button', '<code>delegate</code> uses the functions of <code>Button</code> for everything you do not define. <code>screen.Add</code> draws the component.', `struct BuyButton implements ui.Component {\n    base ui.Button\n    delegate base as ui.Component\n}`]] },
    web: { title: 'Web output', parts: [
        ['', 'With the Vite plugin, components become HTML elements and tokens become CSS variables. Search engines and screen readers can read the page, and you can style it with your own CSS.'],
        ['Mount a program', 'Give <code>Mount</code> a CSS selector, the first values and the function that draws them.', `fn Main() void {\n    ui.Mount<Order>("#order", newOrder(), draw)\n}`],
        ['Make the HTML ahead of time', 'This function returns the HTML of the same program. A page can contain it before its scripts run.', `fn Html() String {\n    var session = ui.NewSession<Order>(newOrder(), false, draw)\n    session.Html()\n}`],
        ['Style it with CSS', '<code>Key</code> gives the next component a <code>data-key</code> attribute, which you can select in your CSS.', `screen.Key("total")\nscreen.Status("$39")`]] },
    window: { title: 'Windows and canvas', parts: [
        ['', 'The package <code>foundation.ui.window</code> shows a program in a window on Linux, Windows and macOS. Compiled to WebAssembly, the same program runs on the canvas of a web page. You can use the one below.'],
        ['Open a window', 'Give <code>Run</code> the title, the size, the first values and the function that draws them. It returns when the window closes, with the last values.', `import foundation.ui\nimport foundation.ui.window\n\n@target(hosted)\nfn main() i32 {\n    match window.Run<Order>("Your order", 480, 420, $newOrder(), draw) {\n        Ok(last): { return 0 }\n        Err(error): {\n            print(error.Words)\n            return 1\n        }\n    }\n}`],
        ['Show it on a canvas', 'For a web page, export a function named <code>foundation_page</code> and call <code>window.Page</code> in it. One source can have both functions.', `@target(freestanding)\nextern c fn Page() void as foundation_page {\n    window.Page<Order>(newOrder(), draw)\n}`],
        ['Build the page', 'The script of the SDK writes the WebAssembly file and the JavaScript that shows it. It needs Clang and wasm-ld 21 or newer.', `sh providers/window/web/build.sh PROJECT FOLDER`],
        ['Choose between HTML and canvas', 'Screen readers and search engines cannot read a canvas, and a phone does not open its keyboard on it. For a web page use the <a href="/ui/docs/web/">HTML output</a>. Use the canvas when the page has to look the same as the window.'],
        ['Current limits', 'Windows and canvases show Latin letters only. The keyboard writes at the end of a field and does not move between components. Text cannot be selected.']] },
    games: { title: 'Strata UI', parts: [
        ['', '<a href="/strata/">Strata</a> is my toolkit for 3D games. Strata UI is its package for game interfaces. It extends the components of Foundation UI and draws them in 3D.'],
        ['Extend a component', 'Use <code>StrataButton</code> as the base for the buttons of your game.', `struct NightmareButton implements ui.Component {\n    base StrataButton\n    delegate base as ui.Component\n}`]] },
};
