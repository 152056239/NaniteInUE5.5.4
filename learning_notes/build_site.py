# -*- coding: utf-8 -*-
"""
learning_notes 静态站点生成器
==============================

把 learning_notes/ 下所有 .md 文件转换成 _site/ 下的可独立部署 HTML 网页，
并复制 site_extras/ 中受版本控制的专题页和站点启动脚本。构建先写入临时目录，全部成功后
再替换旧站点，避免依赖或渲染错误把可用的 _site/ 清空。

用法：
    python build_site.py

输出：
    learning_notes/_site/
        index.html              # 总目录页
        *.html                  # 每个 md 对应一个网页
        assets/
            style.css           # 共享样式
            nav.js              # 共享脚本（阅读进度 / TOC 高亮 / 移动端导航）

依赖：
    python -m pip install -r requirements.txt
"""

import re
import sys
import html
import shutil
import tempfile
import atexit
from pathlib import Path

try:
    import markdown as md_lib
except ImportError:
    sys.exit("缺少依赖：请先运行  python -m pip install -r requirements.txt")

try:
    from pygments.formatters import HtmlFormatter
    _HAS_PYGMENTS = True
except ImportError:
    sys.exit("缺少依赖：请先运行  python -m pip install -r requirements.txt")


def _slugify(value: str, separator: str = "-", unicode: bool = True) -> str:
    """
    自定义 slugify：保留中文等 Unicode 字符，标点直接丢弃，空白转 -。
    默认 toc 扩展的 slugify 会把中文全部剥成 _1 _2，导致跨页锚点失效。
    约定：App::Init -> appinit（冒号丢弃，不加分隔符），匹配 md 中手写的锚点。
    """
    import unicodedata
    value = value.strip().lower()
    out = []
    for ch in value:
        cat = unicodedata.category(ch)
        if cat[0] in ("L", "N"):          # Letter / Number（含中文）
            out.append(ch)
        elif cat[0] == "Z":               # 空白类
            out.append(separator)
        elif ch == "-":                   # 已有连字符保留
            out.append(separator)
        # 其它标点 P*、符号 S*（含 : . / _ 等）直接丢弃
    s = "".join(out)
    s = re.sub(rf"{re.escape(separator)}+", separator, s).strip(separator)
    return s or "section"

# --------------------------------------------------------------------------- #
# 路径配置
# --------------------------------------------------------------------------- #
NOTES_DIR = Path(__file__).resolve().parent          # learning_notes/
SRC_DIR = NOTES_DIR                                  # md 源目录
OUT_DIR = NOTES_DIR / "_site"                        # html 输出目录
EXTRAS_DIR = NOTES_DIR / "site_extras"               # 手工维护的专题 HTML 源码
SERVE_SCRIPT = NOTES_DIR / "serve.ps1"               # 根目录与发布目录共用的启动脚本

EXTRA_PAGES = [
    {
        "filename": "nanite-architecture-overview.html",
        "title": "Nanite 整体架构概述",
        "summary": "一页掌握 Nanite 整体架构与数据流动：从离线构建、运行时数据组织到 GPU 驱动渲染，各模块细节通过链接展开。",
        "status": "架构全链路已统筹",
    },
    {
        "filename": "hierarchy-memory-layout.html",
        "title": "Hierarchy 内存布局图解",
        "summary": "从字节布局、Load4 访问与节点字段解释 038 项目的 Hierarchy 数据。",
        "status": "项目实现已核对",
    },
    {
        "filename": "aos-vs-soa.html",
        "title": "AoS 与 SoA 图解",
        "summary": "用缓存访问和 GPU 并行读取场景比较两种数据组织方式。",
        "status": "概念页已校准",
    },
    {
        "filename": "nanite-pipeline-animation.html",
        "title": "Nanite 管线交互式动画",
        "summary": "可播放 / 可单步的 GPU-driven 管线动画，随数据包流动观察每个 Pass 的输入、输出与命令形态。",
        "status": "动画讲解已上线",
    },
]

# --------------------------------------------------------------------------- #
# 文件分类（用于 index 页分组展示）。key = 分组名，value = 文件名列表（有序）
# --------------------------------------------------------------------------- #
CATEGORY_ORDER = {
    "概览与协议": [
        "README.md",
        "Nanite_Interview_Learning_Plan.md",
        "CONTENT_SCOPE.md",
        "AI_CONTEXT_CARD.md",
        "AI_LEARNING_PROTOCOL.md",
        "LEARNING_STATE.md",
    ],
    "DX12 框架参考": [
        "DX12_NANITE_FRAMEWORK.md",
    ],
    "阶段学习笔记": [
        "stage_00_gpu_driven_nanite_map.md",
        "stage_01_bvh_hierarchy_basics.md",
        "stage_02_leaf_nodes_and_paged_data.md",
        "stage_03_minimal_dx12_runtime.md",
        "stage_04_layer_traversal_and_miplevel.md",
        "stage_05_first_hardware_raster_triangle.md",
        "stage_06_cluster_page_data_rendering.md",
        "stage_07_visbuffer64_and_multi_cluster.md",
        "stage_08_lod_depth_and_ue_matrices.md",
        "stage_09_visitnode_layered_bvh_culling.md",
        "stage_10_clustercull_hwraster_auto_lod.md",
    ],
}

