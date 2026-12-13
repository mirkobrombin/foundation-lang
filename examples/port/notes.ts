interface Note {
    id: string;
    body: string;
    published: boolean;
}

function show(note: Note): string {
    let status = "Draft";
    if (note.published) {
        status = "Published";
    }
    return "#" + note.id + " [" + status + "] " + note.body;
}

function split(line: string): [string, string] {
    const space = line.indexOf(" ");
    if (space < 0) {
        return [line, ""];
    }
    return [line.slice(0, space), line.slice(space + 1)];
}

function command(notes: Note[], line: string): string {
    const [verb, args] = split(line);
    if (verb === "write" && args) {
        const note = {
            id: String(notes.length + 1),
            body: args,
            published: false,
        };
        notes.push(note);
        return show(note);
    }
    if (verb === "list") {
        if (!notes.length) {
            return "No notes.";
        }
        const rows: string[] = [];
        for (const note of notes) {
            rows.push(show(note));
        }
        return rows.join("\n");
    }

    const [id, body] = split(args);
    if (!["read", "edit", "publish"].includes(verb) ||
        !id || (verb === "edit" && !body)) {
        return "Usage: write TEXT | list | read ID | edit ID TEXT | publish ID";
    }

    for (const note of notes) {
        if (note.id !== id) {
            continue;
        }
        if (verb === "edit") {
            note.body = body;
            note.published = false;
        } else if (verb === "publish") {
            if (note.published) {
                return "Already published.";
            }
            note.published = true;
        }
        return show(note);
    }
    return "Note not found.";
}

async function main() {
    const readline = await import("node:readline");
    const input = readline.createInterface({input: process.stdin});
    const notes: Note[] = [];
    for await (const line of input) {
        console.log(command(notes, line));
    }
}

if (typeof process !== "undefined") {
    main();
}
