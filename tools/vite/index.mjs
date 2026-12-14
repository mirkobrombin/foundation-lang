import { execFile } from 'node:child_process';
import { mkdir, mkdtemp, readFile, rm, writeFile } from 'node:fs/promises';
import { tmpdir } from 'node:os';
import { basename, join, resolve } from 'node:path';
import { promisify } from 'node:util';
import { installRepl } from './repl.mjs';

const exec = promisify(execFile);

async function compile(source, id, project, compiler, repl = false) {
  const directory = await mkdtemp(join(tmpdir(), 'foundation-vite-'));
  try {
    let input = id ?? join(directory, 'session.fn');
    const paths = new Map();
    if (project) {
      input = directory;
      const root = join(directory, 'src');
      await mkdir(root);
      await writeFile(join(directory, 'foundation.package'),
        'format foundation.package/v1\nname ' + project.package +
        '\nversion 0.1.0\nlanguage 1\nsource src\n');
      for (const file of [id, ...project.sources]) {
        const name = basename(file);
        if (paths.has(name)) throw new Error('Duplicate Foundation source filename: ' + name);
        paths.set(name, file);
        await writeFile(join(root, name), file === id ? source : await readFile(file));
      }
    } else if (!id) {
      await writeFile(input, source);
    }
    const output = join(directory, 'module.mjs');
    const limits = { timeout: 10000, maxBuffer: 256 * 1024 };
    if (project) await exec(compiler, ['package', 'resolve', input], limits);
    const args = ['emit-js', input, '-o', output, '--source-map'];
    if (repl) args.push('--repl');
    await exec(compiler, args, limits);
    const text = await readFile(output, 'utf8');
    const map = JSON.parse(await readFile(output + '.map', 'utf8'));
    if (project) {
      map.sources = map.sources.map(file => paths.get(basename(file.replaceAll('\\', '/'))) ?? file);
    } else if (map.sources.length === 1) {
      map.sources[0] = id ?? 'foundation-repl.fn';
    }
    return { code: text.replace(/\/\/# sourceMappingURL=[^\n]*\n?$/, ''), map };
  } catch (error) {
    throw new Error((error.stderr?.trim() || error.message).replaceAll(/[^\s]*[/\\]session\.fn/g, 'foundation-repl.fn'));
  } finally {
    await rm(directory, { recursive: true, force: true });
  }
}

export function foundation({ compiler = process.env.FOUNDATIONC || 'foundationc',
    sdkRoot = process.env.FOUNDATION_SDK_ROOT, linked = {}, repl = false } = {}) {
  const projects = new Map();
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
      for (const [entry, project] of projects) {
        if (!project.sources.includes(file)) continue;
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
          map: null,
        };
      }
      if (query && query !== 'import') return null;
      try {
        const project = projects.get(filename);
        if (project) {
          for (const file of project.sources) this.addWatchFile(file);
        }
        return await compile(source, filename, project, compiler);
      } catch (error) {
        this.error(error.message);
      }
    },
  };
}
