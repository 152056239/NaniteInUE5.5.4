#!/usr/bin/env python3
"""Offline integrity checks for gpu-knowledge-site.

The checker intentionally uses only Python's standard library so it can run in
local development and CI without installing a package manager dependency.
"""

from __future__ import annotations

import argparse
import json
import re
import sys
from collections import Counter, defaultdict
from concurrent.futures import ThreadPoolExecutor, as_completed
from dataclasses import dataclass, field
from datetime import date
from html.parser import HTMLParser
from pathlib import Path
from typing import Iterable
from urllib.error import HTTPError, URLError
from urllib.parse import unquote, urldefrag, urlsplit
from urllib.request import Request, urlopen


ROOT = Path(__file__).resolve().parent
PAGES_DIR = ROOT / "pages"                           # HTML 页面所在子目录
DATA_FILE = ROOT / "site-data.js"
DATE_RE = re.compile(r"^\d{4}-\d{2}-\d{2}$")
INLINE_WIDTH_RE = re.compile(
    r"style\s*=\s*['\"][^'\"]*?width\s*:\s*([0-9]+(?:\.[0-9]+)?)%",
    re.IGNORECASE,
)
BALANCED_TAGS = {
    "main", "header", "footer", "nav", "aside", "article", "section",
    "div", "table", "thead", "tbody", "tr", "th", "td", "ul", "ol",
    "li", "blockquote", "pre", "code", "button",
}


@dataclass
class Page:
    path: Path
    ids: list[str] = field(default_factory=list)
    links: list[dict[str, str]] = field(default_factory=list)
    scripts: list[str] = field(default_factory=list)
    stylesheets: list[str] = field(default_factory=list)
    facts: list[str] = field(default_factory=list)
    fact_texts: list[tuple[str, str]] = field(default_factory=list)
    metas: dict[str, str] = field(default_factory=dict)
    title_parts: list[str] = field(default_factory=list)
    main_count: int = 0
    external_urls: set[str] = field(default_factory=set)
    nesting_errors: list[str] = field(default_factory=list)

    @property
    def title(self) -> str:
        return "".join(self.title_parts).strip()


class PageParser(HTMLParser):
    def __init__(self, path: Path) -> None:
        super().__init__(convert_charrefs=True)
        self.page = Page(path=path)
        self.in_title = False
        self.fact_stack: list[tuple[str, str, list[str]]] = []
        self.tag_stack: list[str] = []

    def handle_starttag(self, tag: str, attrs: list[tuple[str, str | None]]) -> None:
        if tag in BALANCED_TAGS:
            self.tag_stack.append(tag)
        values = {key.lower(): value or "" for key, value in attrs}
        if element_id := values.get("id"):
            self.page.ids.append(element_id)
        if fact_id := values.get("data-fact"):
            self.page.facts.append(fact_id)
            self.fact_stack.append((tag, fact_id, []))
        if tag == "main":
            self.page.main_count += 1
        elif tag == "title":
            self.in_title = True
        elif tag == "meta" and values.get("name"):
            self.page.metas[values["name"].lower()] = values.get("content", "")
        elif tag == "script" and values.get("src"):
            self.page.scripts.append(values["src"])
        elif tag == "link" and "stylesheet" in values.get("rel", "").lower().split():
            self.page.stylesheets.append(values.get("href", ""))
        elif tag == "a" and values.get("href"):
            self.page.links.append(values)
            if is_external(values["href"]):
                self.page.external_urls.add(urldefrag(values["href"])[0])

    def handle_endtag(self, tag: str) -> None:
        if tag in BALANCED_TAGS:
            if not self.tag_stack:
                self.page.nesting_errors.append(f"unexpected closing </{tag}>")
            elif self.tag_stack[-1] != tag:
                expected = self.tag_stack[-1]
                self.page.nesting_errors.append(
                    f"closing </{tag}> encountered while <{expected}> is still open"
                )
                if tag in self.tag_stack:
                    while self.tag_stack and self.tag_stack[-1] != tag:
                        self.tag_stack.pop()
                    self.tag_stack.pop()
            else:
                self.tag_stack.pop()
        if self.fact_stack and self.fact_stack[-1][0] == tag:
            _, fact_id, parts = self.fact_stack.pop()
            self.page.fact_texts.append((fact_id, "".join(parts).strip()))
        if tag == "title":
            self.in_title = False

    def handle_data(self, data: str) -> None:
        for _, _, parts in self.fact_stack:
            parts.append(data)
        if self.in_title:
            self.page.title_parts.append(data)

    def finish(self) -> None:
        if self.tag_stack:
            self.page.nesting_errors.append(
                "unclosed structural tag(s): " + ", ".join(f"<{tag}>" for tag in self.tag_stack)
            )


def is_external(href: str) -> bool:
    return urlsplit(href).scheme.lower() in {"http", "https"}