# --------------------------------------------------------------------------- #
# 工具函数
# --------------------------------------------------------------------------- #
def slugify(filename: str) -> str:
    """stage_00_gpu_driven_nanite_map.md -> stage-00-gpu-driven-nanite-map"""
    name = filename.rsplit(".", 1)[0]
    return name.replace("_", "-").lower() + ".html"


def normalize_generated_text(value: str) -> str:
    """移除模板插值产生的行尾空白，保持生成物可稳定审阅。"""
    return re.sub(r"[ \t]+(?=\n|$)", "", value)


def md_href_to_html(text: str) -> str:
    """
    把 markdown 渲染后的 html 中的内部 .md 链接改成 .html 链接。
    只改同目录下的 .md 引用，外链和锚点保持原样。
    """
    # 匹配 href="xxx.md" 或 href="xxx.md#anchor"
    pattern = re.compile(r'href="(?!https?://|mailto:|/|#)([^"#\s]+\.md)(#[^"]*)?"')

    def repl(m):
        md_name = m.group(1)
        anchor = m.group(2) or ""
        html_name = slugify(md_name)
        return f'href="{html_name}{anchor}"'

    return pattern.sub(repl, text)


def extract_title_and_status(md_text: str):
    """
    从 md 文本中抽取第一个 H1 作为标题，以及 "状态：xxx" 行作为状态徽章。
    返回 (title, status, body_md)
    其中 body_md 是去掉首个 H1 后的正文（如果首行是 H1）。
    """
    lines = md_text.splitlines()
    title = None
    status = None
    start = 0

    # 找第一个 H1
    for i, line in enumerate(lines):
        if line.startswith("# "):
            title = line[2:].strip()
            start = i + 1
            break

    if not title:
        title = "未命名笔记"

    body_lines = lines[start:]
    body_md = "\n".join(body_lines)

    # 抽取状态行（通常是 H1 后第一段非空文本，形如 "状态：xxx"）
    status_match = re.search(r"^状态[：:]\s*(.+)$", body_md, re.MULTILINE)
    if status_match:
        status = status_match.group(1).strip()
        # 把状态行从正文中移除（避免重复展示）
        body_md = body_md.replace(status_match.group(0), "", 1)

    return title, status, body_md


def render_markdown(md_text: str) -> str:
    """把 md 文本渲染成 html 片段。"""
    extensions = [
        "fenced_code",      # ``` 代码块
        "tables",           # 表格
        "toc",              # 自动生成锚点 id（用自定义 slugify 保留中文）
        "attr_list",        # {.class #id}
        "sane_lists",       # 更合理的列表解析
        "admonition",       # !!! 提示块
        "md_in_html",       # html 块内解析 md
    ]
    extension_configs = {
        "toc": {"permalink": False, "anchorlink": False, "slugify": _slugify},
        "fenced_code": {"lang_prefix": "language-"},
    }
    if _HAS_PYGMENTS:
        # codehilite 用 CSS class（noclasses=False），token 颜色由 style.css 提供
        # 选 monokai 暗色主题，和 .article-body pre 的深色背景一致
        try:
            return md_lib.markdown(
                md_text,
                extensions=extensions + ["codehilite"],
                extension_configs={
                    **extension_configs,
                    "codehilite": {
                        "guess_lang": False,
                        "noclasses": False,
                        "pygments_style": "monokai",
                        "css_class": "codehilite",
                    },
                },
            )
        except Exception:
            pass
    # 无 pygments 或出错时退回基本渲染
    return md_lib.markdown(md_text, extensions=extensions, extension_configs=extension_configs)


def get_pygments_css() -> str:
    """生成 pygments monokai 主题的 CSS 片段，供 .codehilite 使用。"""
    if not _HAS_PYGMENTS:
        return ""
    try:
        return HtmlFormatter(style="monokai").get_style_defs(".codehilite")
    except Exception:
        return ""


