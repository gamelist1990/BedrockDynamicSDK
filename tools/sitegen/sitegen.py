#!/usr/bin/env python3
"""Build the public quick reference with the standard library only."""

import argparse
from functools import lru_cache
from html import escape
from pathlib import Path
import re
from shutil import copyfile

from ts_pages import FIRST as TS_FIRST, PAGES as TS
from cpp_pages import PAGES as CPP
from signature_shapes import CPP_SHAPES, TS_SHAPES

ROOT = Path(__file__).resolve().parents[2]
SITE = ROOT / "docs/site"
TYPES = {name: ROOT / "sdk/ts/node_modules" / name / "index.d.ts"
         for name in ("@minecraft/server", "@bedrock/client")}
GITHUB = "https://github.com/gamelist1990/BedrockDynamicSDK"
GROUPS = (("TypeScript", "ts", TS), ("C++", "api", CPP))
SECTION_SUMMARIES = {
    "ts": "ScriptClient では、ワールドと時間の操作を <code>@minecraft/server</code>、"
          "ローカルプレイヤー・設定・ファイルを <code>@bedrock/client</code> から読み込みます。"
          "ここに載せているのはクライアントで使える範囲で、サーバー版の全機能ではありません。",
    "api": "<code>bedrock::sdk</code> にリンクし、<code>Mod</code> を継承して必要なイベントだけを実装します。"
           "最初はホストと Mod の起動順を、その後はイベントの登録と解除を確認します。",
}
FONTS = (
    "https://fonts.googleapis.com/css2?family=Plus+Jakarta+Sans:wght@400;500;700;800"
    "&family=Space+Grotesk:wght@500;700&display=swap"
)

TOKEN = re.compile(
    r'//[^\n]*|"(?:\\.|[^"\\])*"|\'(?:\\.|[^\'\\])*\'|`(?:\\.|[^`\\])*`|'
    r'\b(?:import|from|export|declare|const|let|if|return|true|false|null|undefined|'
    r'void|bool|boolean|number|string|class|struct|enum|namespace|using|public|'
    r'private|readonly|interface|type|static|virtual|override|noexcept|auto|'
    r'new|throw|unsigned|double|float|function|async|await|template|typename)\b'
)


def code(text, language, label="コード"):
    text = text.strip()
    parts, pos = [], 0
    for match in TOKEN.finditer(text):
        token = match[0]
        style = "comment" if token.startswith("//") else "string" if token[0] in "\"'`" else "keyword"
        parts.extend((escape(text[pos:match.start()]), f'<span class="{style}">{escape(token)}</span>'))
        pos = match.end()
    parts.append(escape(text[pos:]))
    name = escape(label)
    return (f'<div class="snippet"><div class="snippet-bar"><span>{name}</span>'
            f'<button class="copy" type="button" hidden aria-label="{name} をコピー">'
            f'<span aria-live="polite">コピー</span></button></div>'
            f'<pre tabindex="0" role="region" aria-label="{name}">'
            f'<code class="language-{language}">{"".join(parts)}</code></pre></div>')


@lru_cache(maxsize=None)
def declarations(module):
    """Index each real .d.ts separately; never splice two modules into one declaration."""
    text = re.sub(r"(?m)^ */\*\*[\s\S]*?\*/\n", "", TYPES[module].read_text(encoding="utf-8"))
    starts = list(re.finditer(
        r"(?m)^(?:export )?(?:declare )?(?:interface|type|class|const) (\w+)\b",
        text,
    ))
    result = {}
    for i, match in enumerate(starts):
        end = starts[i + 1].start() if i + 1 < len(starts) else len(text)
        result.setdefault(match[1], []).append(text[match.start():end].strip())
    return result


def module_for(name):
    owners = [module for module in TYPES if name in declarations(module)]
    if len(owners) != 1:
        raise ValueError(f"{name}: expected one declaring module, got {owners}")
    return owners[0]


def ts_signatures(selectors):
    """Copy named declarations; Name:member,member limits an interface/class."""
    snippets = []
    for selector in selectors.split():
        name, _, members = selector.partition(":")
        value = "\n".join(declarations(module_for(name))[name])
        if members:
            lines = value.splitlines()
            wanted = set(members.split(","))
            selected = [
                (line, re.match(r"  (?:(?:readonly|get) )?(\w+)", line))
                for line in lines[1:-1]
            ]
            found = {match[1] for _, match in selected if match and match[1] in wanted}
            if found != wanted:
                raise ValueError(f"{name}: missing members {wanted - found}")
            value = "\n".join([lines[0], *(line for line, match in selected if match and match[1] in wanted), lines[-1]])
        snippets.append(value)
    return "\n\n".join(snippets)


