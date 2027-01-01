# `std.cli`

`std.cli` reads a command line with commands, options and arguments, and writes its help.

```foundation
import std.cli

fn main(args [String]) i32 {
    var tool = cli.New("greet", "Says hello")
    tool.Version("1.0.0")
    tool.Flag(cli.Flag { Name = "times" Short = "n" Help = "How often" Kind = .Integer Default = "1" })
    tool.Argument(cli.Argument { Name = "name" Help = "Who to greet" })
    match tool.Parse(args) {
        Run(given): {
            const times = given.Integer("times") else { 1 }
            for turn in 0..times { print("hello " + given.Text("name")) }
            0
        }
        Show(written): {
            print(written)
            0
        }
        Wrong(reason): {
            print(reason)
            2
        }
    }
}
```

`Command` adds a command inside another one, and `Given.Command` tells which was chosen. An option can
have a default, a list of choices and the name of an environment variable. `--help` and `--version`
give `Show`. A word that is not known gives `Wrong`, with the nearest one when there is one.

`Completion` writes the completion script for a shell.
