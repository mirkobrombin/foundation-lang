#!/usr/bin/env node

import { cp, mkdir, readFile, realpath, writeFile } from 'node:fs/promises';
import { basename, join, resolve } from 'node:path';
import { createInterface } from 'node:readline/promises';
import { fileURLToPath, pathToFileURL } from 'node:url';

if (process.argv[1] && import.meta.url === pathToFileURL(await realpath(process.argv[1])).href) {
  await run(process.argv.slice(2));
}

export async function run(args, { registry = false } = {}) {
  let [destination, flag, template] = args;
  if (args.length > 3 || destination?.startsWith('-') ||
      (flag && (flag !== '--template' || !['foundation', 'foundation-ts'].includes(template)))) {
    console.error('Usage: create-foundation <new-project-directory> [--template foundation|foundation-ts]');
    process.exitCode = 1;
    return;
  }
  if (!template && process.stdin.isTTY) {
    const input = createInterface({ input: process.stdin, output: process.stdout });
    try {
      if (!destination) destination = (await input.question('Project name (foundation-app): ')).trim() || 'foundation-app';
      const choice = (await input.question('1. Foundation\n2. Foundation + TypeScript\nChoose a template (1): ')).trim();
      if (choice && choice !== '1' && choice !== '2') throw new Error('Choose template 1 or 2.');
      template = choice === '2' ? 'foundation-ts' : 'foundation';
    } catch (error) {
      console.error(error.message);
      process.exitCode = 1;
      return;
    } finally {
      input.close();
    }
  }
  if (!destination) {
    console.error('Pass a new project directory.');
    process.exitCode = 1;
    return;
  }
  try {
    await create(resolve(destination), registry, template);
  } catch (error) {
    console.error(error.code === 'EEXIST' ? 'The project directory already exists.' : error.message);
    process.exitCode = 1;
  }
}

async function create(directory, registry, template) {
  const name = basename(directory).toLowerCase();
  if (!/^[a-z0-9][a-z0-9._-]*$/.test(name)) {
    throw new Error('Use an npm-compatible project name.');
  }
  const source = fileURLToPath(new URL('.', import.meta.url));
  await mkdir(directory);
  await cp(join(source, 'template'), directory, { recursive: true, errorOnExist: true });
  if (template === 'foundation-ts') {
    await cp(join(source, 'template-typescript'), directory, { recursive: true });
  }
  if (!registry) {
    const plugin = join(directory, 'tooling', 'foundation-vite');
    await mkdir(plugin, { recursive: true });
    for (const file of ['package.json', 'index.mjs', 'repl.mjs', 'create.mjs', 'npm-packages.mjs', 'pack.mjs']) {
      await cp(join(source, file), join(plugin, file));
    }
    for (const name of ['template', 'template-typescript']) {
      await cp(join(source, name), join(plugin, name), { recursive: true });
    }
  }
  const version = JSON.parse(await readFile(join(source, 'package.json'), 'utf8')).version;
  const manifest = {
    name,
    private: true,
    type: 'module',
    scripts: { dev: 'vite', build: 'vite build', preview: 'vite preview' },
    devDependencies: { '@foundation-lang/vite': registry ? version : 'file:tooling/foundation-vite', vite: '^8.0.0' },
  };
  await writeFile(join(directory, 'package.json'), JSON.stringify(manifest, null, 2) + '\n');
  await writeFile(join(directory, '.gitignore'), 'node_modules/\ndist/\n');
  console.log('Created ' + directory);
  console.log('Set FOUNDATIONC and FOUNDATION_SDK_ROOT, then run npm install and npm run dev.');
}
