"use strict";

const vscode = require("vscode");
const { FoundationDebugger } = require("./debugger");
const { FoundationLanguageClient } = require("./languageClient");

let languageClient;

function activate(context) {
    new FoundationDebugger(vscode, context);
    languageClient = new FoundationLanguageClient(vscode, context);
    languageClient.start().catch((error) => {
        languageClient.fail(error);
        vscode.window.showErrorMessage(`Foundation language server: ${error.message}`);
    });
}

function deactivate() {
    return languageClient?.stop();
}

module.exports = { activate, deactivate };
