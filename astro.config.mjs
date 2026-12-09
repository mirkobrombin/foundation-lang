import { defineConfig } from 'astro/config';

export default defineConfig({
  site: 'https://lang.foundation',
  output: 'static',
  compressHTML: false,
  build: { format: 'preserve' },
  devToolbar: { enabled: false },
});
