import json
import re
import tempfile
import unittest
from html import unescape
from html.parser import HTMLParser
from pathlib import Path
from urllib.parse import unquote, urlsplit

import sitegen


class Page(HTMLParser):
    def __init__(self, path):
        super().__init__(convert_charrefs=True)
        self.ids = []
        self.links = []
        self.tags = []
        self.elements = []
        self.current = []
        self.headings = []
        self.in_main = False
        self.heading = None
        self.feed(path.read_text(encoding="utf-8"))

    def handle_starttag(self, tag, attrs):
        attrs = dict(attrs)
        self.tags.append(tag)
        self.elements.append((tag, attrs))
        if "id" in attrs:
            self.ids.append(attrs["id"])
        for attr in ("href", "src"):
            if attr in attrs:
                self.links.append(attrs[attr])
        if attrs.get("aria-current") == "page":
            self.current.append(attrs["href"])
        if tag == "main":
            self.in_main = True
        if self.in_main and tag == "h2":
            self.heading = []

    def handle_endtag(self, tag):
        if tag == "main":
            self.in_main = False
        if tag == "h2" and self.heading is not None:
            self.headings.append("".join(self.heading).strip())
            self.heading = None

    def handle_data(self, data):
        if self.heading is not None:
            self.heading.append(data)


class SiteTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        preview = tempfile.TemporaryDirectory()
        cls.addClassCleanup(preview.cleanup)
        cls.out = Path(preview.name) / "BedrockDynamicSDK"
        sitegen.build(cls.out)
        cls.pages = {path: Page(path) for path in cls.out.rglob("*.html")}

    def test_every_api_is_linked_and_has_only_the_required_sections(self):
        home = self.out / "index.html"
        expected = {home, self.out / "migration.html"}
        for label, folder, pages in sitegen.GROUPS:
            section = self.out / folder / "index.html"
            expected.add(section)
            self.assertIn(f"{folder}/index.html", self.pages[home].links)
            slugs = list(pages)
            for slug, (_, _, _, _, note) in pages.items():
                url = f"{folder}/{slug}.html"
                with self.subTest(url=url):
                    path = self.out / url
                    expected.add(path)
                    self.assertIn("#sdk-host" if slug == "index" else f"{slug}.html", self.pages[section].links)
                    page = self.pages[path]
                    self.assertEqual(page.current, [f"{slug}.html"] * 2)
                    self.assertIn(("nav", {"class": "breadcrumbs", "aria-label": "パンくずリスト"}), page.elements)
                    section_nav = [attrs for tag, attrs in page.elements
                                   if tag == "nav" and attrs.get("class") == "section-pages"]
                    self.assertEqual([nav["aria-label"] for nav in section_nav], [f"{label} のページ"] * 2)
                    neighbors = {attrs["rel"]: attrs["href"] for tag, attrs in page.elements
                                 if tag == "a" and attrs.get("rel") in {"prev", "next"}}
                    index = slugs.index(slug)
                    wanted = {}
                    if index:
                        wanted["prev"] = f"{slugs[index-1]}.html"
                    if index + 1 < len(slugs):
                        wanted["next"] = f"{slugs[index+1]}.html"
                    self.assertEqual(neighbors, wanted)
                    headings = (["ページ一覧", "C++ SDK とホスト"] if slug == "index"
                                else ["最小例", "確認ポイント", "型とメソッド"])
                    self.assertTrue(note)
                    self.assertEqual(page.headings, headings)
        self.assertEqual(set(self.pages), expected)

    def test_internal_links_and_fragments(self):
        for path, page in self.pages.items():
            self.assertEqual(len(page.ids), len(set(page.ids)), path)
            for link in page.links:
                with self.subTest(page=path.relative_to(self.out), link=link):
                    parts = urlsplit(link)
                    if parts.scheme or parts.netloc:
                        continue
                    relative = unquote(parts.path)
                    self.assertFalse(relative.startswith("/"), "GitHub project Pages uses a subpath")
                    target = (path.parent / relative).resolve() if relative else path
                    self.assertTrue(target.is_relative_to(self.out))
                    self.assertTrue(target.is_file(), target)
                    if parts.fragment:
                        self.assertIn(unquote(parts.fragment), self.pages[target].ids)

    def test_output_is_static_and_safe_html(self):
        for path, page in self.pages.items():
            scripts = [attrs for tag, attrs in page.elements if tag == "script"]
            prefix = "" if path.parent == self.out else "../"
            self.assertEqual(scripts, [{"defer": None, "src": prefix + "assets/docs.js"}], path)
            self.assertNotRegex(path.read_text(encoding="utf-8"), r"(?i)\son\w+\s*=\s*[\"']")
            self.assertEqual(page.tags.count("dialog"), 1, path)
            links = [attrs for tag, attrs in page.elements if tag == "a" and "data-terms" in attrs]
            self.assertEqual(len(links), len(sitegen.TS) + len(sitegen.CPP))
            self.assertTrue(all(link["data-terms"] for link in links))
            self.assertEqual(page.tags.count("h1"), 1, path)
            self.assertEqual(page.tags.count("header"), 1, path)
            self.assertEqual(page.tags.count("footer"), 1, path)
            self.assertIn("details", page.tags, path)
            self.assertIn("style.css", " ".join(page.links), path)
            self.assertIn(sitegen.FONTS, page.links)
        self.assertNotIn("<x>", sitegen.code("const a: Vector<x> = value;", "ts"))
        self.assertIn("&lt;x&gt;", sitegen.code("const a: Vector<x> = value;", "ts"))

    def test_typescript_overloads_and_value_type_pairs_are_preserved(self):
        entity = sitegen.ts_signatures("Entity:getComponent")
        self.assertIn("getComponent<K extends keyof EntityComponentMap>", entity)
        self.assertIn("getComponent(id: string)", entity)
        slot = sitegen.ts_signatures("EquipmentSlot")
        self.assertIn("export declare const EquipmentSlot:", slot)
        self.assertIn("export type EquipmentSlot =", slot)
        with self.assertRaises(ValueError):
            sitegen.ts_signatures("System:unknownMember")

    def test_curated_signatures_and_short_examples(self):
        commands = (self.out / "ts/commands.html").read_text(encoding="utf-8")
        self.assertNotIn("Parameter&lt;", commands)
        self.assertIn('aria-label="CommandParameter の項目"', commands)
        self.assertIn('effect / string / message / bool / int / float / duration', commands)
        for page in self.pages:
            source = page.read_text(encoding="utf-8")
            for block in re.findall(r'<pre[^>]+aria-label="(?:最小例|hello.cpp|CMakeLists.txt|index.ts)"[^>]*>(.*?)</pre>',
                                    source, re.S):
                self.assertLessEqual(len(block.splitlines()), 15, page)

    def test_quickstart_and_migration_use_the_shipped_modules(self):
        home = self.out / "index.html"
        migration = self.out / "migration.html"
        for anchor in ("page-title", "quickstart", "ts-build", "cpp-build", "apis"):
            self.assertIn(anchor, self.pages[home].ids)
        for anchor in ("scriptclient", "cpp", "verify"):
            self.assertIn(anchor, self.pages[migration].ids)
        self.assertEqual(sitegen.module_for("World"), "@minecraft/server")
        self.assertEqual(sitegen.module_for("Client"), "@bedrock/client")
        self.assertEqual(sitegen.module_for("Setting"), "@bedrock/client")
        self.assertIn("clearRun(id: TaskId): void;", sitegen.ts_signatures("System:clearRun"))
        self.assertIn("registerSettings", sitegen.CPP["settings"][2])
        self.assertIn("listen(changed,", sitegen.CPP["events"][3])
        self.assertIn("CommandBuilder", sitegen.CPP["commands"][3])
        source = home.read_text(encoding="utf-8")

        def read_snippet(label):
            block = re.search(r'<pre[^>]*aria-label="' + re.escape(label) + r'"[^>]*>(.*?)</pre>', source, re.S)
            self.assertIsNotNone(block, label)
            return unescape(re.sub(r"<[^>]*>", "", block[1]))

        manifest = json.loads(read_snippet("manifest.json"))
        self.assertEqual(manifest["entry"], "index.ts")
        self.assertEqual(manifest["name"], "Hello")
        self.assertEqual(manifest["apiVersion"], "1.0.0")
        self.assertEqual(manifest["gameVersions"], ["1.26.70.3"])
        self.assertIn(manifest["gameVersions"][0], read_snippet("CMakeLists.txt"))
        self.assertEqual(read_snippet("index.ts"), sitegen.TS_FIRST.strip())
        self.assertEqual(json.loads(read_snippet("scriptclient-package.json")),
                         {"format": "scriptclient-mod", "version": 1})
        for file in ("hello.cpp", "CMakeLists.txt"):
            self.assertEqual(read_snippet(file), (sitegen.SITE / "quickstart" / file).read_text().strip())
        for source in [sitegen.TS_FIRST, *(page[3] for page in sitegen.TS.values())]:
            imports = re.findall(r'from "([^"]+)"', source)
            self.assertTrue(imports)
            self.assertTrue(set(imports).issubset(sitegen.TYPES), imports)
        for page in self.pages:
            html = page.read_text(encoding="utf-8")
            self.assertNotIn("<!--", html, page)
            self.assertEqual(html.count('class="copy"'), html.count("<pre "), page)

    def test_theme_and_mobile_style_are_preserved(self):
        style = (self.out / "assets/style.css").read_text(encoding="utf-8")
        expected = {
            "bg": "#f6f3ea", "panel": "#fffcf6", "glass": "#faf6ed", "ink": "#25282e",
            "muted": "#68676a", "accent": "#a7472b", "link": "#0b57d0", "link-hover": "#0842a0",
            "link-soft": "#e8f0fe", "outline": "#a8c7fa", "line": "#dcdacf",
        }
        for token, value in expected.items():
            self.assertIn(f"--{token}: {value};", style)
        for family in ("Space Grotesk", "Plus Jakarta Sans"):
            self.assertIn(family, style)
        self.assertNotIn("fit-long", style)
        self.assertIn("white-space: pre-wrap", style)
        self.assertIn("https://pexserver.com/", self.pages[self.out / "index.html"].links)

    def test_cpp_declarations_match_public_headers(self):
        # Compare the displayed declaration to its original declaration or
        # inline definition, ignoring layout, comments and [[nodiscard]].
        def compact(source):
            source = re.sub(r"//[^\n]*", "", source).replace("[[nodiscard]]", "")
            return re.sub(r"\s+", "", source)

        headers = [compact(path.read_text(encoding="utf-8"))
                   for path in (sitegen.ROOT / "sdk/include/bedrock/sdk").glob("*.hpp")]
        for slug, (_, _, signatures, _, _) in sitegen.CPP.items():
            text = compact(signatures)
            start = braces = parens = 0
            for i, char in enumerate(text):
                braces += (char == "{") - (char == "}")
                parens += (char == "(") - (char == ")")
                if char == ";" and not braces and not parens:
                    declaration = text[start:i]
                    with self.subTest(page=slug, declaration=declaration):
                        self.assertTrue(any(declaration + end in header
                                            for header in headers for end in (";", "{", ":")))
                    start = i + 1
            self.assertEqual(start, len(text), slug)
