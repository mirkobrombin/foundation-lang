import { execFile } from 'node:child_process';
import { mkdir, mkdtemp, readFile, rm, writeFile } from 'node:fs/promises';
import { tmpdir } from 'node:os';
import { basename, join, relative, resolve, sep } from 'node:path';
import { promisify } from 'node:util';
import { installRepl } from './repl.mjs';
import { findNpmProject, withNpmDependencies } from './npm-packages.mjs';

const exec = promisify(execFile);

async function compile(source, id, project, compiler, repl = false, watch = () => {}) {
  const directory = await mkdtemp(join(tmpdir(), 'foundation-vite-'));
  try {
    let input = id ?? join(directory, 'session.fn');
    const paths = new Map();
    const files = id ? [[id, source]] : [];
    for (const file of project?.sources ?? []) files.push([file, await readFile(file, 'utf8')]);
    const npm = id && await findNpmProject(id, files.map(([, text]) => text));
    const track = (staged, original) => {
      paths.set(relative(directory, staged).split(sep).join('/'), original);
      watch(original);
    };
    const limits = { timeout: 10000, maxBuffer: 256 * 1024 };
    if (npm || project) {
      input = directory;
      const name = project?.package ?? source.match(/^[\t ]*package[\t ]+([\w.]+)/m)?.[1];
      if (!name) throw new Error('Declare a package at the top of ' + id + ' to import Foundation packages from npm.');
      const root = join(directory, 'src');
      await mkdir(root);
      for (const [file, contents] of files) {
        const staged = join(root, basename(file));
        if (paths.has('src/' + basename(file))) throw new Error('Duplicate Foundation source filename: ' + basename(file));
        track(staged, file);
        await writeFile(staged, contents);
      }
      const manifest = [
        'format foundation.package/v1', 'name ' + name, 'version 0.1.0', 'language 1', 'source src',
      ];
      if (npm) {
        watch(join(npm.root, 'package.json'));
        manifest.push(...await withNpmDependencies(directory, npm.root, npm.manifest, npm.names, null, track, watch));
      }
      await writeFile(join(directory, 'foundation.package'), manifest.join('\n') + '\n');
      await exec(compiler, ['package', 'resolve', input], limits);
    } else if (!id) {
      await writeFile(input, source);
    }
    const output = join(directory, 'module.mjs');
    const args = ['emit-js', input, '-o', output, '--source-map'];
    if (repl) args.push('--repl');
    await exec(compiler, args, limits);
    const text = await readFile(output, 'utf8');
    const map = JSON.parse(await readFile(output + '.map', 'utf8'));
    if (npm || project) {
      const prefix = '/' + basename(directory) + '/';
      map.sources = map.sources.map(file => {
        const normalized = file.replaceAll('\\', '/');
        const index = normalized.lastIndexOf(prefix);
        return (index < 0 ? paths.get(normalized) : paths.get(normalized.slice(index + prefix.length))) ?? file;
      });
    } else if (map.sources.length === 1) {
      map.sources[0] = id ?? 'foundation-repl.fn';
    }
    const code = text.replace(/\/\/# sourceMappingURL=[^\n]*\n?$/, '');
    // The import goes after the code, so that the lines of the source map stay right.
    const styled = code.includes('fdnBrowser.PageOpen(');
    return { code: styled ? code + "\nimport '@foundation/ui.css';\n" : code, map };
  } catch (error) {
    throw new Error((error.stderr?.trim() || error.message).replaceAll(/[^\s]*[/\\]session\.fn/g, 'foundation-repl.fn'));
  } finally {
    await rm(directory, { recursive: true, force: true });
  }
}

export function foundation({ compiler = process.env.FOUNDATIONC || 'foundationc',
    sdkRoot = process.env.FOUNDATION_SDK_ROOT, linked = {}, repl = false } = {}) {
  const projects = new Map();
  const watchedSources = new Map();
  return {
    name: 'foundation-modules',
    enforce: 'pre',
    configResolved(config) {
      for (const [entry, project] of Object.entries(linked)) {
        const sources = project.sources.map(file => resolve(config.root, file));
        projects.set(resolve(config.root, entry), { ...project, sources });
      }
    },
    handleHotUpdate({ file, modules, server }) {
      const affected = new Set(modules);
      for (const module of affected) {
        const query = module.url.split('?', 2)[1];
        if (new URLSearchParams(query).has('foundation-entry')) affected.delete(module);
      }
      for (const [entry, files] of watchedSources) {
        if (!files.has(file)) continue;
        for (const module of server.moduleGraph.getModulesByFile(entry) ?? []) {
          affected.add(module);
        }
      }
      return [...affected];
    },
    transformIndexHtml: {
      order: 'pre',
      handler(html) {
        return html.replace(/(<script\b[^>]*\bsrc=["'])([^"'?]+\.fn)\?foundation-entry(["'])/g,
          '$1$2?foundation-entry&import$3');
      },
    },
    configureServer(server) {
      if (repl) installRepl(server, source => compile(source, null, undefined, compiler, true));
    },
    resolveId(id) {
      if (id === '@foundation/browser') return '\0foundation:browser';
      if (id === '@foundation/ui.css') {
        if (!sdkRoot) this.error('Set FOUNDATION_SDK_ROOT to the SDK that provides the styles of Foundation UI.');
        return join(sdkRoot, 'runtime/js/ui.css');
      }
    },
    load(id) {
      if (id !== '\0foundation:browser') return null;
      if (!sdkRoot) this.error('Set FOUNDATION_SDK_ROOT to the SDK that provides the browser runtime.');
      const runtime = join(sdkRoot, 'runtime/js/browser.mjs');
      this.addWatchFile(runtime);
      return readFile(runtime, 'utf8');
    },
    async transform(source, id) {
      const [filename, query] = id.split('?', 2);
      if (!filename.endsWith('.fn')) return null;
      if (query && new URLSearchParams(query).has('foundation-entry')) {
        const dependency = JSON.stringify('./' + basename(filename));
        return {
          code: 'import * as app from ' + dependency + ';\n' +
            'function start(module) {\n' +
            '  const entry = module.Main ?? module.main;\n' +
            '  if (!entry) throw new Error("Export Main or define main in the Foundation entry.");\n' +
            '  entry();\n' +
            '}\nstart(app);\n' +
            'if (import.meta.hot) import.meta.hot.accept(' + dependency +
            ', module => { if (module) start(module); });\n',
          map: { version: 3, names: [], sources: [], mappings: '' },
        };
      }
      if (query && query !== 'import') return null;
      try {
        const watched = new Set();
        const result = await compile(source, filename, projects.get(filename), compiler, false, file => {
          if (file !== filename) {
            watched.add(file);
            this.addWatchFile(file);
          }
        });
        watchedSources.set(filename, watched);
        return result;
      } catch (error) {
        this.error(error.message);
      }
    },
  };
}
