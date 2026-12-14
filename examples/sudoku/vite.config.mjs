import { foundation } from '@foundation-lang/vite';
import tailwindcss from '@tailwindcss/vite';
import { defineConfig } from 'vite';

export default defineConfig({
  base: './',
  plugins: [foundation(), tailwindcss()],
});
