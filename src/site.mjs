import { controls, guides } from './ui/manual.mjs';

const uiDocs = Object.fromEntries([
  ...Object.entries(guides).map(([slug, { title }]) => [slug, `Foundation UI documentation: ${title}.`]),
  ...Object.entries(controls).map(([slug, { title }]) => [slug, `${title} in Foundation UI: how to write it and which tokens it has.`]),
].map(([slug, description]) => ['/ui/docs/' + (slug && slug + '/'), { description }]));
export const origin = 'https://lang.foundation';
export const repository = 'https://github.com/mirkobrombin/foundation-lang';
const latestSdkNews = {
  version: '1.8.0',
  date: '2027-01-02',
  description: 'Programs built with Forge run with fewer instructions, and an edit builds again only the functions it touches. New: an interface toolkit, and TOML, YAML, CSV and command lines in the standard library.',
};
export const kitPost = {
  path: '/foundation-1-8-0/',
  title: 'Foundation 1.8.0: faster programs and a UI toolkit',
  date: '2027-01-02',
  description: 'Programs built with Forge run with fewer instructions, builds after an edit take less time, and one toolkit makes native windows and web pages.',
};
export const runtimePost = {
  path: '/foundation-1-7-9/',
  title: 'Foundation 1.7.9 builds faster on Windows and macOS',
  date: '2026-12-31',
  description: 'The packages for Windows and macOS hold the runtime as native code, and two errors that could give a wrong result are fixed.',
};
export const windowsPost = {
  path: '/foundation-1-7-8/',
  title: 'Foundation 1.7.8 brings Forge to Windows',
  date: '2026-12-30',
  description: 'The backend that builds programs quickly now works on Windows, JSON and SHA-256 are faster on ARM64, and large lists grow faster on Linux.',
};
export const sciencePost = {
  path: '/strata-science/',
  title: 'Strata for scientific calculations',
  date: '2026-12-31',
  description: 'Units, exact sums, charts and records for calculations in Foundation, with two tsunamis, an asteroid and a solar eclipse to run in the browser.',
};
export const debuggerPost = {
  path: '/foundation-1-7-7/',
  title: 'Foundation 1.7.7 shows your values in gdb and lldb',
  date: '2026-12-30',
  description: 'Debuggers show lists, maps, texts and enums as you write them, nine bugs are fixed, and the fast backend Forge now builds for the Mac.',
};
export const syntaxPost = {
  path: '/foundation-1-7-6/',
  title: 'New syntax in Foundation 1.7.6',
  date: '2026-12-29',
  description: 'Values inside texts, ranges, the ? operator, match on numbers and texts, short strings without allocations, and fixes for eleven compiler bugs.',
};
export const speedPost = {
  path: '/foundation-1-7-5/',
  title: 'Foundation 1.7.5 has faster loops, lists and trees',
  date: '2026-12-28',
  description: 'What got faster since 1.7.4, how it does next to Rust and Blood, and two memory bugs that are now fixed.',
};
export const forgePost = {
  path: '/forge-1-7-4/',
  title: 'Foundation 1.7.4 rebuilds a small program in 10 ms',
  date: '2026-12-28',
  description: 'Foundation is a compiled language with its own backend, Forge. I measured how fast it builds and how fast its programs run, next to Rust and Blood.',
};
export const verificationPost = {
  path: '/verifiability/',
  title: 'Introducing verifiability and the Forge backend',
  date: '2026-12-24',
  description: 'Foundation 1.6 can prove function contracts at compile time. Foundation 1.7 adds Forge, an experimental backend that generates machine code directly.',
};
export const sdkVersion = latestSdkNews.version;
const strataSource = 'https://github.com/mirkobrombin/strata';
const strataVersion = '0.7.0';
export const strata = { version: strataVersion, day: '31 December 2026', source: strataSource, release: strataSource + '/releases/tag/v' + strataVersion };
export const author = { '@type': 'Person', name: 'Mirko Brombin', url: 'https://github.com/mirkobrombin' };

