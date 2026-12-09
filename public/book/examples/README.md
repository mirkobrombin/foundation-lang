# The preview application

The project saves a bounded UTF-8 input to a queue file and writes the first line as a preview. Run the following in the directory that contains this README. Use the Foundation SDK 1.2.0 and the platform build tools from its installation guide.

```sh
foundationc package resolve render
foundationc package resolve preview
foundationc test render
foundationc build preview -o preview-cli
printf 'My first preview\nHere is the body of the document.\n' > sample.txt
./preview-cli submit sample.txt sample.preview
./preview-cli run sample.preview
cat sample.preview; printf '\n'
```

Use a fresh output name each time you submit. `run` accepts a second queued output path and assigns the jobs to separate workers. `cancel OUTPUT` removes a queued snapshot. The application stores each snapshot next to its eventual output as `OUTPUT.pending`. Use paths in a directory you control and run one command invocation at a time against that directory. The output contains the preview bytes without an added newline.

To use the C11 backend, add `--backend c` to the build command. On Windows choose an output name ending in `.exe` and use the equivalent PowerShell filesystem commands.

| Chapter | Starting point |
| --- | --- |
| 5 | [Hello](checkpoints/05-hello.fn) and [the first preview](checkpoints/05-first-preview.fn) |
| 6 | [Typed filesystem errors](checkpoints/06-errors.fn) |
| 7 | [Ownership](checkpoints/07-ownership.fn) and the [rejected move](checkpoints/07-use-after-move.fn) |
| 8 | [The state machine](checkpoints/08-state.fn) |
| 9 | [Renderer package](render/src/preview.fn) and [its tests](render/tests/preview_test.fn) |
| 10 | [CLI and worker tasks](preview/src/main.fn) |
| 11 | [Service composition](checkpoints/11-services.fn) and the [missing provider](checkpoints/11-missing-provider.fn) |
| 12 and 14 | [Queued snapshots and recovery](preview/src/jobs.fn) |
| 13 | [Native adapter](checkpoints/13-native.fn) and [C implementation](checkpoints/13-native.c) |
| 15 | [Current rules for the ticket exercise](preview/src/jobs.fn) |
| 16 | [Checked addition](checkpoints/16-checked-add.fn) |

The two files named `07-use-after-move.fn` and `11-missing-provider.fn` are negative examples. Use `foundationc check` for the move and `foundationc emit-app-plan` for the missing provider, following chapters 7 and 11.

The first edition links to the [Foundation Language 1 specification](https://github.com/mirkobrombin/foundation-lang/blob/v1.2.0/docs/language.md) for the full contracts behind the examples.
