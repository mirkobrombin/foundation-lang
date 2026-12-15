#!/usr/bin/env node

import { execFile } from 'node:child_process';
import { cp, mkdir, mkdtemp, readFile, readdir, realpath, rm, writeFile } from 'node:fs/promises';
import { tmpdir } from 'node:os';
import { basename, isAbsolute, join, relative, resolve, sep } from 'node:path';
import { promisify } from 'node:util';
import {
  copyFoundationSources, npmFoundationManifest, packagePath, readFoundationManifest,
  readNpmManifest, withNpmDependencies,
} from './npm-packages.mjs';

const exec = promisify(execFile);

async function pack(project, destination) {
  const root = await realpath(project);
  const npm = await readNpmManifest(root);
  const foundation = await readFoundationManifest(root);
  if (!npm?.name || npm.private || npm.version !== foundation.version) {
    throw new Error('Set a public npm package name and the same version in package.json and foundation.package.');
  }
  const work = await mkdtemp(join(tmpdir(), 'foundation-pack-'));
  try {
    const build = join(work, 'build');
    const output = join(work, 'output');
    await mkdir(build);
    await mkdir(output);
    const paths = new Map();
    await copyFoundationSources(root, foundation.source, build, (staged, original) => paths.set(relative(build, staged).split(sep).join('/'), original));
    await copyFoundationSources(root, foundation.source, output);
    const linked = await withNpmDependencies(build, root, npm, [], foundation, (staged, original) => paths.set(relative(build, staged).split(sep).join('/'), original), () => {});
    await writeFile(join(build, 'foundation.package'), linked);
    await writeFile(join(output, 'foundation.package'), foundation.lines.join('\n'));

    const compiler = process.env.FOUNDATIONC || 'foundationc';
    await exec(compiler, ['package', 'resolve', build]);
    const main = join(output, 'index.mjs');
    await exec(compiler, ['emit-js', build, '-o', main,
      '--source-map', '--declarations', join(output, 'index.d.mts')]);

    const mapLocation = main + '.map';
    const map = JSON.parse(await readFile(mapLocation, 'utf8'));
    map.sources = map.sources.map(file => {
      const normalized = file.replaceAll('\\', '/');
      const prefix = '/' + basename(work) + '/build/';
      const index = normalized.lastIndexOf(prefix);
      const staged = index < 0 ? normalized : normalized.slice(index + prefix.length);
      const original = paths.get(staged);
      if (!original) return './' + normalized.split('/').slice(-2).join('/');
      const local = relative(root, original);
      const withinRoot = !isAbsolute(local) && !local.startsWith('..' + sep) && local !== '..';
      return './' + (withinRoot ? local.split(sep).join('/') : staged);
    });
    await writeFile(mapLocation, JSON.stringify(map));

    const compiled = await readFile(main, 'utf8');
    const browserImport = 'import * as fdnBrowser from "@foundation/browser";';
    const artifacts = ['foundation.package', foundation.source, 'index.mjs', 'index.mjs.map', 'index.d.mts'];
    if (compiled.includes(browserImport)) {
      if (!process.env.FOUNDATION_SDK_ROOT) throw new Error('Set FOUNDATION_SDK_ROOT to bundle the browser runtime.');
      await cp(join(process.env.FOUNDATION_SDK_ROOT, 'runtime/js/browser.mjs'), join(output, 'foundation-browser.mjs'));
      await writeFile(main, compiled.replace(browserImport, 'import * as fdnBrowser from "./foundation-browser.mjs";'));
      for (const license of ['LICENSE-MIT', 'LICENSE-APACHE']) {
        await cp(join(process.env.FOUNDATION_SDK_ROOT, license), join(output, 'foundation-' + license));
        artifacts.push('foundation-' + license);
      }
      artifacts.push('foundation-browser.mjs');
    }

    for (const entry of await readdir(root, { withFileTypes: true })) {
      if (entry.isFile() && /^(readme|licen[cs]e|notice)([.-]|$)/i.test(entry.name)) {
        await cp(join(root, entry.name), join(output, entry.name));
      }
    }
    for (const path of npm.files ?? []) {
      const file = packagePath(root, path);
      if (await realpath(file) !== file) throw new Error('Symbolic package assets are not supported: ' + path);
      await cp(file, packagePath(output, path), { recursive: true, force: false, errorOnExist: false });
      artifacts.push(path);
    }

    const namedExports = npm.exports && typeof npm.exports === 'object'
      ? Object.fromEntries(Object.entries(npm.exports).filter(([key]) => key.startsWith('./')))
      : {};
    const published = { ...npm };
    delete published.scripts;
    delete published.devDependencies;
    delete published.workspaces;
    await writeFile(join(output, 'package.json'), JSON.stringify({
      ...published,
      type: 'module',
      main: './index.mjs',
      types: './index.d.mts',
      exports: { '.': { types: './index.d.mts', import: './index.mjs' }, ...namedExports },
      foundation: { manifest: npmFoundationManifest },
      files: [...new Set(artifacts)],
    }, null, 2) + '\n');

    await mkdir(destination);
    await cp(output, destination, { recursive: true });
    console.log('Prepared ' + npm.name + '@' + npm.version + ' in ' + destination);
  } finally {
    await rm(work, { recursive: true, force: true });
  }
}

const [project, destination, ...extra] = process.argv.slice(2);
if (!project || !destination || extra.length) {
  console.error('Usage: foundation-pack <project-directory> <output-directory>');
  process.exitCode = 1;
} else {
  try {
    await pack(resolve(project), resolve(destination));
  } catch (error) {
    console.error(error.stderr?.trim() || error.message);
    process.exitCode = 1;
  }
}
