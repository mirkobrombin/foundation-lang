const react = `import { useState } from "react"
import { ReadingProgress } from "./reading.fn"
import "./reading.css"

const initialBooks = {books}

export default function App() {
  const [books, setBooks] = useState(initialBooks)
  const read = books.filter(book => book.read).length

  function mark(title: string, value: boolean) {
    setBooks(items => items.map(book =>
      book.title === title ? { ...book, read: value } : book
    ))
  }

  return (
    <main className="reading-app" data-accent="react">
      <h1 className="reading-title">Reading list</h1>
      <output className="reading-count" aria-live="polite">
        {ReadingProgress(books.length, read)}
      </output>
      <progress value={read} max={books.length}
        aria-label="Reading progress" />
      <ul className="reading-books">
        {books.map(book => (
          <li key={book.title}>
            <label className="reading-book">
              <input type="checkbox" checked={book.read}
                onChange={event => mark(book.title, event.currentTarget.checked)} />
              <span>{book.title}</span>
            </label>
          </li>
        ))}
      </ul>
    </main>
  )
}`;

const vue = `<script setup lang="ts">
import { computed, ref } from "vue"
import { ReadingProgress } from "./reading.fn"
import "./reading.css"

const books = ref({books})
const read = computed(() => books.value.filter(book => book.read).length)
</script>

<template>
  <main class="reading-app" data-accent="vue">
    <h1 class="reading-title">Reading list</h1>
    <output class="reading-count" aria-live="polite">{{ ReadingProgress(books.length, read) }}</output>
    <progress :value="read" :max="books.length" aria-label="Reading progress" />
    <ul class="reading-books">
      <li v-for="book in books" :key="book.title">
        <label class="reading-book">
          <input type="checkbox" v-model="book.read" />
          <span>{{ book.title }}</span>
        </label>
      </li>
    </ul>
  </main>
</template>`;

const astro = `---
import { ReadingProgress } from "../reading.fn"
import "../reading.css"

const books = {books}
const read = books.filter(book => book.read).length
---

<main class="reading-app" data-accent="astro">
  <h1 class="reading-title">Reading list</h1>
  <output class="reading-count" aria-live="polite">{ReadingProgress(books.length, read)}</output>
  <progress value={read} max={books.length} aria-label="Reading progress" />
  <ul class="reading-books">
    {books.map(book => (
      <li>
        <label class="reading-book">
          <input type="checkbox" checked={book.read} />
          <span>{book.title}</span>
        </label>
      </li>
    ))}
  </ul>
</main>

<script>
  import { ReadingProgress } from "../reading.fn"

  const app = document.querySelector(".reading-app")!
  const books = [...app.querySelectorAll<HTMLInputElement>('input[type="checkbox"]')]
  const count = app.querySelector<HTMLOutputElement>(".reading-count")!
  const progress = app.querySelector("progress")!

  app.addEventListener("change", () => {
    const read = books.filter(book => book.checked).length
    count.value = ReadingProgress(books.length, read)
    progress.value = read
  })
</script>`;

const svelte = `<script lang="ts">
  import { ReadingProgress } from "./reading.fn"
  import "./reading.css"

  let books = $state({books})
  let read = $derived(books.filter(book => book.read).length)
</script>

<main class="reading-app" data-accent="svelte">
  <h1 class="reading-title">Reading list</h1>
  <output class="reading-count" aria-live="polite">{ReadingProgress(books.length, read)}</output>
  <progress value={read} max={books.length} aria-label="Reading progress" />
  <ul class="reading-books">
    {#each books as book (book.title)}
      <li>
        <label class="reading-book">
          <input type="checkbox" bind:checked={book.read} />
          <span>{book.title}</span>
        </label>
      </li>
    {/each}
  </ul>
</main>`;

const solid = `import { For } from "solid-js"
import { createStore } from "solid-js/store"
import { ReadingProgress } from "./reading.fn"
import "./reading.css"

export default function App() {
  const [books, setBooks] = createStore({books})
  const read = () => books.filter(book => book.read).length

  return (
    <main class="reading-app" data-accent="solid">
      <h1 class="reading-title">Reading list</h1>
      <output class="reading-count" aria-live="polite">
        {ReadingProgress(books.length, read())}
      </output>
      <progress value={read()} max={books.length} aria-label="Reading progress" />
      <ul class="reading-books">
        <For each={books}>{(book, index) => (
          <li>
            <label class="reading-book">
              <input type="checkbox" checked={book.read}
                onChange={event => setBooks(index(), "read", event.currentTarget.checked)} />
              <span>{book.title}</span>
            </label>
          </li>
        )}</For>
      </ul>
    </main>
  )
}`;

function viteConfig(plugin, from, named = false) {
    const imported = named ? `{ ${plugin} }` : plugin;
    return `import { defineConfig } from "vite"
import { foundation } from "@foundation-lang/vite"
import ${imported} from "${from}"

export default defineConfig({
  plugins: [${plugin}(), foundation()],
})`;
}

const astroConfig = `import { defineConfig } from "astro/config"
import { foundation } from "@foundation-lang/vite"

export default defineConfig({
  vite: { plugins: [foundation()] },
})`;

export const frameworks = [
    { id: 'react', name: 'React', file: 'App.tsx', source: react,
        config: viteConfig('react', '@vitejs/plugin-react'), book: 'Designing Interfaces' },
    { id: 'vue', name: 'Vue', file: 'App.vue', source: vue,
        config: viteConfig('vue', '@vitejs/plugin-vue'), book: 'A Book Apart' },
    { id: 'astro', name: 'Astro', file: 'index.astro', source: astro,
        config: astroConfig, configFile: 'astro.config.mjs', book: 'A Web of Our Own' },
    { id: 'svelte', name: 'Svelte', file: 'App.svelte', source: svelte,
        config: viteConfig('svelte', '@sveltejs/vite-plugin-svelte', true), book: 'The Web Ahead' },
    { id: 'solid', name: 'Solid', file: 'App.tsx', source: solid,
        config: viteConfig('solid', 'vite-plugin-solid'), book: 'Designing Data-Intensive Applications' },
].map(({ book, source, ...framework }) => {
    const books = [
        { title: 'The Foundation Book', read: true },
        { title: book, read: false },
        { title: 'Notes on a New Language', read: false },
    ];
    const indent = framework.id === 'solid' || framework.id === 'svelte' ? '  ' : '';
    const items = books.map(item => `  { title: ${JSON.stringify(item.title)}, read: ${item.read} },`);
    const data = '[' + [...items, ']'].map(line => '\n' + indent + line).join('');
    return { ...framework, books, source: source.replace('{books}', data) };
});
