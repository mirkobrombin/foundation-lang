use std::io::{self, BufRead};

struct Note {
    id: String,
    body: String,
    published: bool,
}

impl Note {
    fn show(&self) -> String {
        let status = if self.published {
            "Published"
        } else {
            "Draft"
        };
        format!("#{} [{}] {}", self.id, status, self.body)
    }
}

fn command(notes: &mut Vec<Note>, line: &str) -> String {
    let (verb, args) = line.split_once(' ').unwrap_or((line, ""));
    if verb == "write" && !args.is_empty() {
        let note = Note {
            id: (notes.len() + 1).to_string(),
            body: args.to_owned(),
            published: false,
        };
        let row = note.show();
        notes.push(note);
        return row;
    }
    if verb == "list" {
        if notes.is_empty() {
            return "No notes.".to_owned();
        }
        let mut rows = Vec::new();
        for note in notes {
            rows.push(note.show());
        }
        return rows.join("\n");
    }

    let (id, body) = args.split_once(' ').unwrap_or((args, ""));
    if !matches!(verb, "read" | "edit" | "publish")
        || id.is_empty()
        || (verb == "edit" && body.is_empty())
    {
        return "Usage: write TEXT | list | read ID | edit ID TEXT | publish ID".to_owned();
    }

    for note in notes {
        if note.id != id {
            continue;
        }
        match verb {
            "edit" => {
                note.body = body.to_owned();
                note.published = false;
            }
            "publish" => {
                if note.published {
                    return "Already published.".to_owned();
                }
                note.published = true;
            }
            _ => {}
        }
        return note.show();
    }
    "Note not found.".to_owned()
}

fn main() -> io::Result<()> {
    let mut notes = Vec::new();
    for line in io::stdin().lock().lines() {
        println!("{}", command(&mut notes, &line?));
    }
    Ok(())
}