def signature_table(name, rows):
    if not rows:
        return ""
    body = "".join(
        f'<tr><th scope="row"><code>{escape(field)}</code></th><td><code>{escape(type_)}</code></td>'
        f'<td>{escape(required)}</td><td>{escape(description)}</td></tr>'
        for field, type_, required, description in rows
    )
    headings = "".join(f'<th scope="col">{column}</th>' for column in ("名前", "型", "必須", "説明"))
    return (f'<div class="table-scroll" tabindex="0" role="region" aria-label="{escape(name)} の項目">'
            f'<table><thead><tr>{headings}</tr>'
            f'</thead><tbody>{body}</tbody></table></div>')


def signature_group(name, text, language, rows=(), note="", *, heading="h3"):
    shape = code(text, language, name) if text else ""
    hint = f'<p class="signature-note">{escape(note)}</p>' if note else ""
    package = f'<small>{module_for(name)}</small>' if language == "ts" else ""
    return (f'<div class="signature-group"><{heading}><code>{escape(name)}</code>{package}</{heading}>'
            f'{shape}{hint}{signature_table(name, rows)}</div>')


def ts_reference(selectors):
    groups = []
    for selector in selectors.split():
        name = selector.partition(":")[0]
        if selector in TS_SHAPES:
            shape, rows, note = TS_SHAPES[selector]
            groups.append(signature_group(name, shape, "ts", rows, note))
            continue
        text = ts_signatures(selector)
        text = re.sub(r"(?m)^export (?:declare )?", "", text)
        text, constructors = re.subn(r"(?m)^  (?:private|protected) constructor\(.*\);\n", "", text)
        if constructors or name == "Player":
            # These are instance shapes supplied by the SDK, not constructors to call.
            text = text.replace("class ", "interface ", 1)
            text = re.sub(r"(?m)^  get (\w+)\(\):", r"  readonly \1:", text)
        # Give compact source interfaces one field per line without changing their types.
        text = re.sub(r"(?m)^(interface \w+ \{) (.+) \}$",
                      lambda m: m[1] + "\n  " + ";\n  ".join(m[2].rstrip(";").split("; ")) + ";\n}",
                      text)
        groups.append(signature_group(name, text, "ts"))
    return "\n".join(groups)


def cpp_reference(slug, signatures):
    shapes = CPP_SHAPES.get(slug, {})
    heading = "h4" if slug == "index" else "h3"
    groups = []
    for text in signatures.strip().split("\n\n"):
        title, _, rest = text.partition("\n")
        if title.startswith("// "):
            groups.append(signature_group(title[3:], rest, "cpp", heading=heading))
        else:
            for declaration in re.split(r"\n(?=struct |enum class |using )", text):
                name = declaration.split()[2 if declaration.startswith("enum class ") else 1]
                if name in shapes:
                    example, rows, note = shapes[name]
                    groups.append(signature_group(name, example, "cpp", rows, note, heading=heading))
                else:
                    groups.append(signature_group(name, declaration, "cpp", heading=heading))
    return "\n".join(groups)


def section_cards(folder, pages):
    cards = []
    for slug, (title, summary, *_) in pages.items():
        summary = re.sub(r"</?a\b[^>]*>", "", summary)
        href = "#sdk-host" if slug == "index" else f"{slug}.html"
        cards.append(f'<a class="topic" href="{href}"><span>{escape(title)} <b>→</b></span>'
                     f'<small>{summary}</small></a>')
    return ('<section aria-labelledby="pages"><h2 id="pages">ページ一覧</h2>'
            f'<div class="topic-grid">{"".join(cards)}</div></section>')


def breadcrumbs(label, title=None):
    section = f'<a href="index.html">{label}</a>' if title else f'<span>{label}</span>'
    current = f'<li><span aria-current="location">{escape(title)}</span></li>' if title else ""
    return (f'<nav class="breadcrumbs" aria-label="パンくずリスト"><ol>'
            f'<li><a href="../index.html">トップ</a></li><li>{section}</li>{current}</ol></nav>')


def section_nav(label, pages, current):
    active = ' aria-current="page"'
    items = "".join(
        f'<li><a href="{slug}.html"{active if slug == current else ""}>'
        f'{escape(page[0])}</a></li>' for slug, page in pages.items()
    )
    nav = f'<nav class="section-pages" aria-label="{label} のページ"><ul>{items}</ul></nav>'
    return (f'<aside class="sidebar"><div class="desktop-only">'
            f'<a class="section-link" href="index.html#pages">{label} の目次</a>{nav}</div>'
            f'<details class="mobile-only"><summary>{label} の目次</summary>'
            f'<a class="section-link" href="index.html#pages">すべての項目</a>{nav}</details></aside>')


