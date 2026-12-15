import { copyFile, mkdir, readFile, readdir, realpath, writeFile } from 'node:fs/promises';
import { createRequire } from 'node:module';
import { dirname, isAbsolute, join, relative, resolve, sep } from 'node:path';

export const npmFoundationManifest = './foundation.package';

export function packagePath(root, path) {
  const full = resolve(root, path);
  const local = relative(root, full);
  if (!local || isAbsolute(local) || local === '..' || local.startsWith('..' + sep)) {
    throw new Error('Package file must be inside its package: ' + path);
  }
  return full;
}

export async function readNpmManifest(root) {
  try {
    return JSON.parse(await readFile(join(root, 'package.json'), 'utf8'));
  } catch (error) {
    if (error.code !== 'ENOENT') throw error;
  }
}

async function installedPackage(owner, name) {
  const require = createRequire(join(owner, 'package.json'));
  for (const search of require.resolve.paths(name) ?? []) {
    const directory = packagePath(search, name);
    const manifest = await readNpmManifest(directory);
    if (manifest) return { root: await realpath(directory), manifest };
  }
}

async function npmDependencies(root, manifest, development) {
  const names = new Set([
    ...Object.keys(manifest.dependencies ?? {}),
    ...Object.keys(manifest.optionalDependencies ?? {}),
    ...Object.keys(manifest.peerDependencies ?? {}),
    ...Object.keys(development ? manifest.devDependencies ?? {} : {}),
  ]);
  const packages = new Map();
  for (const name of names) {
    const entry = await installedPackage(root, name);
    if (entry?.manifest.foundation?.manifest !== npmFoundationManifest) continue;
    const source = await readFoundationManifest(entry.root);
    if (source.version !== entry.manifest.version) {
      throw new Error('Foundation and npm versions differ for ' + name);
    }
    const previous = packages.get(source.name);
    if (previous && previous.root !== entry.root) {
      throw new Error('Multiple installed packages provide Foundation package ' + source.name);
    }
    packages.set(source.name, { ...entry, ...source });
  }
  return packages;
}

async function nearestNpmRoot(filename) {
  let directory = dirname(filename);
  while (true) {
    const manifest = await readNpmManifest(directory);
    if (manifest) return { root: directory, manifest };
    const parent = dirname(directory);
    if (parent === directory) return null;
    directory = parent;
  }
}

function tokens(line) {
  return (line.match(/"(?:\\.|[^"\\])*"|[^\s#"]+|#.*/g) ?? [])
    .filter(token => !token.startsWith('#'))
    .map(token => token.startsWith('"') ? JSON.parse(token) : token);
}

export async function readFoundationManifest(root) {
  const lines = (await readFile(join(root, 'foundation.package'), 'utf8')).split(/\r?\n/);
  const directives = lines.map(tokens);
  const field = name => directives.find(parts => parts[0] === name)?.[1];
  const name = field('name');
  const version = field('version');
  const source = field('source');
  if (!/^[\w.-]+$/.test(name ?? '') || !/^\d+\.\d+\.\d+(?:[-+][\w.+-]+)?$/.test(version ?? '') || !source) {
    throw new Error('Invalid name, version or source in ' + join(root, 'foundation.package'));
  }
  packagePath(root, source);
  return { name, version, source, lines, directives };
}

export async function copyPackageFile(root, path, destination) {
  const from = packagePath(root, path);
  if (await realpath(from) !== from) throw new Error('Symbolic package files are not supported: ' + path);
  const to = packagePath(destination, path);
  await mkdir(dirname(to), { recursive: true });
  await copyFile(from, to);
  return from;
}

export async function copyFoundationSources(root, source, destination, track = () => {}) {
  const directory = packagePath(root, source);
  if (await realpath(directory) !== directory) throw new Error('Symbolic source roots are not supported: ' + source);
  for (const entry of await readdir(directory, { withFileTypes: true })) {
    const path = join(source, entry.name);
    if (entry.isDirectory()) {
      await copyFoundationSources(root, path, destination, track);
    } else if (entry.name.endsWith('.fn')) {
      const file = await copyPackageFile(root, path, destination);
      track(packagePath(destination, path), file);
    }
  }
}

function npmEdge(parts) {
  return parts[0] === 'dependency' && parts[3] === 'registry' && parts[4] === 'npm';
}

function dependencyLine(parts, path) {
  const [directive, name, requirement, , , ...qualifiers] = parts;
  return [directive, name, JSON.stringify(requirement), 'path', JSON.stringify(path), ...qualifiers].join(' ');
}

export async function withNpmDependencies(project, root, manifest, names, original, track, watch) {
  const selected = new Map();
  async function stage(entry) {
    const prior = selected.get(entry.name);
    if (prior) {
      if (prior.root !== entry.root) {
        throw new Error('Multiple installed versions of ' + entry.name + ' in the Foundation graph. Align your npm dependencies.');
      }
      return prior.path;
    }
    const path = join('packages', String(selected.size));
    selected.set(entry.name, { root: entry.root, path });
    const output = join(project, path);
    await mkdir(output, { recursive: true });
    watch(join(entry.root, 'foundation.package'));
    watch(join(entry.root, 'package.json'));
    await copyFoundationSources(entry.root, entry.source, output, track);
    const dependencies = await npmDependencies(entry.root, entry.manifest, false);
    await writeFile(join(output, 'foundation.package'),
      await linkManifest(entry.lines, entry.directives, dependencies, path, stage));
    return path;
  }

  const dependencies = await npmDependencies(root, manifest, true);
  if (original) {
    return linkManifest(original.lines, original.directives, dependencies, '', stage);
  }
  const lines = [];
  for (const name of names) {
    const entry = dependencies.get(name);
    if (!entry) continue;
    const path = await stage(entry);
    lines.push(dependencyLine(['dependency', name, entry.version], path));
  }
  return lines;
}

async function linkManifest(lines, directives, dependencies, location, stage) {
  const result = [...lines];
  for (const [index, parts] of directives.entries()) {
    if (parts[0] === 'test_source' ||
        (parts[0] === 'dependency' && (parts.includes('test', 5) || parts.includes('generator', 5)))) {
      result[index] = '';
      continue;
    }
    if (parts[0] !== 'dependency') continue;
    if (!npmEdge(parts)) {
      if (parts[3] === 'sdk') continue;
      throw new Error('Use registry npm for Foundation dependencies distributed through npm: ' + parts[1]);
    }
    const dependency = dependencies.get(parts[1]);
    if (!dependency) throw new Error('Install the npm package that provides Foundation package ' + parts[1]);
    result[index] = dependencyLine(parts, relative(location || '.', await stage(dependency)));
  }
  return result.join('\n');
}

export async function findNpmProject(filename, sources) {
  const imports = new Set(sources.flatMap(source =>
    [...source.matchAll(/^[ \t]*import[ \t]+([\w.]+)/gm)].map(match => match[1])));
  if (!imports.size) return null;
  const owner = await nearestNpmRoot(filename);
  if (!owner) return null;
  const dependencies = await npmDependencies(owner.root, owner.manifest, true);
  const names = [...imports].filter(name => dependencies.has(name));
  return names.length ? { ...owner, names } : null;
}
