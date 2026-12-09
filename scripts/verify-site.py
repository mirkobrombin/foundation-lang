from html.parser import HTMLParser
import json
from pathlib import Path
import struct
from urllib.parse import urlparse
import xml.etree.ElementTree as ET


root = Path(__file__).resolve().parents[1] / "dist"
origin = "https://lang.foundation"


class Head(HTMLParser):
    def __init__(self):
        super().__init__()
        self.meta = {}
        self.links = []
        self.structured = []
        self.in_json = False

    def handle_starttag(self, tag, attributes):
        attrs = dict(attributes)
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
pages = sorted(root.rglob("*.html"))
for path in pages:
    rel = path.relative_to(root).as_posix()
    canonical = origin + "/" + rel.removesuffix("index.html")
    head = Head()
    head.feed(path.read_text().split("</head>", 1)[0])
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
    if rel.startswith("book/"):
        assert {link["hreflang"] for link in head.links if "hreflang" in link} == {"en", "es", "it", "x-default"}, rel

sitemap = ET.parse(root / "sitemap.xml")
assert {loc.text for loc in sitemap.findall("{*}url/{*}loc")} == indexed
assert origin + "/sitemap.xml" in (root / "robots.txt").read_text()
feed = ET.parse(root / "news/feed.xml")
assert feed.findall("channel/item/guid") and feed.findtext("channel/link") == origin + "/news.html"
print(f"Verified SEO metadata and covers for {len(pages)} static pages, {len(indexed)} sitemap URLs, and the news feed.")