# --------------------------------------------------------------------------- #
# 共享样式
# --------------------------------------------------------------------------- #
CSS = r"""/* ===== learning_notes site theme ===== */
:root {
  --ink: #17242b;
  --muted: #5c6b73;
  --line: #d8e0e3;
  --paper: #f7f9f8;
  --white: #ffffff;
  --teal: #087f7b;
  --teal-dark: #06645f;
  --teal-soft: #e5f4f1;
  --blue: #315fa8;
  --blue-soft: #eaf0fa;
  --amber: #b96f00;
  --amber-soft: #fff2d7;
  --coral: #b7433d;
  --coral-soft: #fdecea;
  --green: #477b3b;
  --green-soft: #edf5e9;
  --violet: #71558f;
  --violet-soft: #f2edf7;
  --shadow: 0 8px 28px rgba(23, 36, 43, 0.08);
  --radius: 8px;
  --content: 1240px;
}
* { box-sizing: border-box; }
html { scroll-behavior: smooth; scroll-padding-top: 88px; }
body {
  margin: 0;
  color: var(--ink);
  background: var(--paper);
  font-family: Inter, ui-sans-serif, system-ui, -apple-system, BlinkMacSystemFont,
    "Segoe UI", "PingFang SC", "Hiragino Sans GB", "Microsoft YaHei", sans-serif;
  line-height: 1.7;
  letter-spacing: 0;
}
a { color: var(--blue); text-underline-offset: 3px; }
code {
  padding: 0.12rem 0.34rem;
  border: 1px solid #dbe3e5;
  border-radius: 4px;
  background: #f0f4f4;
  font-family: "SFMono-Regular", Consolas, "Courier New", monospace;
  font-size: 0.9em;
}

/* 阅读进度条 */
.reading-progress {
  position: fixed;
  z-index: 100;
  top: 0; left: 0;
  width: 0;
  height: 3px;
  background: var(--coral);
  transition: width 0.1s ease-out;
}

/* 顶栏 */
.topbar {
  position: sticky;
  z-index: 90;
  top: 0;
  border-bottom: 1px solid var(--line);
  background: rgba(255, 255, 255, 0.96);
  backdrop-filter: blur(12px);
}
.topbar-inner {
  display: flex;
  align-items: center;
  gap: 20px;
  max-width: var(--content);
  min-height: 64px;
  margin: 0 auto;
  padding: 8px 24px;
}
.brand { flex: 0 0 auto; display: flex; flex-direction: column; text-decoration: none; color: var(--ink); }
.brand strong { font-size: 0.98rem; color: var(--teal); }
.brand span { font-size: 0.72rem; color: var(--muted); }

/* 顶栏导航：横向滚动 */
.nav {
  display: flex;
  flex: 1 1 auto;
  gap: 4px;
  overflow-x: auto;
  scrollbar-width: none;
}
.nav::-webkit-scrollbar { display: none; }
.nav a {
  flex: 0 0 auto;
  padding: 6px 10px;
  border-radius: 6px;
  color: #3f5058;
  font-size: 0.8rem;
  font-weight: 650;
  text-decoration: none;
  white-space: nowrap;
}
.nav a:hover, .nav a.active { color: var(--teal); background: var(--teal-soft); }

/* 移动端菜单按钮 */
.nav-toggle {
  display: none;
  min-width: 40px;
  height: 36px;
  border: 1px solid var(--line);
  border-radius: 6px;
  background: var(--white);
  cursor: pointer;
  font-size: 1.1rem;
}

/* 主体布局：侧边 TOC + 正文 */
.layout {
  display: grid;
  grid-template-columns: 240px minmax(0, 1fr);
  gap: 40px;
  max-width: var(--content);
  margin: 0 auto;
  padding: 32px 24px 80px;
}

/* 侧边 TOC */
.toc-side {
  position: sticky;
  top: 88px;
  align-self: start;
  max-height: calc(100vh - 110px);
  overflow-y: auto;
  padding: 4px 0;
  font-size: 0.82rem;
}
.toc-side h4 {
  margin: 0 0 10px;
  color: var(--muted);
  font-size: 0.72rem;
  font-weight: 800;
  text-transform: uppercase;
  letter-spacing: 0.04em;
}
.toc-side ul { list-style: none; margin: 0; padding: 0; }
.toc-side li { margin: 0; }
.toc-side a {
  display: block;
  padding: 5px 10px;
  border-left: 2px solid transparent;
  color: #4a5a62;
  text-decoration: none;
  font-size: 0.82rem;
  line-height: 1.4;
}
.toc-side a:hover { color: var(--teal); background: var(--teal-soft); }
.toc-side a.active { color: var(--teal); border-left-color: var(--teal); background: var(--teal-soft); font-weight: 650; }
.toc-side .toc-h3 { padding-left: 22px; font-size: 0.78rem; color: var(--muted); }
.toc-side .toc-h3 a { font-size: 0.78rem; }

/* 文章容器 */
.article { min-width: 0; }
.article-header {
  margin-bottom: 28px;
  padding-bottom: 20px;
  border-bottom: 1px solid var(--line);
}
.eyebrow {
  margin: 0 0 8px;
  color: var(--teal);
  font-size: 0.74rem;
  font-weight: 800;
  text-transform: uppercase;
  letter-spacing: 0.04em;
}
.article-header h1 {
  margin: 0 0 12px;
  font-size: clamp(1.6rem, 3vw, 2.4rem);
  line-height: 1.18;
}
.article-meta { display: flex; flex-wrap: wrap; gap: 8px; align-items: center; }
.status-badge {
  display: inline-flex;
  align-items: center;
  min-height: 24px;
  padding: 3px 9px;
  border: 1px solid currentColor;
  border-radius: 5px;
  font-size: 0.72rem;
  font-weight: 750;
  color: var(--amber);
  background: var(--amber-soft);
}
.status-badge.done { color: var(--green); background: var(--green-soft); }
.status-badge.todo { color: var(--coral); background: var(--coral-soft); }
.status-badge.partial { color: var(--amber); background: var(--amber-soft); }
.src-link {
  margin-left: auto;
  font-size: 0.76rem;
  color: var(--muted);
  text-decoration: none;
}
.src-link:hover { color: var(--teal); }

/* 正文排版 */
.article-body h1 { display: none; }  /* 首个 H1 已在 header 展示 */
.article-body h2 {
  margin: 40px 0 14px;
  padding-bottom: 8px;
  border-bottom: 1px solid var(--line);
  font-size: 1.45rem;
  line-height: 1.25;
  scroll-margin-top: 88px;
}
.article-body h3 {
  margin: 28px 0 10px;
  font-size: 1.1rem;
  scroll-margin-top: 88px;
}
.article-body h4 {
  margin: 22px 0 8px;
  font-size: 0.95rem;
  color: #2a3a42;
}
.article-body p { margin: 0 0 14px; }
.article-body ul, .article-body ol { margin: 0 0 16px; padding-left: 1.6em; }
.article-body li { margin: 4px 0; }
.article-body blockquote {
  margin: 16px 0;
  padding: 10px 16px;
  border-left: 4px solid var(--teal);
  background: var(--teal-soft);
  color: #2a3a42;
}
.article-body blockquote p { margin: 0; }
.article-body a { color: var(--blue); }
.article-body hr {
  margin: 32px 0;
  border: 0;
  border-top: 1px dashed var(--line);
}
.article-body table {
  width: 100%;
  margin: 16px 0;
  border-collapse: collapse;
  font-size: 0.9rem;
  box-shadow: var(--shadow);
  background: var(--white);
  border-radius: var(--radius);
  overflow: hidden;
}
.article-body th, .article-body td {
  padding: 10px 14px;
  border-bottom: 1px solid var(--line);
  text-align: left;
  vertical-align: top;
}
.article-body th {
  background: #eef5f3;
  color: var(--teal-dark);
  font-weight: 750;
}
.article-body tr:last-child td { border-bottom: 0; }
.article-body tr:nth-child(even) td { background: #fafcfc; }

/* 代码块 —— 暗色主题（pygments monokai token 颜色由动态注入的 css 提供） */
.article-body pre {
  margin: 16px 0;
  padding: 16px 18px;
  border: 1px solid #1a2c33;
  border-radius: var(--radius);
  background: #0f1e24;
  color: #e6edf0;
  overflow-x: auto;
  font-size: 0.84rem;
  line-height: 1.55;
}
.article-body pre code {
  padding: 0;
  border: 0;
  background: transparent;
  color: inherit;
  font-size: inherit;
  font-family: "SFMono-Regular", Consolas, "Courier New", monospace;
}
.article-body .codehilite {
  margin: 16px 0;
  background: #0f1e24;
  border: 1px solid #1a2c33;
  border-radius: var(--radius);
  overflow: hidden;
}
.article-body .codehilite pre {
  margin: 0;
  padding: 16px 18px;
  border: 0;
  background: transparent;
  color: #e6edf0;
  overflow-x: auto;
  font-size: 0.84rem;
  line-height: 1.55;
}
.article-body .codehilite code {
  padding: 0;
  border: 0;
  background: transparent;
  color: inherit;
  font-family: "SFMono-Regular", Consolas, "Courier New", monospace;
}

/* 文章底部 */
.article-footer {
  display: flex;
  flex-wrap: wrap;
  gap: 12px;
  justify-content: space-between;
  margin-top: 48px;
  padding-top: 20px;
  border-top: 1px solid var(--line);
}
.btn {
  display: inline-flex;
  align-items: center;
  min-height: 38px;
  padding: 7px 14px;
  border: 1px solid #b9c8cd;
  border-radius: 6px;
  background: var(--white);
  color: var(--ink);
  text-decoration: none;
  font-size: 0.84rem;
  font-weight: 650;
  cursor: pointer;
}
.btn:hover { border-color: var(--teal); color: var(--teal); }
.btn.primary { border-color: var(--teal); color: #fff; background: var(--teal); }
.btn.primary:hover { background: var(--teal-dark); color: #fff; }

/* ===== index 页 ===== */
.index-hero {
  border-bottom: 1px solid var(--line);
  background: linear-gradient(180deg, #f4f8f7 0%, var(--paper) 100%);
}
.index-hero-inner {
  max-width: var(--content);
  margin: 0 auto;
  padding: 60px 24px 48px;
}
.index-hero h1 {
  margin: 0 0 12px;
  font-size: clamp(1.8rem, 4vw, 3rem);
  line-height: 1.12;
}
.index-hero p {
  max-width: 760px;
  margin: 0 0 20px;
  color: #45565e;
  font-size: 1.02rem;
}
.index-hero .tags { display: flex; flex-wrap: wrap; gap: 8px; }
.index-hero .tag {
  display: inline-flex;
  align-items: center;
  padding: 4px 10px;
  border: 1px solid var(--teal);
  border-radius: 5px;
  color: var(--teal);
  background: var(--teal-soft);
  font-size: 0.76rem;
  font-weight: 700;
}

.index-body { max-width: var(--content); margin: 0 auto; padding: 48px 24px 80px; }
.index-section { margin-bottom: 56px; }
.index-section h2 {
  margin: 0 0 8px;
  font-size: 1.4rem;
}
.index-section .section-desc {
  margin: 0 0 22px;
  color: var(--muted);
  font-size: 0.92rem;
}
.card-grid {
  display: grid;
  grid-template-columns: repeat(auto-fill, minmax(320px, 1fr));
  gap: 18px;
}
.card {
  display: flex;
  flex-direction: column;
  padding: 18px 20px;
  border: 1px solid var(--line);
  border-top: 3px solid var(--teal);
  border-radius: var(--radius);
  background: var(--white);
  box-shadow: var(--shadow);
  text-decoration: none;
  color: inherit;
  transition: transform 0.15s ease, box-shadow 0.15s ease;
}
.card:hover { transform: translateY(-2px); box-shadow: 0 12px 32px rgba(23, 36, 43, 0.12); border-top-color: var(--coral); }
.card-stage { color: var(--teal); font-size: 0.72rem; font-weight: 850; letter-spacing: 0.04em; }
.card h3 { margin: 6px 0 8px; font-size: 1.02rem; line-height: 1.3; }
.card p { margin: 0; color: var(--muted); font-size: 0.84rem; line-height: 1.55; flex: 1; }
.card .card-foot { display: flex; gap: 8px; margin-top: 12px; }
.card .mini-badge {
  padding: 2px 7px;
  border-radius: 4px;
  font-size: 0.7rem;
  font-weight: 700;
  color: var(--amber);
  background: var(--amber-soft);
}
.card .mini-badge.done { color: var(--green); background: var(--green-soft); }
.card .mini-badge.todo { color: var(--coral); background: var(--coral-soft); }
.card .mini-badge.partial { color: var(--amber); background: var(--amber-soft); }
.card .mini-badge.info { color: var(--blue); background: var(--blue-soft); }

.index-foot {
  max-width: var(--content);
  margin: 0 auto;
  padding: 0 24px 60px;
  color: var(--muted);
  font-size: 0.84rem;
}

/* 响应式 */
@media (max-width: 920px) {
  .layout { grid-template-columns: 1fr; gap: 24px; }
  .toc-side {
    position: static;
    max-height: none;
    padding: 12px 16px;
    border: 1px solid var(--line);
    border-radius: var(--radius);
    background: var(--white);
  }
  .toc-side ul { display: none; }
  .toc-side.open ul { display: block; }
}
@media (max-width: 720px) {
  .nav-toggle { display: inline-flex; align-items: center; justify-content: center; }
  .nav { display: none; }
  .topbar-inner.expanded .nav {
    display: flex;
    flex-direction: column;
    position: absolute;
    top: 64px;
    left: 0;
    right: 0;
    padding: 12px 24px 16px;
    background: var(--white);
    border-bottom: 1px solid var(--line);
    box-shadow: var(--shadow);
  }
  .topbar-inner.expanded .nav a { padding: 8px 10px; }
}
"""