export const javascriptLaunchPost = {
  path: '/foundation-for-javascript/',
  title: 'Foundation for JavaScript',
  date: '2026-12-14',
  description: 'I wanted to write this site in Foundation. Now you can start a Vite app in .fn or use Foundation for one part of a JavaScript or TypeScript project.',
};

export const sintyBuildPost = {
  path: '/sinty-build/',
  title: 'Why a Sinty desktop build took hours',
  date: '2026-12-13',
  description: 'I build the Singularity desktop shell in Foundation. When it started taking hours to compile, one plugin showed me where to look.',
};

export const sintyTimingPost = {
  path: '/sinty-build-timings/',
  title: 'What I look at when a Sinty build gets slow',
  date: '2026-12-13',
  description: 'I put a timer on Foundation builds after a slow Sinty desktop build. Here is what I learned by timing Regionpicker and rebuilding a small program after an edit.',
};

export const pages = {
  '/': { description: 'Foundation is a programming language for native programs. The compiler finds mistakes with memory before you run the code, without a garbage collector. Download it for Linux, macOS and Windows.' },
  '/getting-started/': { description: 'Install Foundation, run a small web server on your computer and see what the compiler says when you break it.' },
  '/compiler/': { description: 'How Foundation turns your code into a native program, and when to choose LLVM, Forge or C.' },
  '/javascript/': { description: 'Write a web app in Foundation with Vite, or use one Foundation file in the JavaScript or TypeScript app you already have.' },
  '/fnsh/': { description: 'fnsh is a Linux command shell, like Bash, where you write Foundation. Try code line by line, start programs and save your lines as a script.', kind: 'TechArticle' },
  '/coding-agents/': { description: 'Let your coding agent read the Foundation reference, start a project and check its code with the compiler.', kind: 'TechArticle' },
  '/packages/': { description: 'Find libraries written in Foundation that you can add to your project, or publish your own.', kind: 'CollectionPage' },
  '/package/': { description: 'Browse versions of a package in the Foundation registry.', index: false },
  '/tour/': { description: 'Learn Foundation by changing small programs in the browser, one lesson at a time.', kind: 'CollectionPage' },
  '/examples/': { description: 'Try small Foundation programs in the browser, read their source and play a 3D game of gravity golf.', kind: 'CollectionPage' },
  '/benchmark/': { description: 'Foundation benchmark results with source code, timings, and comparisons against other toolchains.' },
  '/snowfight/': { description: 'Happy holidays from Foundation. Play Snowfight, a first-person snowball game written in Foundation, then flip it over and read the code.' },
  ...uiDocs,
  '/ui/': { description: 'Foundation UI is a package for making the windows and controls of an app. The same code makes a desktop program or a web page.' },
  '/strata/': { description: 'Strata is a toolkit for making 3D games by writing code in Foundation. The games run on Linux, Windows and in the browser. You can play one here.' },
  '/strata/start/': { description: 'Make your first 3D game with Strata: put it together in an editor in your browser, or write it in code for a web page or for Linux.', kind: 'TechArticle' },
  '/strata/made/': { description: 'Games, films and simulations that run in your browser, most of them made with Strata, a toolkit for making 3D programs by writing code.', kind: 'CollectionPage' },
  '/strata/one/': { description: 'One is an adventure in a world made of cubes. Cross eight lands, turn into a golem, a falcon, a serpent and a wolf. Play it free in your browser.' },
  '/strata/nightmare/': { description: 'Nightmare is a horror game in five chapters that you play in first person as Santa. Play it free in your browser, on a computer or a phone.' },
  '/strata/hold-on/': { description: 'Hold On is an animated series without words. Every picture, movement and sound in it comes from code. Watch the first four episodes.' },
  '/science/': { description: 'Sine, exponential, logarithm and other functions for simulations that give the same digits on Linux, Windows and macOS and in the browser. Try it on this page.' },
  '/news/': { description: 'Foundation language and SDK releases, release notes, and project announcements.', kind: 'CollectionPage' },
  [sciencePost.path]: { description: sciencePost.description, kind: 'BlogPosting', date: sciencePost.date },
  [kitPost.path]: { description: kitPost.description, kind: 'BlogPosting', date: kitPost.date },
  [runtimePost.path]: { description: runtimePost.description, kind: 'BlogPosting', date: runtimePost.date },
  [windowsPost.path]: { description: windowsPost.description, kind: 'BlogPosting', date: windowsPost.date },
  [debuggerPost.path]: { description: debuggerPost.description, kind: 'BlogPosting', date: debuggerPost.date },
  [syntaxPost.path]: { description: syntaxPost.description, kind: 'BlogPosting', date: syntaxPost.date },
  [speedPost.path]: { description: speedPost.description, kind: 'BlogPosting', date: speedPost.date },
  [forgePost.path]: { description: forgePost.description, kind: 'BlogPosting', date: forgePost.date },
  [verificationPost.path]: { description: verificationPost.description, kind: 'BlogPosting', date: verificationPost.date },
  [javascriptLaunchPost.path]: { description: javascriptLaunchPost.description, kind: 'BlogPosting', date: javascriptLaunchPost.date },
  [sintyTimingPost.path]: { description: sintyTimingPost.description, kind: 'BlogPosting', date: sintyTimingPost.date },
  [sintyBuildPost.path]: { description: sintyBuildPost.description, kind: 'BlogPosting', date: sintyBuildPost.date },
  '/introducing-foundation/': { description: 'Why Foundation grew out of Go Foundation and how it brings application rules into the language.', kind: 'BlogPosting', date: '2026-12-01' },
  '/foundation-sdk-1-0-2/': { description: 'Release notes for Foundation SDK 1.0.2.', kind: 'TechArticle' },
  '/foundation-sdk-1-1-0/': { description: 'Release notes for Foundation SDK 1.1.0.', kind: 'TechArticle' },
  '/foundation-sdk-1-2-0/': { description: 'Release notes for Foundation SDK 1.2.0.', kind: 'TechArticle' },
  '/foundation-sdk-1-3-0/': { description: 'FreeBSD and SIX cross targets and library changes in Foundation SDK 1.3.0.', kind: 'TechArticle', date: '2026-12-07' },
  '/foundation-sdk-1-4-0/': { description: 'Foundation SDK 1.4.0 introduces the interactive fnsh shell and script runner.', kind: 'TechArticle' },
  '/book/': { description: 'The Foundation Book explains the language and walks through building an application.', book: true },
  '/book/short/': { description: 'A short edition of The Foundation Book.', book: true },
  '/book/it/': { description: "Il libro di Foundation racconta le origini del linguaggio e guida allo sviluppo di un'applicazione.", book: true, lang: 'it' },
  '/book/it/short/': { description: 'La versione breve del libro di Foundation.', book: true, lang: 'it' },
  '/book/es/': { description: 'El libro de Foundation explica el lenguaje y guía el desarrollo de una aplicación.', book: true, lang: 'es' },
  '/book/es/short/': { description: 'La edición breve del libro de Foundation.', book: true, lang: 'es' },
};

