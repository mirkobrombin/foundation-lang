"use strict";

const childProcess = require("node:child_process");
const fs = require("node:fs");
const os = require("node:os");
const path = require("node:path");
const { findTool } = require("./languageClient");

// The folder of the project that a file belongs to, or the file itself without one.
function projectOf(file) {
    let folder = path.dirname(file);
    while (true) {
        if (fs.existsSync(path.join(folder, "foundation.package"))) {
            return folder;
        }
        const parent = path.dirname(folder);
        if (parent === folder) {
            return file;
        }
        folder = parent;
    }
}

function runCompiler(compiler, parameters, options, token) {
    return new Promise((resolve, reject) => {
        const child = childProcess.spawn(compiler, parameters, options);
        let output = "";
        child.stdout.on("data", (chunk) => { output += chunk; });
        child.stderr.on("data", (chunk) => { output += chunk; });
        child.on("error", reject);
        child.on("close", (code) => resolve({ code, output }));
        token?.onCancellationRequested(() => child.kill());
    });
}

class FoundationDebugger {
    constructor(vscode, context) {
        this.vscode = vscode;
        this.context = context;
        this.removed = new Set();
        this.output = vscode.window.createOutputChannel("Foundation Debugger");
        context.subscriptions.push(
            this.output,
            vscode.debug.registerDebugConfigurationProvider("foundation", this),
            vscode.debug.registerDebugAdapterDescriptorFactory("foundation", this),
            vscode.debug.onDidTerminateDebugSession((session) => this.ended(session))
        );
    }

    compiler() {
        return findTool(this.vscode, this.context.extensionPath, "foundationc", "compiler.path");
    }

    environment() {
        const chosen = this.vscode.workspace
            .getConfiguration("foundation")
            .get("debugger.path", "");
        return chosen ? { FOUNDATION_DEBUGGER: chosen } : {};
    }

    provideDebugConfigurations() {
        return [{
            type: "foundation",
            request: "launch",
            name: "Debug Foundation",
            source: "${workspaceFolder}"
        }];
    }

    // F5 without a launch.json comes with an empty configuration.
    resolveDebugConfiguration(folder, configuration) {
        const editor = this.vscode.window.activeTextEditor;
        const file = editor?.document.languageId === "foundation"
            ? editor.document.uri.fsPath
            : undefined;
        const empty = !configuration.type && !configuration.request && !configuration.name;
        if (empty && !file) {
            this.vscode.window.showErrorMessage("Open a Foundation file to debug it.");
            return undefined;
        }
        return {
            type: "foundation",
            request: "launch",
            name: "Debug Foundation",
            source: file ? projectOf(file) : folder?.uri.fsPath,
            ...configuration
        };
    }

    async resolveDebugConfigurationWithSubstitutedVariables(folder, configuration, token) {
        // Debuggers find a breakpoint by the whole path of its file.
        const source = configuration.source &&
            path.resolve(folder?.uri.fsPath || "", configuration.source);
        const near = source || configuration.program;
        if (!near) {
            this.vscode.window.showErrorMessage("Name the source or project to debug.");
            return undefined;
        }
        const isFolder = fs.statSync(near, { throwIfNoEntry: false })?.isDirectory();
        const complete = {
            ...configuration,
            cwd: configuration.cwd || (isFolder ? near : path.dirname(near)),
            // lldb learns where the standard library is once it has the program. gdb ignores this.
            preRunCommands: ["foundation-sources", ...(configuration.preRunCommands || [])]
        };
        if (configuration.env) {
            // gdb replaces the environment with this one.
            complete.env = { ...process.env, ...configuration.env };
        }
        if (configuration.program) {
            return complete;
        }
        const directory = fs.mkdtempSync(path.join(os.tmpdir(), "foundation-debug-"));
        complete.source = source;
        complete.program = path.join(directory, "program");
        complete.foundationTemporary = directory;
        const failure = await this.build(complete, token);
        if (!failure) {
            return complete;
        }
        fs.rmSync(directory, { recursive: true, force: true });
        if (!token?.isCancellationRequested) {
            this.output.show(true);
            this.vscode.window.showErrorMessage(failure);
        }
        return undefined;
    }

    async build({ source, program, buildArgs }, token) {
        const compiler = this.compiler();
        const parameters = ["build", source, "-o", program, ...(buildArgs || [])];
        const isFolder = fs.statSync(source, { throwIfNoEntry: false })?.isDirectory();
        const cwd = isFolder ? source : path.dirname(source);
        this.output.clear();
        this.output.appendLine([compiler, ...parameters].join(" "));
        try {
            const { code, output } = await runCompiler(compiler, parameters, { cwd }, token);
            this.output.append(output);
            return code === 0 ? "" : "The Foundation program does not build.";
        } catch (error) {
            this.output.appendLine(error.message);
            return `Cannot start foundationc: ${error.message}`;
        }
    }

    async createDebugAdapterDescriptor(session) {
        const { foundationTemporary: directory } = session.configuration;
        // A restart ends the session, which removes its program, and starts it again. A folder
        // that somebody else made there meanwhile is an error.
        if (this.removed.delete(directory)) {
            fs.mkdirSync(directory, { mode: 0o700 });
            const failure = await this.build(session.configuration);
            if (failure) {
                this.output.show(true);
                fs.rmSync(directory, { recursive: true, force: true });
                throw new Error(failure);
            }
        }
        return new this.vscode.DebugAdapterExecutable(
            this.compiler(), ["debug", "--adapter"], { env: this.environment() });
    }

    ended(session) {
        const temporary = session.configuration.foundationTemporary;
        if (temporary) {
            fs.rmSync(temporary, { recursive: true, force: true });
            this.removed.add(temporary);
        }
    }
}

module.exports = { FoundationDebugger, projectOf };
