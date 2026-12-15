import assert from 'node:assert/strict';
import { execFileSync } from 'node:child_process';
import { cp, mkdir, mkdtemp, readFile, realpath, rm, writeFile } from 'node:fs/promises';
import { tmpdir } from 'node:os';
import { join } from 'node:path';
import { fileURLToPath, pathToFileURL } from 'node:url';
import { foundation } from '../../tools/vite/index.mjs';

const [compiler] = process.argv.slice(2);
const work = await mkdtemp(join(tmpdir(), 'foundation-npm-'));
const pack = fileURLToPath(new URL('../../tools/vite/pack.mjs', import.meta.url));

async function project(path, name, npmName, code, dependency = '') {
  await mkdir(join(path, 'src'), { recursive: true });
  await writeFile(join(path, 'package.json'), JSON.stringify({
    name: npmName,
    version: '1.0.0',
    dependencies: dependency ? { '@example/measure': '1.0.0' } : {},
  }));
  await writeFile(join(path, 'foundation.package'), [
    'format foundation.package/v1', 'name ' + name, 'version 1.0.0', 'language 1', 'source src',
    ...(dependency ? ['dependency shop.measure 1.0.0 registry npm'] : []),
  ].join('\n') + '\n');
  await writeFile(join(path, 'src', 'library.fn'), code);
}

function build(source, destination) {
  execFileSync(process.execPath, [pack, source, destination], {
    env: { ...process.env, FOUNDATIONC: compiler },
  });
}

try {
  const measures = join(work, 'measures');
  const receipts = join(work, 'receipts');
  const measurePackage = join(work, 'measure-package');
  const receiptPackage = join(work, 'receipt-package');
  const app = join(work, 'app');

  await project(measures, 'shop.measure', '@example/measure', `package shop.measure

struct Money { Cents i32 }
fn Amount(cents i32) Money { Money { Cents = cents } }
`);
  build(measures, measurePackage);
  await project(receipts, 'shop.receipt', '@example/receipt', `package shop.receipt

import shop.measure
fn Receipt(cents i32) measure.Money { measure.Amount(cents) }
`, 'shop.measure');
  const receiptManifest = join(receipts, 'foundation.package');
  await writeFile(receiptManifest, (await readFile(receiptManifest, 'utf8')) +
    'dependency test.helper 1.0.0 path ../missing scope test\n');
  await cp(measurePackage, join(receipts, 'node_modules', '@example', 'measure'), { recursive: true });
  build(receipts, receiptPackage);

  const metadata = JSON.parse(await readFile(join(receiptPackage, 'package.json'), 'utf8'));
  assert.equal(metadata.foundation.manifest, './foundation.package');
  assert.equal(metadata.exports['.'].types, './index.d.mts');
  assert.match(await readFile(join(receiptPackage, 'foundation.package'), 'utf8'), /registry npm/);
  const compiled = await import(pathToFileURL(join(receiptPackage, 'index.mjs')));
  assert.deepEqual(compiled.Receipt(42), { Cents: 42 });
  const packMap = JSON.parse(await readFile(join(receiptPackage, 'index.mjs.map'), 'utf8'));
  assert.ok(packMap.sources.every(file => file.startsWith('./')));

  const installedReceipt = join(app, 'node_modules', '@example', 'receipt');
  const installedMeasure = join(app, 'node_modules', '@example', 'measure');
  await cp(receiptPackage, installedReceipt, { recursive: true });
  await cp(measurePackage, installedMeasure, { recursive: true });
  await writeFile(join(app, 'package.json'), '{"dependencies":{"@example/receipt":"1.0.0"}}');
  const entry = join(app, 'entry.fn');
  const code = `package app

import shop.receipt

fn Total() i32 {
    const value = receipt.Receipt(42)
    value.Cents
}
`;
  await writeFile(entry, code);
  const plugin = foundation({ compiler });
  plugin.configResolved({ root: app });
  const watched = [];
  const context = {
    addWatchFile(file) { watched.push(file); },
    error(message) { throw new Error(message); },
  };
  const wrapper = await plugin.transform.call(context, code, entry + '?foundation-entry');
  assert.deepEqual(wrapper.map.sources, []);
  const compiledApp = await plugin.transform.call(context, code, entry);
  assert.ok(compiledApp.map.sources.includes(entry));
  assert.ok(compiledApp.map.sources.includes(await realpath(join(installedReceipt, 'src', 'library.fn'))));
  assert.ok(compiledApp.map.sources.includes(await realpath(join(installedMeasure, 'src', 'library.fn'))));
  assert.ok(watched.includes(await realpath(join(installedMeasure, 'src', 'library.fn'))));
  const output = join(app, 'linked.mjs');
  await writeFile(output, compiledApp.code);
  assert.equal((await import(pathToFileURL(output))).Total(), 42);
} finally {
  await rm(work, { recursive: true, force: true });
}
