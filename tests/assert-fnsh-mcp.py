import fcntl
import json
import os
from pathlib import Path
import pty
import select
import shutil
import subprocess
import sys
import termios
import time


fnsh = Path(sys.argv[1]).absolute()
directory = Path(sys.argv[2]).absolute()
if len(sys.argv) > 3:
    compiler, mcp, sources, reference = map(Path, sys.argv[3:])
    sdk = directory / "sdk"
    bin_dir = sdk / "bin"
    bin_dir.mkdir(parents=True, exist_ok=True)
    for source, target in [
        (fnsh, bin_dir / "fnsh"),
        (compiler, bin_dir / "foundationc"),
        (mcp, bin_dir / "foundation-mcp"),
    ]:
        target.unlink(missing_ok=True)
        try:
            os.link(source, target)
        except OSError:
            shutil.copy2(source, target)
    for source, target in [
        (sources / "std", sdk / "std"),
        (sources / "foundation", sdk / "foundation"),
    ]:
        shutil.copytree(source, target, dirs_exist_ok=True)
    for source, target in [
        (sources / "docs/fnsh.md", sdk / "docs/fnsh.md"),
        (sources / "tools/fnsh/src/prelude.fn", sdk / "share/foundation/fnsh/prelude.fn"),
        (reference, sdk / "share/foundation/mcp/reference.txt"),
    ]:
        target.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(source, target)
    library = Path("libexec/foundation/foundation-llvm.so")
    if (compiler.parent / library).exists():
        (sdk / library).parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(compiler.parent / library, sdk / library)
    fnsh = bin_dir / "fnsh"
system = directory / "system" / "fnsh"
user = directory / "user" / "fnsh"
dropins = system / "config.d"
dropins.mkdir(parents=True, exist_ok=True)
user.mkdir(parents=True, exist_ok=True)
(system / "config.fn").write_text(
    'fn fnshConfigure() void { print("system") }\n'
)
(dropins / "20-last.fn").write_text(
    'fn fnshConfigure() void { print("20") }\n'
)
(dropins / "10-first.fn").write_text(
    'fn fnshConfigure() void { print("10") }\n'
)
(user / "config.fn").write_text(
    'fn fnshConfigure() void { print("user") }\n'
)
env = dict(os.environ, XDG_CONFIG_HOME=str(user.parent), XDG_CONFIG_DIRS=str(system.parent))
env.update(TMPDIR=str(directory), TMP=str(directory), TEMP=str(directory),
           FOUNDATION_FNSH_MCP_WORKERS="2")
master, slave = pty.openpty()


def attach_terminal():
    os.setsid()
    fcntl.ioctl(slave, termios.TIOCSCTTY, 0)
    os.close(slave)


