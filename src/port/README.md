# Notes CLI

Port the command-line notebook on the left to Foundation. Keep the commands and output identical. Pick Go, JavaScript, TypeScript, Rust or Python in the language menu. The left terminal runs the selected program. Try typing `write Call Ada` at the prompt.

## Try a session

```text
$ write Call Ada
#1 [Draft] Call Ada
$ publish 1
#1 [Published] Call Ada
$ edit 1 Call Ada tomorrow
#1 [Draft] Call Ada tomorrow
$ read 1
#1 [Draft] Call Ada tomorrow
$ list
#1 [Draft] Call Ada tomorrow
```

Each new note gets a numeric ID. Publishing twice should print `Already published.` Editing a published note puts it back in Draft. Publishing changes its local status only.

## Finish the port

Open the source tab beside this README to inspect the original. Edit **notes.fn** on the right. Press **Run** or **Ctrl+Enter** and select a diagnostic to jump to its line. Use **Docs** to open the language reference in another tab.

The starter has two compiler errors and a rule that produces the wrong output. **Hint** explains the next problem. **Solution** loads a working port. **Reset** restores the starter code and keeps your notes.

After a successful build, either terminal sends the same command to both programs. Compare the output, including the ten checks that run on every build.

## Terminal shortcuts

Use the up and down arrows for command history, Tab to complete a command, and Ctrl+L to clear the screen. Type `help` for the command list. The browser stores your code and note history locally, including earlier versions. Type `erase` and confirm to delete the notebook.

## Run outside the browser

**Save** downloads the Foundation code with its standard input loop. Start the program in a terminal and type the commands above.

```sh
foundationc run notes.fn
```

The native program keeps notes in memory until you exit. The web editor sends Foundation source to the local compiler. Both programs process your notes in the browser.
