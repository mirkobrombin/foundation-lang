import { defineConfig } from 'astro/config';
import { foundation } from '@foundation-lang/vite';

export default defineConfig({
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