# --------------------------------------------------------------------------- #
# 共享脚本
# --------------------------------------------------------------------------- #
JS = r"""
// 阅读进度条
(function () {
  var bar = document.querySelector('.reading-progress');
  if (!bar) return;
  function update() {
    var h = document.documentElement;
    var scrolled = h.scrollTop;
    var total = h.scrollHeight - h.clientHeight;
    var pct = total > 0 ? (scrolled / total) * 100 : 0;
    bar.style.width = pct + '%';
  }
  window.addEventListener('scroll', update, { passive: true });
  update();
})();

// 侧边 TOC 当前章节高亮
(function () {
  var links = document.querySelectorAll('.toc-side a[href^="#"]');
  if (!links.length) return;
  var headings = [];
  links.forEach(function (a) {
    var id = a.getAttribute('href').slice(1);
    var h = document.getElementById(id);
    if (h) headings.push({ el: h, link: a });
  });
  function update() {
    var pos = window.scrollY + 120;
    var current = null;
    headings.forEach(function (h) {
      if (h.el.offsetTop <= pos) current = h;
    });
    links.forEach(function (a) { a.classList.remove('active'); });
    if (current) current.link.classList.add('active');
  }
  window.addEventListener('scroll', update, { passive: true });
  update();
})();

// 移动端导航展开
(function () {
  var btn = document.querySelector('.nav-toggle');
  var inner = document.querySelector('.topbar-inner');
  if (!btn || !inner) return;
  btn.addEventListener('click', function () {
    inner.classList.toggle('expanded');
  });
})();

// 移动端 TOC 折叠
(function () {
  var side = document.querySelector('.toc-side');
  if (!side) return;
  var head = side.querySelector('h4');
  if (!head) return;
  head.style.cursor = 'pointer';
  head.addEventListener('click', function () { side.classList.toggle('open'); });
})();
"""