export function publicPath(path) {
  return path.replace(/\/index\.html$/, '/').replace(/\.html$/, '/');
}

export const absolute = (path) => new URL(path, origin).href;
export const sdkPath = (kind, path = '') => repository + '/' + kind + '/v' + sdkVersion + path;
export const sdkDownload = (name) => sdkPath('releases/download', '/foundation-' + sdkVersion + '-' + name);

export function bookAlternates(path) {
  const suffix = path.endsWith('/short/') ? 'short/' : '';
  return [
    { lang: 'en', url: absolute('/book/' + suffix) },
    { lang: 'it', url: absolute('/book/it/' + suffix) },
    { lang: 'es', url: absolute('/book/es/' + suffix) },
    { lang: 'x-default', url: absolute('/book/' + suffix) },
  ];
}

export function coverFor(path) {
  if (path.startsWith('/ui/')) return absolute('/covers/foundation.png');
  if (path === javascriptLaunchPost.path) return absolute('/covers/javascript.png');
  if (path === verificationPost.path || path === forgePost.path || path === speedPost.path || path === syntaxPost.path || path === debuggerPost.path || path === windowsPost.path || path === kitPost.path || path === runtimePost.path || path === sciencePost.path || path === '/404.html' || path === '/tour/' || path === '/dev/repl/' || path === sintyBuildPost.path || path === sintyTimingPost.path || path.startsWith('/docs/') || path.startsWith('/events/')) return absolute('/covers/foundation.png');
  const name = path.slice(1).replace(/\/$/, '').replaceAll('/', '-') || 'foundation';
  return absolute('/covers/' + name + '.png');
}

