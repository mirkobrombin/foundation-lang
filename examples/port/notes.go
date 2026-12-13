package main

import (
    "strconv"
    "strings"
)

type Note struct {
    ID string
    Body string
    Published bool
}

func (n Note) String() string {
    status := "Draft"
    if n.Published {
        status = "Published"
    }
    return "#" + n.ID + " [" + status + "] " + n.Body
}

func command(notes *[]Note, line string) string {
    verb, args, _ := strings.Cut(line, " ")
    if verb == "write" && args != "" {
        id := strconv.Itoa(len(*notes) + 1)
        n := Note{ID: id, Body: args}
        *notes = append(*notes, n)
        return n.String()
    }
    if verb == "list" {
        if len(*notes) == 0 {
            return "No notes."
        }
        var rows []string
        for _, n := range *notes {
            rows = append(rows, n.String())
        }
        return strings.Join(rows, "\n")
    }

    id, body, _ := strings.Cut(args, " ")
    if (verb != "read" && verb != "publish" && verb != "edit") ||
        id == "" || (verb == "edit" && body == "") {
        return "Usage: write TEXT | list | read ID | edit ID TEXT | publish ID"
    }

    for i := range *notes {
        n := &(*notes)[i]
        if n.ID != id {
            continue
        }
        switch verb {
        case "edit":
            n.Body = body
            n.Published = false
        case "publish":
            if n.Published {
                return "Already published."
            }
            n.Published = true
        }
        return n.String()
    }
    return "Note not found."
}