# --------------------------------------------------------------------------- #
# 页面模板
# --------------------------------------------------------------------------- #
PAGE_TEMPLATE = """<!DOCTYPE html>
<html lang="zh-CN">
<head>
  <meta charset="utf-8">
  <meta name="viewport" content="width=device-width, initial-scale=1">
  <meta name="color-scheme" content="light">
  <title>{title} · Nanite Learning Notes</title>
  <link rel="stylesheet" href="assets/style.css">
</head>
<body>
  <div class="reading-progress"></div>
  <header class="topbar">
    <div class="topbar-inner">
      <a class="brand" href="index.html">
        <strong>Nanite Learning Notes</strong>
        <span>阶段讲解 · 证据归档 · 面试表达</span>
      </a>
      <nav class="nav">{nav_html}</nav>
      <button class="nav-toggle" aria-label="菜单">☰</button>
    </div>
  </header>

  <div class="layout">
    <aside class="toc-side">
      <h4>本页目录</h4>
      {toc_html}
    </aside>
    <article class="article">
      <div class="article-header">
        <p class="eyebrow">{eyebrow}</p>
        <h1>{title}</h1>
        <div class="article-meta">
          {status_html}
          <a class="src-link" href="source/{md_filename}" target="_blank">↗ 查看源 .md</a>
        </div>
      </div>
      <div class="article-body">
        {body_html}
      </div>
      <div class="article-footer">
        <a class="btn primary" href="index.html">← 返回总目录</a>
        <a class="btn" href="source/{md_filename}" target="_blank">查看源 .md</a>
      </div>
    </article>
  </div>

  <script src="assets/nav.js"></script>
</body>
</html>
"""


