package main

import (
    "strings"
    "syscall/js"
)

func main() {
    js.Global().Set("note", js.FuncOf(func(_ js.Value, args []js.Value) any {
        var notes []Note
        var output string
        for _, line := range strings.Split(args[0].String(), "\n") {
            output = command(&notes, line)
        }
        return output
    }))
    select {}
}