def pager(pages, current):
    slugs = list(pages)
    index = slugs.index(current)
    links = []
    for offset, label, rel in ((-1, "← 前へ", "prev"), (1, "次へ →", "next")):
        target = index + offset
        if 0 <= target < len(slugs):
            slug = slugs[target]
            links.append(f'<a href="{slug}.html" rel="{rel}"><span>{label}</span>'
                         f'<strong>{escape(pages[slug][0])}</strong></a>')
    return f'<nav class="pager" aria-label="前後のページ">{"".join(links)}</nav>'


@lru_cache(maxsize=2)
def search_dialog(prefix):
    # Build once per relative root. A search never sends text to a server.
    results = []
    for label, folder, pages in GROUPS:
        for slug, (title, _, signatures, example, _) in pages.items():
            words = re.findall(r"[A-Za-z_][\w.]*", signatures + "\n" + example)
            keywords = escape(" ".join(sorted(set(words))))
            anchor = "#sdk-host" if slug == "index" else ""
            results.append(f'<a href="{prefix}{folder}/{slug}.html{anchor}" data-terms="{keywords}">'
                           f'<small>{label}</small><span>{escape(title)}</span></a>')
    return f"""<dialog id="search" aria-label="API を検索">
    <form method="dialog">
      <input id="query" type="search" aria-label="検索語" placeholder="例：playerSpawn、設定、C++" autofocus>
      <button type="submit" aria-label="検索を閉じる">閉じる</button>
    </form>
    <p role="status"></p>
    <div class="results">{"".join(results)}</div>
  </dialog>"""


def document(title, prefix, main, active, *, bread="", side=""):
    nav_items = (
        ("はじめに", f"{prefix}index.html#quickstart", "home"),
        ("ScriptClient", f"{prefix}ts/index.html", "ts"),
        ("C++ SDK", f"{prefix}api/index.html", "api"),
        ("移行ガイド", f"{prefix}migration.html", "migration"),
        ("GitHub ↗", GITHUB, ""),
    )
    selected = ' class="active" aria-current="location"'
    nav_links = "".join(
        f'<a href="{href}"{selected if section == active else ""}>{label}</a>'
        for label, href, section in nav_items
    )
    nav = f'<nav class="site-links" aria-label="サイト">{nav_links}</nav>'
    return f"""<!doctype html>
<html lang="ja">
<head>
  <meta charset="utf-8">
  <meta name="viewport" content="width=device-width, initial-scale=1">
  <meta name="theme-color" content="#f6f3ea">
  <title>{escape(title)} · BedrockDynamicSDK</title>
  <link rel="preconnect" href="https://fonts.googleapis.com">
  <link rel="preconnect" href="https://fonts.gstatic.com" crossorigin>
  <link rel="stylesheet" href="{escape(FONTS)}">
  <link rel="stylesheet" href="{prefix}assets/style.css">
  <script defer src="{prefix}assets/docs.js"></script>
</head>
<body>
  <a class="skip" href="#main">本文へ移動</a>
  <header class="site-header"><div class="header-inner">
    <a class="brand" href="{prefix}index.html">
      <svg width="32" height="34" viewBox="0 0 32 34" aria-hidden="true">
        <path fill="var(--accent)" d="M1 8 16 0l15 8-15 8Z"/>
        <path fill="var(--link)" d="M1 10l14 7.5V34L1 26Z"/>
        <path fill="var(--link-hover)" d="M31 10 17 17.5V34l14-8Z"/>
      </svg>BedrockDynamicSDK
    </a>
    <div class="desktop-only">{nav}</div>
    <button type="button" class="search-open" hidden aria-label="API を検索" aria-haspopup="dialog">
      <svg width="20" height="20" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" aria-hidden="true">
        <circle cx="10" cy="10" r="7"/><path d="m15 15 6 6"/>
      </svg><span class="desktop-only">API を検索 <kbd>/</kbd></span>
    </button>
    <details class="site-menu mobile-only"><summary aria-label="メニュー"><i></i></summary>{nav}</details>
  </div></header>
  {search_dialog(prefix)}
  <div class="layout">
    {bread}
    <div class="{'with-sidebar' if side else 'standalone'}">
      {side}
      <main id="main" tabindex="-1">{main}</main>
    </div>
  </div>
  <footer class="site-footer"><a href="https://pexserver.com/"><strong>PEXserver</strong></a>
    <nav aria-label="フッター"><a href="{prefix}index.html#quickstart">クイックスタート</a>
      <a href="{prefix}migration.html">移行ガイド</a><a href="{GITHUB}">GitHub ↗</a></nav>
  </footer>
</body>
</html>
"""