def build_nav_html(active_slug: str = "") -> str:
    """顶栏导航：总目录 + 各分组代表页面。"""
    items = ['<a href="index.html">总目录</a>']
    # 关键直达链接
    quick = [
        ("readme.html", "README"),
        ("learning-state.html", "进度"),
        ("content-scope.html", "证据规则"),
        ("ai-context-card.html", "AI 卡"),
        ("hierarchy-memory-layout.html", "内存布局"),
        ("aos-vs-soa.html", "AoS vs SoA"),
        ("dx12-nanite-framework.html", "DX12 框架"),
        ("nanite-architecture-overview.html", "架构总览"),
        ("nanite-pipeline-animation.html", "管线动画"),
    ]
    for href, label in quick:
        items.append(f'<a href="{href}">{label}</a>')
    # 阶段快捷
    items.append('<a href="index.html#stages">阶段 0–10</a>')
    # 标记当前
    if active_slug:
        items = [
            re.sub(r'href="' + re.escape(active_slug) + r'"',
                   'href="' + active_slug + '" class="active"', it)
            for it in items
        ]
    return "\n".join(items)


def build_toc_html(body_html: str) -> str:
    """从渲染后的 html 中提取 h2/h3 生成侧边目录。"""
    toc = []
    for m in re.finditer(r'<(h[23])\s+id="([^"]+)"[^>]*>(.*?)</\1>', body_html, re.DOTALL):
        level = m.group(1)
        hid = m.group(2)
        text = re.sub(r'<[^>]+>', '', m.group(3)).strip()
        text = html.unescape(text)
        if not text:
            continue
        cls = " toc-h3" if level == "h3" else ""
        toc.append(f'<li class="toc-h2{cls}"><a href="#{hid}">{html.escape(text)}</a></li>')
    if not toc:
        return '<p style="color:var(--muted);font-size:0.8rem;">无目录</p>'
    return "<ul>\n" + "\n".join(toc) + "\n</ul>"


def classify_status(status: str) -> str:
    """把自然语言状态分成 done / todo / partial / info，避免“已完成…待完成”被误判。"""
    if not status:
        return "info"
    s = status.lower()
    has_done = any(k in s for k in ["已完成", "已归档", "已验证", "done"])
    has_pending = any(k in s for k in ["待", "未完成", "todo", "pending"])
    if has_done and has_pending:
        return "partial"
    if has_pending:
        return "todo"
    if has_done:
        return "done"
    return "info"


def build_status_html(status: str) -> str:
    if not status:
        return ""
    kind = classify_status(status)
    cls = "status-badge" if kind == "info" else f"status-badge {kind}"
    return f'<span class="{cls}">{html.escape(status)}</span>'


def render_page(md_path: Path, eyebrow: str) -> tuple:
    """渲染单个 md 为完整 html 页面，返回 (slug, html, meta)。"""
    md_text = md_path.read_text(encoding="utf-8")
    title, status, body_md = extract_title_and_status(md_text)

    body_html = render_markdown(body_md)
    body_html = md_href_to_html(body_html)

    toc_html = build_toc_html(body_html)
    status_html = build_status_html(status)
    slug = slugify(md_path.name)

    page = PAGE_TEMPLATE.format(
        title=html.escape(title),
        nav_html=build_nav_html(active_slug=slug),
        toc_html=toc_html,
        eyebrow=html.escape(eyebrow),
        status_html=status_html,
        body_html=body_html,
        md_filename=md_path.name,
    )
    meta = {
        "title": title,
        "status": status,
        "slug": slug,
        "md_filename": md_path.name,
        "size": md_path.stat().st_size,
    }
    return slug, page, meta


# --------------------------------------------------------------------------- #
# index 页
# --------------------------------------------------------------------------- #
INDEX_TEMPLATE = """<!DOCTYPE html>
<html lang="zh-CN">
<head>
  <meta charset="utf-8">
  <meta name="viewport" content="width=device-width, initial-scale=1">
  <meta name="color-scheme" content="light">
  <title>Nanite Learning Notes · 学习笔记总目录</title>
  <link rel="stylesheet" href="assets/style.css">
</head>
<body>
  <div class="reading-progress"></div>
  <header class="topbar">
    <div class="topbar-inner">
      <a class="brand" href="index.html">
        <strong>Nanite Learning Notes</strong>
        <span>阶段讲解 · 证据归档 · 面试表达</span>
      </a>
      <nav class="nav">{nav_html}</nav>
      <button class="nav-toggle" aria-label="菜单">☰</button>
    </div>
  </header>

  <section class="index-hero">
    <div class="index-hero-inner">
      <h1>Nanite 学习笔记</h1>
      <p>围绕 Nanite 面试学习计划的阶段讲解、项目映射、RenderDoc 证据与面试表达。
      Markdown 与专题页源码均受版本控制，重新运行 <code>build_site.py</code> 即可刷新本站点。</p>
      <div class="tags">
        <span class="tag">DX12</span>
        <span class="tag">GPU-driven</span>
        <span class="tag">BVH / Hierarchy</span>
        <span class="tag">Cluster / VisBuffer</span>
        <span class="tag">LOD 自动切换</span>
      </div>
    </div>
  </section>

  <main class="index-body">
    {sections_html}
  </main>

  <footer class="index-foot">
    <p>共 {count} 篇内容 · 由 <code>build_site.py</code> 从 <code>*.md</code> 与 <code>site_extras/*.html</code> 生成 · 修改源码后重跑构建与检查。</p>
  </footer>

  <script src="assets/nav.js"></script>
</body>
</html>
"""


