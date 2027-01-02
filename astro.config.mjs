import { pathToFileURL } from 'node:url';
import { createHash } from 'node:crypto';
import { readFileSync, writeFileSync } from 'node:fs';
import { defineConfig } from 'astro/config';

/* The long films of the series are assets of a release of Strata, because they are too big for a Git repository. The build puts them in the site. FILMS names a folder that has them already. */
const episodes = 'https://github.com/mirkobrombin/strata/releases/download/hold-on/';
const films = {
  'episode-3.mp4': '1cb0c835f287517081c45ce08302cd3da828b5cc080090fd89ff0e9b32087edb',
  'episode-4.mp4': '5cb491ee0c19ee26488499e6f5951f625330138400da25270b1206bbb2a01822',
};
const downloadFilms = {
  name: 'films',
  hooks: {
    'astro:build:done': async ({ dir }) => {
      for (const [name, sum] of Object.entries(films)) {
        const film = process.env.FILMS ? readFileSync(process.env.FILMS + '/' + name) : await download(episodes + name);
        if (createHash('sha256').update(film).digest('hex') !== sum) throw new Error(name + ' is not the film that the site expects');
        writeFileSync(new URL('strata/hold-on/' + name, dir), film);
      }
    },
  },
};

async function download(url) {
  for (let tries = 1; ; tries++) {
    try {
      const answer = await fetch(url);
      if (!answer.ok) throw new Error(url + ' answers ' + answer.status);
      return Buffer.from(await answer.arrayBuffer());
    } catch (error) {
      if (tries === 4) throw error;
    }
  }
}

// The plugin comes with the SDK, so its version is that of the compiler.
const sdk = process.env.FOUNDATION_SDK_ROOT;
const { foundation } = await import(sdk ? pathToFileURL(`${sdk}/share/foundation/vite/index.mjs`).href : '@foundation-lang/vite');

export default defineConfig({
  integrations: [downloadFilms],
  site: 'https://lang.foundation',
  output: 'static',
  compressHTML: false,
  build: { format: 'directory' },
  devToolbar: { enabled: false },
  vite: {
    worker: { plugins: () => [foundation()] },
    plugins: [foundation({ repl: true, linked: {
      './src/news/javascript/demos.fn': {
        package: 'website.news',
        sources: ['./src/news/javascript/captions.fn', './src/news/javascript/looper.fn'],
      },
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
