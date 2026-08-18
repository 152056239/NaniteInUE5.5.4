# -*- coding: utf-8 -*-
"""对 learning_notes/_site 做零第三方依赖的发布完整性检查。"""

from __future__ import annotations

from html.parser import HTMLParser
from pathlib import Path
from urllib.parse import unquote, urlsplit
import sys


NOTES_DIR = Path(__file__).resolve().parent
SITE_DIR = NOTES_DIR / "_site"
EXTRA_PAGES = {
    "nanite-architecture-overview.html",
    "hierarchy-memory-layout.html",
    "aos-vs-soa.html",
    "nanite-pipeline-animation.html",
}


def slugify(filename: str) -> str:
    return filename.rsplit(".", 1)[0].replace("_", "-").lower() + ".html"


class LinkParser(HTMLParser):
    def __init__(self) -> None:
        super().__init__(convert_charrefs=True)
        self.links: list[str] = []
        self.ids: set[str] = set()

    def handle_starttag(self, tag: str, attrs: list[tuple[str, str | None]]) -> None:
        values = dict(attrs)
        element_id = values.get("id")
        if element_id:
            self.ids.add(element_id)
        for attr in ("href", "src"):
            value = values.get(attr)
            if value:
                self.links.append(value)


def parse_html(path: Path) -> LinkParser:
    parser = LinkParser()
    parser.feed(path.read_text(encoding="utf-8"))
    return parser


def main() -> int:
    errors: list[str] = []
    if not (SITE_DIR / "index.html").is_file():
        print("[check] 缺少 _site/index.html；请先运行 python build_site.py", file=sys.stderr)
        return 1

    markdown_files = sorted(NOTES_DIR.glob("*.md"))
    expected_html = {slugify(path.name) for path in markdown_files} | EXTRA_PAGES | {"index.html"}
    actual_html = {path.name for path in SITE_DIR.glob("*.html")}
    for filename in sorted(expected_html - actual_html):
        errors.append(f"缺少页面: {filename}")
    for path in markdown_files:
        if not (SITE_DIR / "source" / path.name).is_file():
            errors.append(f"缺少发布源码: source/{path.name}")

    parsed = {path.resolve(): parse_html(path) for path in SITE_DIR.glob("*.html")}
    site_root = SITE_DIR.resolve()
    for html_path, parser in parsed.items():
        for raw_link in parser.links:
            parts = urlsplit(raw_link)
            if parts.scheme or parts.netloc:
                continue
            path_part = unquote(parts.path)
            if not path_part:
                target = html_path
            else:
                target = (html_path.parent / path_part).resolve()
                try:
                    target.relative_to(site_root)
                except ValueError:
                    errors.append(f"{html_path.name}: 链接逃出发布目录: {raw_link}")
                    continue
                if target.is_dir():
                    target = target / "index.html"
                if not target.exists():
                    errors.append(f"{html_path.name}: 本地目标不存在: {raw_link}")
                    continue

            if parts.fragment and target.suffix.lower() == ".html":
                target_parser = parsed.get(target.resolve())
                if target_parser is None and target.is_file():
                    target_parser = parse_html(target)
                fragment = unquote(parts.fragment)
                if target_parser is not None and fragment not in target_parser.ids:
                    errors.append(f"{html_path.name}: 锚点不存在: {raw_link}")

    if errors:
        print(f"[check] 失败，共 {len(errors)} 个问题：", file=sys.stderr)
        for error in errors:
            print(f"  - {error}", file=sys.stderr)
        return 1

    print(
        f"[check] 通过：{len(actual_html)} 个 HTML，"
        f"{len(markdown_files)} 个 Markdown 源文件，本地链接与锚点完整。"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())