import { defineConfig } from 'astro/config';
import { access } from 'node:fs/promises';
import { join } from 'node:path';
import { pathToFileURL } from 'node:url';

const sdk = process.env.FOUNDATION_SDK_ROOT;
if (!sdk) throw new Error('Set FOUNDATION_SDK_ROOT to a Foundation SDK with JavaScript support.');

async function loadFoundation() {
  for (const relative of ['share/foundation/vite/index.mjs', 'tools/vite/index.mjs']) {
    const file = join(sdk, relative);
    try {
      await access(file);
    } catch (error) {
      if (error.code !== 'ENOENT') throw error;
      continue;
    }
    return import(pathToFileURL(file).href);
  }
  throw new Error('The Foundation SDK at ' + sdk + ' does not contain its Vite plugin.');
}

const { foundation } = await loadFoundation();

export default defineConfig({
  site: 'https://lang.foundation',
  output: 'static',
  compressHTML: false,
  build: { format: 'directory' },
  devToolbar: { enabled: false },
  vite: {
    plugins: [foundation({ repl: true, linked: {
      './src/examples/greeting-ui.fn': {
        package: 'website.examples',
        sources: ['./examples/website/src/greeting.fn'],
      },
      './src/examples/order-ui.fn': {
        package: 'website.examples',
        sources: ['./examples/website/src/order.fn'],
      },
    } })],
  },
});
