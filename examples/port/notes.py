import sys
from dataclasses import dataclass


@dataclass
class Note:
    id: str
    body: str
    published: bool = False

    def show(self):
        status = "Draft"
        if self.published:
            status = "Published"
        return f"#{self.id} [{status}] {self.body}"


def command(notes, line):
    verb, _, args = line.partition(" ")
    if verb == "write" and args:
        note = Note(str(len(notes) + 1), args)
        notes.append(note)
        return note.show()

    if verb == "list":
        if not notes:
            return "No notes."
        rows = []
        for note in notes:
            rows.append(note.show())
        return "\n".join(rows)

    key, _, body = args.partition(" ")
    if (verb not in ("read", "edit", "publish")
            or not key or (verb == "edit" and not body)):
        return "Usage: write TEXT | list | read ID | edit ID TEXT | publish ID"

    for note in notes:
        if note.id != key:
            continue
        if verb == "edit":
            note.body = body
            note.published = False
        elif verb == "publish":
            if note.published:
                return "Already published."
            note.published = True
        return note.show()

    return "Note not found."


def main():
    notes = []
    for line in sys.stdin:
        print(command(notes, line.rstrip("\n")))


if __name__ == "__main__":
    main()