def guide(filename, snippets):
    template = (SITE / filename).read_text(encoding="utf-8")
    for key, (text, language, label) in snippets.items():
        marker = f"<!-- {key} -->"
        if template.count(marker) != 1:
            raise ValueError(f"{filename}: missing or duplicate snippet: {key}")
        template = template.replace(marker, code(text, language, label))
    if "<!--" in template:
        raise ValueError(f"{filename}: unfilled template marker")
    return template


def article(folder, slug, page):
    title, summary, signatures, example, note = page
    language = "ts" if folder == "ts" else "cpp"
    signatures = ts_reference(signatures) if language == "ts" else cpp_reference(slug, signatures)
    heading = (f'<h2 id="sdk-host">{escape(title)}</h2>' if slug == "index"
               else f'<p class="eyebrow">{"ScriptClient / TypeScript" if folder == "ts" else "C++ SDK"}</p>'
                    f'<h1>{escape(title)}</h1>')
    sub = "h3" if slug == "index" else "h2"
    return f"""<article class="article">
{heading}<p class="lead">{summary}</p>
<nav class="jump" aria-label="この項目の内容"><a href="#example">最小例</a>
<a href="#check">確認ポイント</a><a href="#signatures">型とメソッド</a></nav>
<section><{sub} id="example">最小例</{sub}>{code(example, language, "最小例")}</section>
<section class="notice"><{sub} id="check">確認ポイント</{sub}><p>{note}</p></section>
<section class="signatures"><{sub} id="signatures">型とメソッド</{sub}>{signatures}</section>
</article>"""


def build(out):
    (out / "assets").mkdir(parents=True, exist_ok=True)
    for asset in ("style.css", "docs.js", "blocks.svg"):
        copyfile(SITE / asset, out / "assets" / asset)
    home = guide("home.html", {
        "manifest": ('{\n  "name": "Hello",\n  "version": "1.0.0",\n  "apiVersion": "1.0.0",\n'
                     '  "gameVersions": ["1.26.70.3"],\n  "entry": "index.ts"\n}', "json", "manifest.json"),
        "ts": (TS_FIRST, "ts", "index.ts"),
        "package": ('{"format":"scriptclient-mod","version":1}', "json", "scriptclient-package.json"),
        "cpp": (CPP["index"][3], "cpp", "hello.cpp"),
        "cmake": ((SITE / "quickstart/CMakeLists.txt").read_text(encoding="utf-8"), "cmake", "CMakeLists.txt"),
        "configure": ('cmake -S . -B build -A x64 "-DSDK_DIR=C:/path/to/BedrockDynamicSDK"\n'
                      'cmake --build build --config Release --target Hello', "sh", "PowerShell"),
    })
    migration = guide("migration.html", {
        "migrated": (TS["world"][3], "ts", "index.ts"),
        "welcome": (CPP["entity"][3], "cpp", "welcome.cpp"),
    })
    (out / "index.html").write_text(document("ドキュメント", "", home, "home"), encoding="utf-8")
    (out / "migration.html").write_text(document("移行ガイド", "", migration, "migration"), encoding="utf-8")

    for label, folder, pages in GROUPS:
        (out / folder).mkdir(exist_ok=True)
        start = '<a class="text-link" href="#sdk-host">C++ SDK とホスト →</a>' if folder == "api" else (
            '<a class="text-link" href="../index.html#ts-build">最初の Mod を作る →</a>')
        name = "ScriptClient" if folder == "ts" else "C++ SDK"
        overview = (f'<section class="overview"><p class="eyebrow">{label} / Reference</p>'
                    f'<h1>{name}</h1><p class="lead">{SECTION_SUMMARIES[folder]}</p>{start}</section>')
        cards = section_cards(folder, pages)
        if folder == "ts":
            (out / folder / "index.html").write_text(
                document(name, "../", overview + cards, folder, bread=breadcrumbs(label)), encoding="utf-8")
        for slug, page in pages.items():
            body = article(folder, slug, page) + pager(pages, slug)
            if slug == "index":
                body = overview + cards + body
            (out / folder / f"{slug}.html").write_text(
                document(page[0], "../", body, folder, bread=breadcrumbs(label, None if slug == "index" else page[0]),
                         side=section_nav(label, pages, slug)), encoding="utf-8")


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--out", type=Path, default=Path("_site"))
    args = parser.parse_args()
    build(args.out)


if __name__ == "__main__":
    main()