def first_paragraph(md_text: str, max_len: int = 140) -> str:
    """抽取 md 正文里第一段非空、非代码、非标题的文本作为卡片摘要。"""
    lines = md_text.splitlines()
    skip_code = False
    for line in lines:
        s = line.strip()
        if s.startswith("```"):
            skip_code = not skip_code
            continue
        if skip_code:
            continue
        if not s:
            continue
        if s.startswith("#"):
            continue
        if s.startswith("状态") or s.startswith("|"):
            continue
        # 去掉 markdown 链接/强调
        s = re.sub(r"`([^`]+)`", r"\1", s)
        s = re.sub(r"\[([^\]]+)\]\([^)]+\)", r"\1", s)
        s = re.sub(r"[*_~]", "", s)
        if len(s) > max_len:
            s = s[:max_len - 1] + "…"
        return s
    return ""


def build_card(meta: dict, md_text: str, stage_label: str = "") -> str:
    summary = first_paragraph(md_text)
    status = meta.get("status") or ""
    kind = classify_status(status)
    if kind == "done":
        badge_cls, badge_text = "mini-badge done", "已完成"
    elif kind == "todo":
        badge_cls, badge_text = "mini-badge todo", "待办"
    elif kind == "partial":
        badge_cls, badge_text = "mini-badge partial", "部分完成"
    elif status:
        badge_cls, badge_text = "mini-badge info", "进行中"
    else:
        badge_cls, badge_text = "mini-badge info", "笔记"

    stage_html = f'<div class="card-stage">{html.escape(stage_label)}</div>' if stage_label else ""
    return f"""
    <a class="card" href="{meta['slug']}">
      {stage_html}
      <h3>{html.escape(meta['title'])}</h3>
      <p>{html.escape(summary)}</p>
      <div class="card-foot">
        <span class="{badge_cls}">{badge_text}</span>
      </div>
    </a>"""


def build_extra_card(meta: dict) -> str:
    return f"""
    <a class="card" href="{meta['filename']}">
      <div class="card-stage">专题图解</div>
      <h3>{html.escape(meta['title'])}</h3>
      <p>{html.escape(meta['summary'])}</p>
      <div class="card-foot">
        <span class="mini-badge info">{html.escape(meta['status'])}</span>
      </div>
    </a>"""


def build_index(nav_html: str, all_metas: dict) -> str:
    sections = []
    total = 0

    for cat_name, files in CATEGORY_ORDER.items():
        cards = []
        for fname in files:
            md_path = SRC_DIR / fname
            if not md_path.exists():
                continue
            meta = all_metas.get(fname)
            if not meta:
                continue
            md_text = md_path.read_text(encoding="utf-8")
            stage_label = ""
            # 阶段笔记加阶段标签
            m = re.match(r"stage_(\d+)_", fname)
            if m:
                stage_label = f"阶段 {int(m.group(1))}"
            cards.append(build_card(meta, md_text, stage_label))
            total += 1

        # 分组描述
        if cat_name == "概览与协议":
            desc = "学习规则、当前进度、AI 协作协议和日常入口。"
            sid = ""
        elif cat_name == "DX12 框架参考":
            desc = "DX12 / Nanite 运行时框架的支撑解释词典，按需查阅。"
            sid = ""
        else:
            desc = "按 006–038 学习路线推进的每个阶段讲解、证据与面试表达。"
            sid = ' id="stages"'

        cards_html = "\n".join(cards)
        sections.append(f"""
    <section class="index-section"{sid}>
      <h2>{html.escape(cat_name)}</h2>
      <p class="section-desc">{desc}</p>
      <div class="card-grid">
        {cards_html}
      </div>
    </section>""")

    extra_cards = "\n".join(build_extra_card(meta) for meta in EXTRA_PAGES)
    sections.insert(2, f"""
    <section class="index-section" id="architecture">
      <h2>架构图解</h2>
      <p class="section-desc">专题页同样来自受版本控制的源码，并明确区分 038 项目事实与完整 UE Nanite 对照。</p>
      <div class="card-grid">
        {extra_cards}
      </div>
    </section>""")
    total += len(EXTRA_PAGES)

    return INDEX_TEMPLATE.format(
        nav_html=nav_html,
        sections_html="\n".join(sections),
        count=total,
    )


