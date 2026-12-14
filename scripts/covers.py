from pathlib import Path
import re
import sys
from urllib.parse import urlparse

from playwright.sync_api import sync_playwright


root = Path(__file__).resolve().parents[1]
dist = root / "dist"
cover_dir = root / "public" / "covers"
cover_dir.mkdir(exist_ok=True)
logo = (root / "public/assets/foundation.svg").read_text()

template = """<!doctype html>
<meta charset="utf-8">
<style>
  :root { color-scheme: dark; }
  * { box-sizing: border-box; }
  body { margin: 0; width: 1200px; height: 630px; background: #171419; color: #fff;
         font: 28px/1.45 system-ui, sans-serif; }
  body::after { content: ''; position: absolute; inset: 0; pointer-events: none;
    background: repeating-linear-gradient(45deg, transparent 0 42px, #ffffff15 42px 43px),
                repeating-linear-gradient(-45deg, transparent 0 42px, #ffffff15 42px 43px);
    mask-image: radial-gradient(ellipse at bottom right, #000, transparent 72%); }
  main { position: relative; z-index: 1; display: flex; flex-direction: column;
         justify-content: center; height: 100%; padding: 82px; }
  .brand { display: flex; align-items: center; gap: 18px; font-size: 30px; font-weight: 650; }
  .brand svg { width: 58px; height: 58px; }
  h1 { font-size: 76px; line-height: 1.08; letter-spacing: -0.035em; margin: 34px 0 18px; }
  p { color: #d7ccd5; max-width: 930px; margin: 0; }
</style>
<main>
  <div class="brand">LOGO <span>Foundation Lang</span></div>
  <h1></h1>
  <p></p>
</main>
"""

with sync_playwright() as playwright:
    options = {"executable_path": sys.argv[1]} if len(sys.argv) > 1 else {}
    browser = playwright.chromium.launch(**options)
    page = browser.new_page(viewport={"width": 1200, "height": 630}, color_scheme="dark")
    sources = [dist / sys.argv[2]] if len(sys.argv) > 2 else sorted(dist.rglob("index.html"))
    for source in sources:
        page.goto(source.as_uri(), wait_until="domcontentloaded")
        image = page.locator('meta[property="og:image"]').get_attribute("content", timeout=1000)
        name = Path(urlparse(image).path).name
        assert re.fullmatch(r"[a-z0-9-]+\.png", name), image
        title = page.title().removesuffix(" | Foundation Lang")
        description = page.locator('meta[name="description"]').get_attribute("content")
        page.set_content(template.replace("LOGO", logo))
        if name == "javascript.png":
            vite = (root / "public/assets/vite.svg").read_text()
            page.locator(".brand").evaluate(
                "(el, logos) => el.innerHTML = logos[0] + '<span>+</span>' + logos[1]",
                [vite, logo],
            )
        if title == "Foundation Lang":
            page.locator(".brand span").evaluate("(el) => el.remove()")
        page.locator("h1").evaluate("(el, text) => el.textContent = text", title)
        page.locator("p").evaluate("(el, text) => el.textContent = text", description)
        assert page.locator("p").bounding_box()["y"] + page.locator("p").bounding_box()["height"] < 630, title
        page.screenshot(path=cover_dir / name)
        print(name)
    browser.close()