export const latestSdkRelease = {
  ...latestSdkNews,
  title: 'Foundation SDK ' + sdkVersion,
  url: sdkPath('releases/tag'),
};

export const sdkReleases = [
  latestSdkRelease,
  { title: 'Foundation SDK 1.7.11', url: repository + '/releases/tag/v1.7.11', date: '2026-12-31', description: 'The compiler keeps the objects of C files between builds, so programs that use C files build faster from the second time.' },
  { title: 'Foundation SDK 1.7.10', url: repository + '/releases/tag/v1.7.10', date: '2026-12-31', description: 'Packages can be downloaded on Windows, where the tool did not find Git. On Linux and macOS nothing changes.' },
  { title: 'Foundation SDK 1.7.9', url: repository + '/releases/tag/v1.7.9', date: '2026-12-31', description: 'Windows and macOS builds with Forge or C are much shorter, and two errors that could give a wrong result are fixed.' },
  { title: 'Foundation SDK 1.7.8', url: repository + '/releases/tag/v1.7.8', date: '2026-12-30', description: 'Forge, the backend that builds programs quickly, now works on Windows. JSON and SHA-256 are faster on ARM64, and large lists grow faster on Linux.' },
  { title: 'Foundation SDK 1.7.7', url: repository + '/releases/tag/v1.7.7', date: '2026-12-30', description: 'Your values in gdb and lldb, Forge on the Mac, and fixes for nine compiler bugs. Please update and build your programs again.' },
  { title: 'Foundation SDK 1.7.6', url: repository + '/releases/tag/v1.7.6', date: '2026-12-29', description: 'New syntax, short strings that need no memory of their own, and fixes for eleven compiler bugs.' },
  { title: 'Foundation SDK 1.7.5', url: repository + '/releases/tag/v1.7.5', date: '2026-12-28', description: 'Loops, arrays, maps and trees run faster, most of all with Forge. It also fixes programs that could read freed memory.' },
  { title: 'Foundation SDK 1.7.4', url: repository + '/releases/tag/v1.7.4', date: '2026-12-28', description: 'Programs built with Forge run faster, and arrays, maps, dates and SHA-2 come with the compiler. It also fixes programs that could read freed memory.' },
  { title: 'Foundation SDK 1.7.3', url: repository + '/releases/tag/v1.7.3', date: '2026-12-26', description: 'Libraries on Linux build in a fraction of a second with Forge and the C backend, because build-library no longer compiles the C runtime again.' },
  { title: 'Foundation SDK 1.7.2', url: repository + '/releases/tag/v1.7.2', date: '2026-12-26', description: 'The Linux SDKs include the C runtime already compiled, so small programs build with Forge in milliseconds instead of about ten seconds.' },
  { title: 'Foundation SDK 1.7.1', url: repository + '/releases/tag/v1.7.1', date: '2026-12-25', description: 'Shared package libraries load one runtime. The compiler refuses more programs that could read or write freed memory, and Forge is no longer experimental on Linux x86-64.' },
  { title: 'Foundation SDK 1.7.0', url: repository + '/releases/tag/v1.7.0', date: '2026-12-24', description: 'Build with Forge, an experimental native backend for Linux written in Foundation. The SDK also adds faster incremental builds and fixes for the LLVM and C backends.' },
  { title: 'Foundation SDK 1.6.0', url: repository + '/releases/tag/v1.6.0', date: '2026-12-20', description: 'Check function specifications at compile time in Language 2. Inspect the proof obligations and assumptions in a JSON report.' },
  { title: 'Foundation SDK 1.5.3', url: repository + '/releases/tag/v1.5.3', date: '2026-12-19', description: 'Link Foundation package dependencies as shared libraries, link toolchain targets through ThinLTO for incremental builds, and pass --max-errors unlimited to check and build.' },
  { title: 'Foundation SDK 1.5.2', url: repository + '/releases/tag/v1.5.2', date: '2026-12-17', description: 'Contract read parameters receive a view once types are resolved.' },
  { title: 'Foundation SDK 1.5.1', url: repository + '/releases/tag/v1.5.1', date: '2026-12-16', description: 'Keep a cache per thread or track a request across waits with @threadlocal and @tasklocal. Use With to read a value and Edit to update it. The SDK also adds browser and UTF-8 text operations for JavaScript.' },
  { title: 'Foundation SDK 1.5.0', url: repository + '/releases/tag/v1.5.0', date: '2026-12-14', description: 'Build Vite apps in Foundation, use one module inside a JavaScript or TypeScript project, and debug .fn source in the browser. The SDK also adds shared ownership, one-shot closures, and improvements to native builds and package preparation.' },
  { title: 'Foundation SDK 1.4.11', url: repository + '/releases/tag/v1.4.11', date: '2026-12-13', description: 'The self-hosted compiler shares contract dispatch tables. The Windows SDK restores timeouts for MCP project commands.' },
  { title: 'Foundation SDK 1.4.9', url: repository + '/releases/tag/v1.4.9', date: '2026-12-12', description: 'The bootstrap compiler now frees the previous value when a closure replaces an owned capture in LLVM builds.' },
  { title: 'Foundation SDK 1.4.8', url: repository + '/releases/tag/v1.4.8', date: '2026-12-11', description: 'Lint diagnostics keep identifier highlights on UTF-8 character boundaries.' },
  { title: 'Foundation SDK 1.4.7', url: repository + '/releases/tag/v1.4.7', date: '2026-12-11', description: 'Closures can keep and update their own captured state between calls, including when used as native callbacks.' },
  { title: 'Foundation SDK 1.4.6', url: repository + '/releases/tag/v1.4.6', date: '2026-12-10', description: 'The compiler indexes methods by owner and name to speed up semantic analysis.' },
  { title: 'Foundation SDK 1.4.5', url: repository + '/releases/tag/v1.4.5', date: '2026-12-10', description: 'The compiler points to the reserved name, trailing comma, or misplaced else that caused a syntax error.' },
  { title: 'Foundation SDK 1.4.4', url: repository + '/releases/tag/v1.4.4', date: '2026-12-09', description: 'Independent fnsh MCP sessions can run in parallel. The SDK also fixes callback compilation and preserves JSON object field order.' },
  { title: 'Foundation SDK 1.4.3', url: repository + '/releases/tag/v1.4.3', date: '2026-12-09', description: 'Use cd to change directories in an interactive fnsh-sh-compact session.' },
  { title: 'Foundation SDK 1.4.2', url: repository + '/releases/tag/v1.4.2', date: '2026-12-09', description: 'Run Foundation commands through fnsh MCP. C builds now read function values from the task frame.' },
  { title: 'Foundation SDK 1.4.1', url: repository + '/releases/tag/v1.4.1', date: '2026-12-08', description: 'The compiler now checks for AVX support in position-independent x86 code.' },
  { title: 'Foundation SDK 1.4.0', url: absolute('/foundation-sdk-1-4-0/'), date: '2026-12-08', description: 'Interactive shell, cached shebang scripts, and standalone shell binaries for Linux x86_64 and ARM64.' },
  { title: 'Foundation SDK 1.3.1', url: repository + '/releases/tag/v1.3.1', date: '2026-12-08', description: 'The compiler preserves borrows in forwarded contract arguments and nested closures. It can infer generic callback types from earlier arguments.' },
  { title: 'Foundation SDK 1.3.0', url: absolute('/foundation-sdk-1-3-0/'), date: '2026-12-07', description: 'FreeBSD and SIX cross targets, read-only JSON documents, and byte buffer replacement.' },
  { title: 'Foundation SDK 1.2.3', url: repository + '/releases/tag/v1.2.3', date: '2026-12-06', description: 'Release discarded match values on early return and loop exits.' },
  { title: 'Foundation SDK 1.2.2', url: repository + '/releases/tag/v1.2.2', date: '2026-12-05', description: 'Release owned values when a loop returns after a reassignment inside a match.' },
  { title: 'Foundation SDK 1.2.1', url: repository + '/releases/tag/v1.2.1', date: '2026-12-05', description: 'Coding agents can see when a new SDK is available and read its release notes.' },
  { title: 'Foundation SDK 1.2.0', url: absolute('/foundation-sdk-1-2-0/'), date: '2026-12-04', description: 'Self-hosted foundationc by default, local MCP tooling via foundation-mcp, and LLVM bitcode host builds.' },
  { title: 'Foundation SDK 1.1.0', url: absolute('/foundation-sdk-1-1-0/'), date: '2026-12-03', description: 'C-compatible struct layouts, inline Linux syscalls, and iterative JSON parsing and cleanup.' },
  { title: 'Foundation SDK 1.0.2', url: absolute('/foundation-sdk-1-0-2/'), date: '2026-12-02', description: 'Inline checked arithmetic, TLS descriptors for Linux shared libraries, and self-hosted package fetching.' },
  { title: 'Foundation SDK 1.0.1', url: repository + '/releases/tag/v1.0.1', date: '2026-11-30', description: 'Fixes cleanup of temporary values and ships OpenSSL provider bindings. Language 1 and ABI 1 stay the same.' },
  { title: 'Foundation SDK 1.0.0', url: repository + '/releases/tag/v1.0.0', date: '2026-11-27', description: 'The first stable SDK release, with downloads for Linux, macOS, and Windows.' },
];

export const news = [
  { ...kitPost, url: absolute(kitPost.path) },
  { ...runtimePost, url: absolute(runtimePost.path) },
  { ...windowsPost, url: absolute(windowsPost.path) },
  { ...debuggerPost, url: absolute(debuggerPost.path) },
  { ...syntaxPost, url: absolute(syntaxPost.path) },
  { ...speedPost, url: absolute(speedPost.path) },
  { ...forgePost, url: absolute(forgePost.path) },
  { ...verificationPost, url: absolute(verificationPost.path) },
  { ...javascriptLaunchPost, url: absolute(javascriptLaunchPost.path) },
  { ...sintyTimingPost, url: absolute(sintyTimingPost.path) },
  { ...sintyBuildPost, url: absolute(sintyBuildPost.path) },
  ...sdkReleases,
  { title: 'Introducing Foundation', url: absolute('/introducing-foundation/'), date: '2026-12-01', description: 'Moving from Go Foundation libraries to a compiled language with application contracts in source.' },
].sort((a, b) => b.date.localeCompare(a.date));
