export const origin = 'https://lang.foundation';
export const repository = 'https://github.com/mirkobrombin/foundation-lang';
const latestSdkNews = {
  version: '1.4.9',
  date: '2026-12-12',
  description: 'The bootstrap compiler now frees the previous value when a closure replaces an owned capture in LLVM builds.',
};
export const sdkVersion = latestSdkNews.version;
export const author = { '@type': 'Person', name: 'Mirko Brombin', url: 'https://github.com/mirkobrombin' };

export const pages = {
  '/': { description: 'Foundation is a compiled programming language with explicit ownership and compile-time checks for application rules. Download the SDK for Linux, macOS, and Windows.' },
  '/getting-started/': { description: 'Install the Foundation SDK and build and run your first Foundation program.' },
  '/compiler/': { description: 'How Foundation compiles native code with LLVM or C11 and how the SDK compiler bootstraps.' },
  '/fnsh/': { description: 'Write Foundation at the terminal, run shebang scripts, and give coding agents independent fnsh sessions over MCP.', kind: 'TechArticle' },
  '/coding-agents/': { description: 'Connect coding agents to the Foundation SDK reference, project templates, compiler checks, and fnsh over MCP.', kind: 'TechArticle' },
  '/packages/': { description: 'Search the Foundation package registry and browse published versions.', kind: 'CollectionPage' },
  '/package/': { description: 'Browse versions of a package in the Foundation registry.', index: false },
  '/examples/': { description: 'Run Foundation examples for state machines, ownership, workflows, and play the Orbital Links 3D game.', kind: 'CollectionPage' },
  '/benchmark/': { description: 'Foundation benchmark results with source code, timings, and comparisons against other toolchains.' },
  '/news/': { description: 'Foundation language and SDK releases, release notes, and project announcements.', kind: 'CollectionPage' },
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
  const name = path.slice(1).replace(/\/$/, '').replaceAll('/', '-') || 'foundation';
  return absolute('/covers/' + name + '.png');
}

export const latestSdkRelease = {
  ...latestSdkNews,
  title: 'Foundation SDK ' + sdkVersion,
  url: sdkPath('releases/tag'),
};

export const sdkPatchReleases = [
  latestSdkRelease,
  { title: 'Foundation SDK 1.4.8', url: repository + '/releases/tag/v1.4.8', date: '2026-12-11', description: 'Lint diagnostics keep identifier highlights on UTF-8 character boundaries.' },
  { title: 'Foundation SDK 1.4.7', url: repository + '/releases/tag/v1.4.7', date: '2026-12-11', description: 'Closures can keep and update their own captured state between calls, including when used as native callbacks.' },
  { title: 'Foundation SDK 1.4.6', url: repository + '/releases/tag/v1.4.6', date: '2026-12-10', description: 'The compiler indexes methods by owner and name to speed up semantic analysis.' },
  { title: 'Foundation SDK 1.4.5', url: repository + '/releases/tag/v1.4.5', date: '2026-12-10', description: 'The compiler points to the reserved name, trailing comma, or misplaced else that caused a syntax error.' },
  { title: 'Foundation SDK 1.4.4', url: repository + '/releases/tag/v1.4.4', date: '2026-12-09', description: 'Independent fnsh MCP sessions can run in parallel. The SDK also fixes callback compilation and preserves JSON object field order.' },
];

export const news = [
  ...sdkPatchReleases,
  { title: 'Foundation SDK 1.4.0', url: absolute('/foundation-sdk-1-4-0/'), description: 'Interactive shell, cached shebang scripts, and standalone shell binaries for Linux x86_64 and ARM64.' },
  { title: 'Foundation SDK 1.3.0', url: absolute('/foundation-sdk-1-3-0/'), date: '2026-12-07', description: 'FreeBSD and SIX cross targets, read-only JSON documents, and byte buffer replacement.' },
  { title: 'Introducing Foundation', url: absolute('/introducing-foundation/'), date: '2026-12-01', description: 'Moving from Go Foundation libraries to a compiled language with application contracts in source.' },
];