with subprocess.Popen(
    [fnsh, "--mcp"], cwd=directory, env=env,
    stdin=subprocess.PIPE, stdout=subprocess.PIPE, bufsize=0,
    pass_fds=(slave,), preexec_fn=attach_terminal,
) as server:
    os.close(slave)
    sequence = 0

    def send(method, params=None, *, notification=False):
        global sequence
        message = {"jsonrpc": "2.0", "method": method}
        if params is not None:
            message["params"] = params
        if not notification:
            sequence += 1
            message["id"] = sequence
        server.stdin.write(json.dumps(message).encode() + b"\n")
        server.stdin.flush()
        return sequence

    def receive(expected):
        assert select.select([server.stdout], [], [], 40)[0], "no MCP response"
        line = server.stdout.readline()
        assert line, "MCP server closed stdout"
        response = json.loads(line)
        assert response["id"] == expected, response
        return response["result"]

    def call(**arguments):
        return receive(send("tools/call", {"name": "fnsh_run", "arguments": arguments}))

    def run(**arguments):
        result = call(**arguments)
        assert not result["isError"], result
        return result["structuredContent"]

    try:
        tools = receive(send("tools/list"))["tools"]
        assert any(tool["name"] == "fnsh_run" for tool in tools)
        output = run(source="const item = 41")
        assert output["stdout"]["text"] == "system\n10\n20\nuser\n", output
        output = run(source="item + 1")
        assert output["stdout"]["text"] == "42\n", output
        output = run(source="shellMode()")
        assert output["stdout"]["text"] == "mcp\n", output
        output = run(source="interactive() || login()")
        assert output["stdout"]["text"] == "false\n", output
        run(source="""fn resultProbe(ok bool) Result<i32, String> {
            if ok return .Ok(73)
            .Err("missing")
        }""")
        output = run(source="resultProbe(true)")
        assert output["stdout"]["text"] == "73\n" and not output["stderr"]["text"], output
        output = run(source="resultProbe(false)")
        assert output["stderr"]["text"] == "error: missing\n" and not output["stdout"]["text"], output
        probe = 'import os\ntry:\n    os.open("/dev/tty", os.O_RDONLY)\nexcept OSError:\n    exit(0)\nexit(1)'
        output = run(source=f"run({json.dumps(sys.executable)}, [\"-c\", {json.dumps(probe)}])")
        assert output["status"] == 0, output
        output = run(source='run("printf", ["bare\\n"])')
        assert output["stdout"]["text"] == "bare\n0\n", output
        result = call(source="const wrong String = 4")
        assert result["isError"] and "FDN" in result["structuredContent"]["stderr"]["text"], result
        output = run(source='discard run("cat", [])', stdin="request payload\n")
        assert output["stdout"]["text"] == "request payload\n", output
        output = run(source='discard run("cat", [])')
        assert output["stdout"]["text"] == "", output
        output = run(source="readStdin()", stdin="Foundation")
        assert output["stdout"]["text"] == "Foundation\n", output
        output = run(source='runFor("sleep", ["30"], 50)')
        assert output["status"] == 124 and output["completed"], output
        output = run(source="""fn captureSmoke() String {
            const output = captureOutput("printf", ["captured"]) else { return "error" }
            text.Copy(output.stdout)
        }""")
        output = run(source="captureSmoke()")
        assert output["stdout"]["text"] == "captured\n", output
        output = run(source='setEnv("FNSH_SAVED", "kept")')
        output = run(source='discard run("printenv", ["FNSH_SAVED"])')
        assert output["stdout"]["text"] == "kept\n", output
        output = run(source='unsetEnv("FNSH_SAVED")')
        output = run(source='discard run("printenv", ["FNSH_SAVED"])')
        assert output["status"] == 1, output
        output = run(source='discard writeText("match-b", "b")\ndiscard appendText("match-b", "2")')
        assert (directory / "match-b").read_text() == "b2"
        (directory / "match-a").write_text("a")
        output = run(source="""fn firstMatch() String {
            const matches = glob("match-[ab]") else { return "error" }
            var ordered = matches
            match ordered.PopFront() {
                None: "missing"
                Some(value): value
            }
        }""")
        output = run(source="firstMatch()")
        assert output["stdout"]["text"] == "match-a\n", output
        output = run(source="""fn pipelineSmoke() String {
            const opened = openCommand("printf", ["pipe input"]) else { return "first" }
            const consumer = openCommand("wc", ["-c"]) else { return "second" }
            var commands = collections.NewQueue<own process.Command>()
            commands.Enqueue($opened)
            commands.Enqueue($consumer)
            const result = capturePipeline($commands) else { return "capture" }
            "ten" if text.Contains(result.Stdout, "10") else text.Copy(result.Stdout)
        }""")
        output = run(source="pipelineSmoke()")
        assert output["stdout"]["text"] == "ten\n", output
        output = run(source='discard run("printenv", ["FNSH_TEST"])', env={"FNSH_TEST": "temporary"})
        assert output["stdout"]["text"] == "temporary\n", output
        output = run(source='discard run("printenv", ["FNSH_TEST"])')
        assert output["status"] == 1, output
        output = run(source='discard run("printf", ["12345678"])', maxOutputBytes=4)
        assert output["stdout"]["truncated"], output
        assert Path(output["stdout"]["path"]).read_text() == "12345678", output
        started = run(source='discard run("sleep", ["30"])', background=True)
        assert any(job["jobId"] == started["jobId"] for job in run(action="list")["jobs"])
        stopped = call(action="stop", jobId=started["jobId"], timeoutMs=10000)
        assert stopped["structuredContent"]["cancelled"], stopped
        timed = call(source='discard run("sleep", ["30"])', timeoutMs=100)
        assert timed["structuredContent"]["timedOut"], timed
        assert not timed["structuredContent"]["sessionReset"], timed
        output = run(source="item + 1")
        assert output["stdout"]["text"] == "42\n", output
        marker = directory / "cancel-started"
        marker.unlink(missing_ok=True)
        cancelling = send("tools/call", {"name": "fnsh_run", "arguments": {
            "source": 'discard writeText("cancel-started", "ready")\ndiscard run("sleep", ["30"])',
        }})
        deadline = time.monotonic() + 10
        while not marker.exists() and time.monotonic() < deadline:
            time.sleep(0.01)
        assert marker.exists(), "cancellation never reached the running block"
        send("notifications/cancelled", {"requestId": cancelling}, notification=True)
        output = run(source="item + 1")
        assert output["stdout"]["text"] == "42\n", output
        reset = run(source='print("again")')
        assert reset["stdout"]["text"].endswith("again\n"), reset

        first = directory / "first"
        first.mkdir(exist_ok=True)
        marker = first / "parallel-started"
        marker.unlink(missing_ok=True)
        run(session="first", source='const item = 11\ndiscard cd("first")\n'
            'discard setEnv("FNSH_SESSION_TEST", "first")')
        run(session="second", source='const item = 22\ndiscard setEnv("FNSH_SESSION_TEST", "second")')
        blocking = send("tools/call", {"name": "fnsh_run", "arguments": {
            "session": "first",
            "source": 'discard writeText("parallel-started", "ready")\ndiscard run("sleep", ["30"])',
        }})
        deadline = time.monotonic() + 10
        while not marker.exists() and time.monotonic() < deadline:
            time.sleep(0.01)
        assert marker.exists(), "parallel test never reached the running block"
        state = 'discard run("pwd", [])\ndiscard run("printenv", ["FNSH_SESSION_TEST"])'
        queued = send("tools/call", {"name": "fnsh_run", "arguments": {
            "session": "first", "source": 'if item != 11 { panic("wrong session") }\n' + state,
        }})
        independent = send("tools/call", {"name": "fnsh_run", "arguments": {
            "session": "second", "source": 'if item != 22 { panic("wrong session") }\n' + state,
        }})
        output = receive(independent)["structuredContent"]["stdout"]["text"]
        assert output == f"{directory.resolve()}\nsecond\n", output
        send("notifications/cancelled", {"requestId": blocking}, notification=True)
        output = receive(queued)["structuredContent"]["stdout"]["text"]
        assert output == f"{first.resolve()}\nfirst\n", output
    finally:
        server.stdin.close()
        server.wait(timeout=10)
        os.close(master)

print("fnsh MCP: persistent submissions, isolated parallel sessions, cancellation and process helpers passed")
