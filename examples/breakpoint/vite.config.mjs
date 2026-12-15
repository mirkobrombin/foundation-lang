import { foundation } from '@foundation-lang/vite';
import { defineConfig } from 'vite';

export default defineConfig({
  base: './',
  build: { sourcemap: true, minify: false },
  plugins: [foundation()],
});