def load_site_data() -> dict:
    source = DATA_FILE.read_text(encoding="utf-8")
    match = re.fullmatch(
        r"\s*/\*.*?\*/\s*window\.GPU_SITE_DATA\s*=\s*(\{.*\})\s*;\s*",
        source,
        flags=re.DOTALL,
    )
    if not match:
        raise ValueError("site-data.js must contain one JSON object assigned to window.GPU_SITE_DATA")
    return json.loads(match.group(1))


def parse_page(path: Path) -> Page:
    parser = PageParser(path)
    parser.feed(path.read_text(encoding="utf-8"))
    parser.close()
    parser.finish()
    return parser.page


def valid_date(value: str) -> bool:
    if not DATE_RE.match(value):
        return False
    try:
        date.fromisoformat(value)
    except ValueError:
        return False
    return True


def normalized_local_target(page_path: Path, href: str) -> tuple[Path, str]:
    without_fragment, fragment = urldefrag(href)
    path_part = unquote(urlsplit(without_fragment).path)
    target = page_path if not path_part else (page_path.parent / path_part).resolve()
    return target, unquote(fragment)


def check_external_url(url: str) -> tuple[str, str, int | None]:
    headers = {"User-Agent": "gpu-knowledge-site-link-check/2.0 (+static integrity check)"}
    request = Request(url, headers=headers, method="HEAD")
    try:
        with urlopen(request, timeout=12) as response:
            return url, "ok", getattr(response, "status", 200)
    except HTTPError as error:
        if error.code == 405:
            try:
                request = Request(url, headers={**headers, "Range": "bytes=0-0"}, method="GET")
                with urlopen(request, timeout=12) as response:
                    return url, "ok", getattr(response, "status", 200)
            except HTTPError as get_error:
                error = get_error
            except URLError:
                return url, "warning", None
        if error.code in {404, 410}:
            return url, "broken", error.code
        return url, "warning", error.code
    except (URLError, TimeoutError, OSError):
        return url, "warning", None


def add_error(errors: list[str], path: Path | str, message: str) -> None:
    label = path.name if isinstance(path, Path) else path
    errors.append(f"{label}: {message}")


