from html import escape
from pathlib import Path
import re
from zipfile import ZIP_DEFLATED, ZipFile

import markdown

root = Path(__file__).resolve().parent
editions = {
    "en": {
        "title": "The Foundation Book",
        "deck": "The libraries that came before Foundation, the language they led to, and an application to build along the way.",
        "short": "Read the short version",
        "full": "Read the full book",
        "download": "Download the examples",
        "start": "Start with the first executable",
        "contents": "Contents",
        "languages": "Languages",
    },
    "es": {
        "title": "El libro de Foundation",
        "deck": "Las bibliotecas anteriores a Foundation, el lenguaje al que dieron lugar y una aplicación que construir durante el recorrido.",
        "short": "Leer la versión breve",
        "full": "Leer el libro completo",
        "download": "Descargar los ejemplos",
        "start": "Empezar por el primer ejecutable",
        "contents": "Índice",
        "languages": "Idiomas",
    },
    "it": {
        "title": "Il libro di Foundation",
        "deck": "Le librerie che hanno preceduto Foundation, il linguaggio a cui hanno dato origine e un'applicazione da costruire lungo il percorso.",
        "short": "Leggi la versione breve",
        "full": "Leggi il libro completo",
        "download": "Scarica gli esempi",
        "start": "Inizia dal primo eseguibile",
        "contents": "Indice",
        "languages": "Lingue",
    },
}


def render_markdown(source):
    body = markdown.markdown(source, extensions=["fenced_code", "tables"])
    return re.sub(r"(<pre>.*?</pre>)", r'<div class="snippet">\1</div>', body, flags=re.S)


def write_page(language, filename, title, deck, actions, links, body):
    strings = editions[language]
    directory = root if language == "en" else root / language
    prefix = "" if language == "en" else "../"
    brand = escape(strings["title"])
    language_links = []
    for code in editions:
        target = filename if code == language else prefix + ("" if code == "en" else f"{code}/") + filename
        current = ' aria-current="true"' if code == language else ""
        language_links.append(f'<a href="{target}" lang="{code}" hreflang="{code}"{current}>{code.upper()}</a>')
    switcher = " ".join(language_links)
    outline = (
        f'<aside class="article-outline" aria-label="{strings["contents"]}"><ul>\n{links}\n</ul></aside>'
        if links else ""
    )
    heading = escape(title)
    page_title = heading if filename == "index.html" else f"{heading} | {brand}"
    lead = f'<p class="news-deck">{escape(deck)}</p>' if deck else ""
    page = f"""<!doctype html>
<html lang="{language}">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>{page_title}</title>
<link rel="icon" href="{prefix}foundation.svg" type="image/svg+xml">
<link rel="stylesheet" href="{prefix}site.css">
<link rel="stylesheet" href="{prefix}book.css">
</head>
<body class="news-page">
<header>
    <nav aria-label="{brand}"><ul>
        <li class="site-brand"><a href="./"><img class="mark" src="{prefix}foundation.svg" width="24" height="24" alt="">{brand}</a></li>
        <li class="book-languages" aria-label="{strings["languages"]}">{switcher}</li>
    </ul></nav>
</header>
<main class="page-width">
    <article class="news-article">
        <div class="news-masthead">
            <h1>{heading}</h1>
            {lead}
            <div class="book-links">{actions}</div>
        </div>
        <div class="{'news-article-layout' if links else 'book-short-layout'}">
            {outline}
            <div class="article-copy">
                {body}
            </div>
        </div>
    </article>
</main>
</body>
</html>
"""
    (directory / filename).write_text("\n".join(line.rstrip() for line in page.splitlines()) + "\n", encoding="utf-8")


for language, strings in editions.items():
    directory = root if language == "en" else root / language
    prefix = "" if language == "en" else "../"
    contents = []
    article = []
    for part in sorted((directory / "chapters").glob("*.md")):
        title, *lines = part.read_text(encoding="utf-8").splitlines()
        title = escape(title.removeprefix("# "))
        contents.append(f'<li><a href="#{part.stem}">{title}</a></li>')
        body = render_markdown("\n".join(lines))
        body = body.replace(f'href="{prefix}../examples/', f'href="{prefix}examples/')
        body = re.sub(r"<h2>(\d+)\. (.*?)</h2>", r'<h3 id="chapter-\1">\1. \2</h3>', body)
        body = re.sub(r"<h2>([A-C])\. (.*?)</h2>", r'<h3 id="appendix-\1">\1. \2</h3>', body)
        article.append(f'<section><h2 id="{part.stem}">{title}</h2>\n{body}\n</section>')

    download = f'<a href="{prefix}foundation-book-examples.zip" download>{strings["download"]}</a>'
    actions = (
        f'<a class="action-link" href="short.html">{strings["short"]} <span aria-hidden="true">&rarr;</span></a>'
        f'<a href="#chapter-5">{strings["start"]}</a>{download}'
    )
    write_page(language, "index.html", strings["title"], strings["deck"], actions, "\n".join(contents), "\n".join(article))

    title, *summary = (directory / "short.md").read_text(encoding="utf-8").splitlines()
    actions = f'<a class="action-link" href="./">{strings["full"]}</a>{download}'
    write_page(language, "short.html", title.removeprefix("# "), "", actions, "", render_markdown("\n".join(summary)))

with ZipFile(root / "foundation-book-examples.zip", "w", ZIP_DEFLATED) as archive:
    for source in sorted((root / "examples").rglob("*")):
        if source.is_file() and source.suffix in ("", ".md", ".fn", ".c", ".package", ".lock"):
            archive.write(source, Path("foundation-book") / source.relative_to(root))
