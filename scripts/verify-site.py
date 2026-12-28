from html.parser import HTMLParser
import json
from pathlib import Path
import struct
from urllib.parse import unquote, urljoin, urlparse
import xml.etree.ElementTree as ET


root = Path(__file__).resolve().parents[1] / "dist"
origin = "https://lang.foundation"


class Head(HTMLParser):
    def __init__(self):
        super().__init__()
        self.meta = {}
        self.links = []
        self.references = []
        self.structured = []
        self.in_json = False

    def handle_starttag(self, tag, attributes):
        attrs = dict(attributes)
        self.references.extend((tag, value) for key, value in attributes if key in {"href", "src"} and value)
        if tag == "meta" and (key := attrs.get("name", attrs.get("property"))):
            self.meta[key] = attrs.get("content")
        if tag == "link":
            self.links.append(attrs)
        if tag == "script":
            self.in_json = attrs.get("type") == "application/ld+json"

    def handle_endtag(self, tag):
        if tag == "script":
            self.in_json = False

    def handle_data(self, data):
        if self.in_json:
            self.structured.extend(json.loads(data)["@graph"])


indexed = set()
metadata_pages = 0
pages = sorted(root.rglob("index.html"))
for path in pages:
    rel = path.relative_to(root).as_posix()
    canonical = origin + "/" + rel.removesuffix("index.html")
    head = Head()
    document = path.read_text()
    head.feed(document.split("</head>", 1)[0])
    body = Head()
    body.feed(document.split("</head>", 1)[1])
    for tag, value in head.references + body.references:
        url = urlparse(urljoin(canonical, value))
        if url.netloc != urlparse(origin).netloc:
            continue
        target = root / unquote(url.path.lstrip("/"))
        assert target.is_file() or (target / "index.html").is_file(), (rel, value)
        assert tag != "a" or not url.path.endswith(".html"), (rel, value)
    if rel in {"sudoku/index.html", "breakpoint/index.html"}:
        assert "noindex" in head.meta["robots"], rel
        assert any(tag == "script" and value.endswith(".js") for tag, value in head.references), rel
        assert any(tag == "link" and value.endswith(".css") for tag, value in head.references), rel
        continue
    if rel == "play/snowfight/index.html":
        assert [link["href"] for link in head.links if link.get("rel") == "canonical"] == [canonical], rel
        assert head.meta["og:description"] == head.meta["description"] and head.meta["og:url"] == canonical, rel
        card = path.with_name("card.png").read_bytes()
        assert head.meta["og:image"] == head.meta["twitter:image"] == canonical + "card.png", rel
        assert struct.unpack(">2I", card[16:24]) == (1200, 630), rel
        assert path.with_name("snow.wasm").read_bytes().startswith(b"\0asm"), rel
        continue
    if rel == "play/nightmare/index.html":
        assert [link["href"] for link in head.links if link.get("rel") == "canonical"] == [canonical], rel
        assert head.meta["og:description"] == head.meta["description"] and head.meta["og:url"] == canonical, rel
        assert head.meta["og:image"] == head.meta["twitter:image"] == origin + "/covers/nightmare.png", rel
        assert path.with_name("nightmare.wasm").read_bytes().startswith(b"\0asm"), rel
        continue
    if rel == "play/one/index.html":
        assert [link["href"] for link in head.links if link.get("rel") == "canonical"] == [canonical], rel
        assert head.meta["og:description"] == head.meta["description"] and head.meta["og:url"] == canonical, rel
        assert head.meta["og:image"] == head.meta["twitter:image"] == origin + "/covers/one.png", rel
        assert path.with_name("game.wasm").read_bytes().startswith(b"\0asm"), rel
        continue
    if rel.startswith("play/"):
        assert "noindex" in head.meta["robots"], rel
        assert path.with_name("game.wasm").read_bytes().startswith(b"\0asm"), rel
        continue
    metadata_pages += 1
    assert [link["href"] for link in head.links if link["rel"] == "canonical"] == [canonical], rel
    assert head.meta["description"] and head.meta["og:description"] == head.meta["description"], rel
    assert head.meta["og:url"] == canonical and head.meta["twitter:card"] == "summary_large_image", rel
    cover = head.meta["og:image"]
    assert cover.startswith(origin + "/covers/") and cover == head.meta["twitter:image"], rel
    data = (root / urlparse(cover).path.lstrip("/")).read_bytes()
    assert data.startswith(b"\x89PNG\r\n\x1a\n") and struct.unpack(">2I", data[16:24]) == (1200, 630), rel
    assert any(node.get("@id") == canonical + "#page" and node["url"] == canonical for node in head.structured), rel
    assert any(link.get("type") == "application/rss+xml" and link["href"] == "/news/feed.xml" for link in head.links), rel
    if "noindex" not in head.meta["robots"]:
        indexed.add(canonical)
    if rel not in {"index.html", "book/index.html", "book/es/index.html", "book/it/index.html", "events/port-night/index.html"}:
        legacy = root / rel.removesuffix("/index.html")
        redirect = legacy.with_suffix(".html").read_text()
        assert f'link rel="canonical" href="{canonical}"' in redirect, legacy
        assert 'location.search + location.hash' in redirect, legacy
    if rel.startswith("book/"):
        assert {link["hreflang"] for link in head.links if "hreflang" in link} == {"en", "es", "it", "x-default"}, rel

sitemap = ET.parse(root / "sitemap.xml")
assert {loc.text for loc in sitemap.findall("{*}url/{*}loc")} == indexed
assert origin + "/sitemap.xml" in (root / "robots.txt").read_text()
feed = ET.parse(root / "news/feed.xml")
assert feed.findall("channel/item/guid") and feed.findtext("channel/link") == origin + "/news/"
print(f"Verified SEO metadata and covers for {metadata_pages} static pages, {len(indexed)} sitemap URLs, and the news feed.")