def check_site(external: bool) -> int:
    errors: list[str] = []
    warnings: list[str] = []

    try:
        data = load_site_data()
    except (OSError, ValueError, json.JSONDecodeError) as error:
        print(f"ERROR site-data.js: {error}")
        return 1

    registered = data.get("pages", [])
    facts = data.get("facts", {})
    site = data.get("site", {})
    registered_files = [item.get("file", "") for item in registered]
    actual_files = sorted(path.name for path in PAGES_DIR.glob("*.html"))

    for duplicate, count in Counter(registered_files).items():
        if duplicate and count > 1:
            add_error(errors, DATA_FILE, f"page registered {count} times: {duplicate}")
    if sorted(registered_files) != actual_files:
        missing = sorted(set(actual_files) - set(registered_files))
        stale = sorted(set(registered_files) - set(actual_files))
        if missing:
            add_error(errors, DATA_FILE, f"HTML not registered: {', '.join(missing)}")
        if stale:
            add_error(errors, DATA_FILE, f"registered file missing: {', '.join(stale)}")

    if not valid_date(str(site.get("lastReviewed", ""))):
        add_error(errors, DATA_FILE, "site.lastReviewed must be an ISO date")
    if not re.fullmatch(r"\d+\.\d+\.\d+", str(site.get("contentVersion", ""))):
        add_error(errors, DATA_FILE, "site.contentVersion must use semantic x.y.z form")

    for fact_id, fact in facts.items():
        missing_fields = [key for key in ("value", "unit", "scope", "source", "verified") if key not in fact]
        if missing_fields:
            add_error(errors, DATA_FILE, f"fact {fact_id} misses: {', '.join(missing_fields)}")
            continue
        if not str(fact["source"]).startswith("https://"):
            add_error(errors, DATA_FILE, f"fact {fact_id} must use an HTTPS source")
        if not valid_date(str(fact["verified"])):
            add_error(errors, DATA_FILE, f"fact {fact_id} has invalid verified date")
        if not str(fact["scope"]).strip() or not str(fact["unit"]).strip():
            add_error(errors, DATA_FILE, f"fact {fact_id} needs non-empty scope and unit")

    pages = {name: parse_page(PAGES_DIR / name) for name in actual_files}
    ids_by_path = {page.path.resolve(): set(page.ids) for page in pages.values()}
    used_facts: defaultdict[str, list[str]] = defaultdict(list)
    required_meta = ("description", "content-status", "last-reviewed", "content-scope")

    for filename, page in pages.items():
        for meta in required_meta:
            if not page.metas.get(meta, "").strip():
                add_error(errors, page.path, f"missing or empty meta[name={meta!r}]")
        reviewed = page.metas.get("last-reviewed", "")
        if reviewed and not valid_date(reviewed):
            add_error(errors, page.path, f"invalid last-reviewed date: {reviewed}")
        if page.metas.get("content-status") not in {"reviewed", "draft", "stale"}:
            add_error(errors, page.path, "content-status must be reviewed, draft, or stale")
        if not page.title:
            add_error(errors, page.path, "missing non-empty <title>")
        if page.main_count != 1:
            add_error(errors, page.path, f"expected exactly one <main>, found {page.main_count}")
        for nesting_error in page.nesting_errors:
            add_error(errors, page.path, f"invalid structural nesting: {nesting_error}")
        if not any(Path(urlsplit(item).path).name == "styles.css" for item in page.stylesheets):
            add_error(errors, page.path, "missing shared styles.css")
        for script in ("site-data.js", "site.js"):
            if not any(Path(urlsplit(item).path).name == script for item in page.scripts):
                add_error(errors, page.path, f"missing shared {script}")

        duplicates = sorted(item for item, count in Counter(page.ids).items() if count > 1)
        if duplicates:
            add_error(errors, page.path, f"duplicate id(s): {', '.join(duplicates)}")

        source = page.path.read_text(encoding="utf-8")
        for width in INLINE_WIDTH_RE.findall(source):
            if float(width) > 100:
                add_error(errors, page.path, f"inline width exceeds 100%: {width}%")

        for fact_id in page.facts:
            used_facts[fact_id].append(filename)
            if fact_id not in facts:
                add_error(errors, page.path, f"unknown data-fact: {fact_id}")

        for fact_id, visible_text in page.fact_texts:
            fact = facts.get(fact_id)
            if not fact:
                continue
            expected = str(fact["value"]).replace(",", "")
            visible = visible_text.replace(",", "")
            if not re.search(rf"(?<![\d.]){re.escape(expected)}(?![\d.])", visible):
                add_error(
                    errors,
                    page.path,
                    f"data-fact {fact_id} displays {visible_text!r}, expected registered value {fact['value']!r}",
                )

        for link in page.links:
            href = link["href"].strip()
            if not href or href.startswith(("mailto:", "tel:", "data:", "javascript:")):
                continue
            if is_external(href):
                if link.get("target") == "_blank":
                    rel = set(link.get("rel", "").lower().split())
                    if "noopener" not in rel and "noreferrer" not in rel:
                        add_error(errors, page.path, f"target=_blank link lacks noopener/noreferrer: {href}")
                continue
            target, fragment = normalized_local_target(page.path, href)
            if not target.exists():
                add_error(errors, page.path, f"broken local link: {href}")
                continue
            if fragment and target.suffix.lower() == ".html":
                target_ids = ids_by_path.get(target)
                if target_ids is None:
                    target_page = parse_page(target)
                    target_ids = set(target_page.ids)
                    ids_by_path[target] = target_ids
                if fragment not in target_ids:
                    add_error(errors, page.path, f"missing target anchor: {href}")

    for fact_id in sorted(facts):
        if not used_facts.get(fact_id):
            add_error(errors, DATA_FILE, f"registered fact is not referenced by any page: {fact_id}")

    # Known high-risk regressions. Patterns are deliberately narrow so myth/correction tables can exist.
    regression_patterns = {
        "register.html": [
            (r"HLSL\s*[→-]+\s*SASS", "HLSL must not be described as compiling directly to SASS"),
            (r"spill.{0,30}(shared memory|共享内存)", "register spill must not target shared memory"),
        ],
        "host-network.html": [
            (r"RTX\s*4090.{0,40}PCIe\s*5", "RTX 4090 must not be listed as PCIe 5"),
        ],
    }
    for filename, patterns in regression_patterns.items():
        source = (PAGES_DIR / filename).read_text(encoding="utf-8")
        for pattern, message in patterns:
            if re.search(pattern, source, flags=re.IGNORECASE | re.DOTALL):
                add_error(errors, PAGES_DIR / filename, message)

    if external:
        urls = sorted({url for page in pages.values() for url in page.external_urls})
        print(f"Checking {len(urls)} unique external URLs (network errors are warnings)...")
        with ThreadPoolExecutor(max_workers=8) as executor:
            futures = {executor.submit(check_external_url, url): url for url in urls}
            for future in as_completed(futures):
                url, status, code = future.result()
                if status == "broken":
                    errors.append(f"external link {code}: {url}")
                elif status == "warning":
                    warnings.append(f"external link not confirmed ({code or 'network'}): {url}")

    if warnings:
        print(f"\nWARNINGS ({len(warnings)}):")
        for item in sorted(warnings):
            print(f"  - {item}")
    if errors:
        print(f"\nERRORS ({len(errors)}):")
        for item in sorted(errors):
            print(f"  - {item}")
        return 1

    link_count = sum(len(page.links) for page in pages.values())
    fact_use_count = sum(len(items) for items in used_facts.values())
    print(
        f"OK: {len(pages)} pages, {link_count} links, {len(facts)} facts/"
        f"{fact_use_count} references, metadata and local anchors are consistent."
    )
    return 0


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--external", action="store_true", help="also probe HTTP(S) links")
    args = parser.parse_args()
    return check_site(external=args.external)


if __name__ == "__main__":
    sys.exit(main())
