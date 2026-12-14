import { existsSync } from 'node:fs';
import { join } from 'node:path';
import { pathToFileURL } from 'node:url';
import tailwindcss from '@tailwindcss/vite';
import { defineConfig } from 'vite';

const sdk = process.env.FOUNDATION_SDK_ROOT;
if (!sdk) throw new Error('Set FOUNDATION_SDK_ROOT to a Foundation SDK with JavaScript support.');

const entry = ['share/foundation/vite/index.mjs', 'tools/vite/index.mjs']
  .map(file => join(sdk, file))
  .find(existsSync);
if (!entry) throw new Error('The Foundation SDK does not contain its Vite plugin.');

const { foundation } = await import(pathToFileURL(entry).href);

export default defineConfig({
  base: './',
  plugins: [foundation(), tailwindcss()],
});
