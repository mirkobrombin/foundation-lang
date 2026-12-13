import { docs } from '../docs.mjs';
import { absolute, pages } from '../site.mjs';

export function getStaticPaths() {
  return Object.keys({ ...pages, ...docs }).filter((path) => path !== '/' && !['/book/', '/book/es/', '/book/it/'].includes(path))
    .map((path) => ({ params: { legacy: path.slice(1, -1) }, props: { path } }));
}

export function GET({ props }) {
  const { path } = props;
  return new Response(`<!doctype html>
<html lang="en">
<head>
<meta charset="utf-8">
<title>Foundation Lang</title>
<link rel="canonical" href="${absolute(path)}">
<meta name="robots" content="noindex, follow">
<script>location.replace(${JSON.stringify(path)} + location.search + location.hash)</script>
<meta http-equiv="refresh" content="0; url=${path}">
</head>
<body><a href="${path}">Continue to Foundation Lang</a></body>
</html>
`, { headers: { 'Content-Type': 'text/html; charset=utf-8' } });
}