# --------------------------------------------------------------------------- #
# 主流程
# --------------------------------------------------------------------------- #
def main():
    print(f"[build] 源目录: {SRC_DIR}")
    print(f"[build] 输出目录: {OUT_DIR}")

    backup_dir = NOTES_DIR / "_site.previous"
    # 如果上次进程恰好在目录交换期间中断，先恢复仍完整的旧站点。
    if not OUT_DIR.exists() and backup_dir.exists():
        backup_dir.rename(OUT_DIR)

    categorized = {name for files in CATEGORY_ORDER.values() for name in files}
    md_files = sorted(SRC_DIR.glob("*.md"))
    unlisted = [path.name for path in md_files if path.name not in categorized]
    missing = sorted(categorized - {path.name for path in md_files})
    if unlisted or missing:
        problems = []
        if unlisted:
            problems.append(f"未加入 CATEGORY_ORDER: {', '.join(unlisted)}")
        if missing:
            problems.append(f"CATEGORY_ORDER 中不存在: {', '.join(missing)}")
        sys.exit("[build] 文档清单不一致：" + "；".join(problems))

    missing_extras = [meta["filename"] for meta in EXTRA_PAGES if not (EXTRAS_DIR / meta["filename"]).is_file()]
    if missing_extras:
        sys.exit("[build] 缺少专题页源码：" + ", ".join(missing_extras))
    if not SERVE_SCRIPT.is_file():
        sys.exit(f"[build] 缺少站点启动脚本：{SERVE_SCRIPT}")

    build_dir = Path(tempfile.mkdtemp(prefix="_site-build-", dir=NOTES_DIR))
    atexit.register(lambda: shutil.rmtree(build_dir, ignore_errors=True) if build_dir.exists() else None)
    assets_dir = build_dir / "assets"
    source_dir = build_dir / "source"
    assets_dir.mkdir(parents=True)
    source_dir.mkdir(parents=True)

    # 写入共享资源：自定义样式 + pygments monokai token 颜色
    pyg_css = get_pygments_css()
    full_css = CSS + "\n\n/* ===== pygments monokai token 颜色 ===== */\n" + pyg_css
    (assets_dir / "style.css").write_text(normalize_generated_text(full_css), encoding="utf-8")
    (assets_dir / "nav.js").write_text(normalize_generated_text(JS), encoding="utf-8")
    print(f"[build] 写入 assets/style.css ({len(full_css)} bytes)")
    print(f"[build] 写入 assets/nav.js ({len(JS)} bytes)")

    # 收集所有 md（排除 _site、build_site.py 同级非 md）
    all_metas = {}
    nav_html = build_nav_html(active_slug="index.html")

    # 先渲染所有页面，收集 meta
    print(f"[build] 发现 {len(md_files)} 个 md 文件")

    for md_path in md_files:
        # 根据文件名判断 eyebrow
        fname = md_path.name
        if fname.startswith("stage_"):
            m = re.match(r"stage_(\d+)_", fname)
            eyebrow = f"阶段 {int(m.group(1))} 笔记" if m else "阶段笔记"
        elif fname == "README.md":
            eyebrow = "学习笔记总览"
        elif fname == "AI_CONTEXT_CARD.md":
            eyebrow = "AI 协作短卡"
        elif fname == "AI_LEARNING_PROTOCOL.md":
            eyebrow = "AI 协作协议"
        elif fname == "LEARNING_STATE.md":
            eyebrow = "当前学习进度"
        elif fname == "DX12_NANITE_FRAMEWORK.md":
            eyebrow = "DX12 框架参考"
        else:
            eyebrow = "学习笔记"

        slug, page_html, meta = render_page(md_path, eyebrow)
        (build_dir / slug).write_text(normalize_generated_text(page_html), encoding="utf-8")
        shutil.copy2(md_path, source_dir / md_path.name)
        all_metas[fname] = meta
        print(f"[build] {fname} -> {slug}  ({meta['title']})")

    # 生成 index
    index_html = build_index(nav_html, all_metas)
    (build_dir / "index.html").write_text(normalize_generated_text(index_html), encoding="utf-8")

    for meta in EXTRA_PAGES:
        shutil.copy2(EXTRAS_DIR / meta["filename"], build_dir / meta["filename"])
        print(f"[build] site_extras/{meta['filename']} -> {meta['filename']}")

    shutil.copy2(SERVE_SCRIPT, build_dir / SERVE_SCRIPT.name)
    print(f"[build] {SERVE_SCRIPT.name} -> {SERVE_SCRIPT.name}")

    # 所有内容均成功生成后才替换旧站点；替换失败时恢复旧目录。
    if backup_dir.exists():
        shutil.rmtree(backup_dir)
    if OUT_DIR.exists():
        OUT_DIR.rename(backup_dir)
    try:
        build_dir.rename(OUT_DIR)
    except Exception:
        if backup_dir.exists() and not OUT_DIR.exists():
            backup_dir.rename(OUT_DIR)
        raise
    if backup_dir.exists():
        shutil.rmtree(backup_dir)

    total_pages = len(all_metas) + len(EXTRA_PAGES)
    print(f"[build] index.html  (共 {total_pages} 篇内容)")

    print(f"\n[done] 站点已生成在: {OUT_DIR}")
    print(f"[done] 双击打开: {OUT_DIR / 'index.html'}")
    print(f"[done] 或启动本地服务器:")
    print(f"       python -m http.server 8000 --directory \"{OUT_DIR}\"")


if __name__ == "__main__":
    main()