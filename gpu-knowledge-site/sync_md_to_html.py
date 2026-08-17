#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
md -> HTML 轻量同步脚本
=======================

把仓库根目录的 Markdown 知识源同步到 gpu-knowledge-site/ 下对应的 HTML 页面。

设计目标（轻量 + 保留外观 + 单一真源）：
  * 每个 HTML 页面 = 固定外壳（<head>/样式/侧边栏/底部脚本）+ 由 md 渲染出的 <main> 正文。
  * 脚本只替换 <main>...</main> 之间的正文，其余外壳（含手绘侧边栏、内联样式、
    图表组件、滚动高亮脚本）一律原样保留，从而不破坏现有观感。
  * md 正文既可以是标准 Markdown（标题/段落/列表/引用/代码块/表格），
    也可以用内嵌 HTML 承载图表、卡片、徽章等复杂视觉组件——markdown 会把
    块级 HTML 原样透传，达到"图表迁回 md"的效果。
  * 标题锚点用 attr_list 语法显式标注，例如 `## 1. 硬件基础 {#s1}`，
    与侧边栏手写的 `href="#s1"` 保持一致。

用法：
    python sync_md_to_html.py            # 同步 MAPPING 中全部页面
    python sync_md_to_html.py register   # 只同步文件名含 "register" 的映射
    python sync_md_to_html.py --check    # 只检查是否漂移，不写文件

依赖：
    python -m pip install markdown
"""

from __future__ import annotations

import argparse
import re
import sys
from pathlib import Path

try:
    import markdown as md_lib
except ImportError:
    sys.exit("缺少依赖：请先运行  python -m pip install markdown")


SITE_DIR = Path(__file__).resolve().parent          # gpu-knowledge-site/
SOURCES_DIR = SITE_DIR / "sources"                  # md 知识源所在子目录
PAGES_DIR = SITE_DIR / "pages"                      # HTML 页面所在子目录

# md 源（相对 sources/ 子目录） -> 目标 HTML（相对 pages/ 子目录）
# 注意：NVIDIA_GPU_Architecture_Evolution_Turing_to_Vera_Rubin.md 也是 sources/ 下的
# 独立知识草稿，但站点内没有与之对应的 HTML 页面（其"演进"内容已内联在 index.html
# 的时间线里，而非由该 md 渲染），因此刻意不纳入此 MAPPING。若日后为其新建 HTML
# 页面，再在此处补一条映射即可。
MAPPING: list[tuple[str, str]] = [
    ("GPU_Register_Warp_Knowledge.md", "register.html"),
    ("GPU_Compute_线程架构_硬件软件完全闭环手册_D3D12_Turing.md", "thread-architecture.html"),
]

# 正文容器的开/闭标签，脚本只替换两者之间的内容
MAIN_OPEN = '<main class="main">'
MAIN_CLOSE = "</main>"

MD_EXTENSIONS = [
    "fenced_code",   # ``` 代码块
    "tables",        # | 表格
    "attr_list",     # {#id} / {.class} 锚点与属性
    "sane_lists",    # 更规范的列表解析
    "md_in_html",    # 允许 HTML 块内嵌 markdown
]


def render_markdown(text: str) -> str:
    """把 Markdown 正文渲染为 <main> 内的 HTML 片段（不含 <main> 标签本身）。"""
    body = md_lib.markdown(
        text,
        extensions=MD_EXTENSIONS,
        output_format="html5",
    )
    return body.strip()


def extract_shell(html_text: str) -> tuple[str, str]:
    """从现有 HTML 中抽取外壳，返回 (head_shell, footer_shell)。

    head_shell 含 <main class="main"> 开标签，footer_shell 从 </main> 开始。
    """
    i_open = html_text.index(MAIN_OPEN)
    i_close = html_text.index(MAIN_CLOSE, i_open)
    head_shell = html_text[: i_open + len(MAIN_OPEN)]
    footer_shell = html_text[i_close:]
    return head_shell, footer_shell


def build_page(md_text: str, html_text: str) -> str:
    """渲染 md 正文并注入现有 HTML 外壳，返回完整页面字符串。"""
    head_shell, footer_shell = extract_shell(html_text)
    body = render_markdown(md_text)
    return head_shell + "\n\n" + body + "\n\n" + footer_shell


def normalize(text: str) -> str:
    """折叠空白，用于 --check 时忽略格式化差异，只比较语义内容。"""
    return re.sub(r"\s+", " ", text).strip()


def sync_one(md_rel: str, html_rel: str, check: bool) -> str:
    """同步单个映射，返回状态描述。"""
    md_path = SOURCES_DIR / md_rel
    html_path = PAGES_DIR / html_rel

    if not md_path.exists():
        return f"跳过（md 不存在）: {md_rel}"

    if not html_path.exists():
        return f"跳过（HTML 不存在）: {html_rel}"

    md_text = md_path.read_text(encoding="utf-8")
    old_html = html_path.read_text(encoding="utf-8")
    new_html = build_page(md_text, old_html)

    # 直接比较完整页面（折叠空白后），避免正文或外壳任何一处漂移被漏掉
    if normalize(new_html) == normalize(old_html):
        return f"一致（无需更新）: {html_rel}"

    if check:
        return f"漂移（md 与 HTML 不一致，请运行脚本同步）: {html_rel}"

    # 原子写：先写临时文件，成功后再替换
    tmp_path = html_path.with_suffix(html_path.suffix + ".tmp")
    tmp_path.write_text(new_html, encoding="utf-8")
    tmp_path.replace(html_path)
    return f"已同步: {md_rel} -> {html_rel}"


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description="md -> HTML 轻量同步")
    parser.add_argument("filter", nargs="?", default="", help="文件名关键字过滤（可选）")
    parser.add_argument("--check", action="store_true", help="只检查漂移，不写文件")
    args = parser.parse_args(argv)

    targets = [
        (md_rel, html_rel)
        for md_rel, html_rel in MAPPING
        if args.filter.lower() in md_rel.lower() or args.filter.lower() in html_rel.lower()
    ]

    if not targets:
        print(f"没有匹配的映射：{args.filter!r}")
        return 1

    mode = "检查" if args.check else "同步"
    print(f"== {mode} {len(targets)} 个映射 ==")
    dirty = 0
    for md_rel, html_rel in targets:
        status = sync_one(md_rel, html_rel, args.check)
        print(f"  {status}")
        if status.startswith("漂移"):
            dirty += 1

    if args.check:
        if dirty:
            print(f"\n发现 {dirty} 处漂移，运行 `python sync_md_to_html.py` 修复。")
            return 1
        print("\n全部一致，md 与 HTML 无漂移。")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
