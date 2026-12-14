import { execFile } from 'node:child_process';
import { copyFile, cp, mkdir, mkdtemp, rm } from 'node:fs/promises';
import { tmpdir } from 'node:os';
import { join, resolve } from 'node:path';
import { fileURLToPath } from 'node:url';
import { promisify } from 'node:util';

const destination = resolve(process.argv[2] ?? '.');
const source = fileURLToPath(new URL('../', import.meta.url));
const staging = await mkdtemp(join(tmpdir(), 'foundation-web-pack-'));
const exec = promisify(execFile);

try {
  await mkdir(destination, { recursive: true });
  for (const name of ['vite', 'create-app']) {
    const directory = join(staging, name);
    await cp(join(source, 'tools', name), directory, {
      recursive: true,
      filter: file => !file.split(/[/\\]/).includes('node_modules'),
    });
    for (const license of ['LICENSE-MIT', 'LICENSE-APACHE']) {
      await copyFile(join(source, license), join(directory, license));
    }
    const args = ['pack', '--json'];
    const command = process.platform === 'win32' ? 'npm.cmd' : 'npm';
    const { stdout } = await exec(command, args, { cwd: directory, shell: process.platform === 'win32' });
    const [{ filename }] = JSON.parse(stdout);
    await copyFile(join(directory, filename), join(destination, filename));
    process.stdout.write(filename + '\n');
  }
} finally {
  await rm(staging, { recursive: true, force: true });
}
