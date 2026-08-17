(function () {
  "use strict";

  const data = window.GPU_SITE_DATA;
  if (!data) return;

  function currentFile() {
    const file = location.pathname.split("/").pop();
    return file || "index.html";
  }

  function buildMobileNav() {
    if (document.querySelector(".site-mobile-nav")) return;
    const details = document.createElement("details");
    details.className = "site-mobile-nav";
    const summary = document.createElement("summary");
    summary.textContent = "全站目录";
    details.appendChild(summary);
    const nav = document.createElement("nav");
    nav.setAttribute("aria-label", "全站移动导航");
    const byLayer = groupPagesByLayer();
    (data.layers || []).forEach((layer) => {
      const pages = byLayer.get(layer.id) || [];
      if (!pages.length) return;
      const heading = document.createElement("strong");
      heading.textContent = `${layer.id} · ${layer.title}`;
      nav.appendChild(heading);
      const list = document.createElement("ul");
      pages.forEach((page) => {
        const item = document.createElement("li");
        const link = document.createElement("a");
        link.href = "./" + page.file;
        link.textContent = page.title;
        if (page.file === currentFile()) link.setAttribute("aria-current", "page");
        item.appendChild(link);
        list.appendChild(item);
      });
      nav.appendChild(list);
    });
    details.appendChild(nav);
    document.body.insertBefore(details, document.body.firstChild);
  }

  function groupPagesByLayer() {
    const byLayer = new Map();
    (data.pages || []).forEach((page) => {
      const id = page.layer || "L0";
      if (!byLayer.has(id)) byLayer.set(id, []);
      byLayer.get(id).push(page);
    });
    return byLayer;
  }

  function buildLayerSidebar() {
    if (document.querySelector(".site-layer-nav")) return;
    // 两种页面外壳：旧专题页 .sidebar，knowledge-page 用 .article-toc
    const sidebar = document.querySelector(".sidebar");
    const toc = document.querySelector(".article-toc");
    const host = sidebar || toc;
    if (!host) return;
    const layers = data.layers || [];
    if (!layers.length) return;
    const byLayer = groupPagesByLayer();
    const block = document.createElement("div");
    block.className = "site-layer-nav";
    block.setAttribute("aria-label", "全站知识体系分层");
    const file = currentFile();
    layers.forEach((layer) => {
      const pages = byLayer.get(layer.id) || [];
      const row = document.createElement("div");
      row.className = "layer-group";
      const head = document.createElement("div");
      head.className = "layer-head";
      head.innerHTML = `<span class="layer-badge">${layer.id}</span><span class="layer-name">${layer.title}</span>`;
      row.appendChild(head);
      if (pages.length) {
        const list = document.createElement("div");
        list.className = "layer-links";
        pages.forEach((page) => {
          const link = document.createElement("a");
          link.href = "./" + page.file;
          link.textContent = page.title;
          if (page.file === file) {
            link.classList.add("active");
            link.setAttribute("aria-current", "page");
          }
          list.appendChild(link);
        });
        row.appendChild(list);
      }
      block.appendChild(row);
    });
    if (sidebar) {
      const header = sidebar.querySelector(".sidebar-header");
      if (header) header.after(block);
      else sidebar.prepend(block);
    } else if (toc) {
      const heading = toc.querySelector("strong");
      if (heading) heading.after(block);
      else toc.prepend(block);
    }
  }

  function addSkipLinkAndMainTarget() {
    const main = document.querySelector("main");
    if (!main) return;
    if (!main.id) main.id = "main-content";
    if (document.querySelector(".skip-link")) return;
    const link = document.createElement("a");
    link.className = "skip-link";
    link.href = "#" + main.id;
    link.textContent = "跳到正文";
    document.body.insertBefore(link, document.body.firstChild);
  }

  function addReviewBanner() {
    const main = document.querySelector("main");
    if (!main || main.querySelector(".review-banner")) return;
    const status = document.querySelector('meta[name="content-status"]')?.content || "reviewed";
    const reviewed = document.querySelector('meta[name="last-reviewed"]')?.content || data.site.lastReviewed;
    const scope = document.querySelector('meta[name="content-scope"]')?.content || data.site.scope;
    const banner = document.createElement("aside");
    banner.className = "review-banner";
    banner.setAttribute("aria-label", "内容版本与适用范围");
    banner.innerHTML = `<strong>${status === "reviewed" ? "已复核" : "草稿"}</strong><span>内容版本 ${data.site.contentVersion}</span><span>最后技术复核 ${reviewed}</span><span>${scope}</span>`;
    main.insertBefore(banner, main.firstChild);
  }

  function improveExternalLinks() {
    document.querySelectorAll('a[target="_blank"]').forEach((link) => {
      const rel = new Set((link.getAttribute("rel") || "").split(/\s+/).filter(Boolean));
      rel.add("noopener");
      rel.add("noreferrer");
      link.setAttribute("rel", [...rel].join(" "));
    });
  }

  function configureTabList(container, buttons, panelFor) {
    buttons.forEach((button, index) => {
      const panel = panelFor(button);
      button.setAttribute("role", "tab");
      if (!button.id) button.id = `site-tab-${Math.random().toString(36).slice(2)}`;
      if (panel) {
        button.setAttribute("aria-controls", panel.id);
        panel.setAttribute("role", "tabpanel");
        panel.setAttribute("aria-labelledby", button.id);
      }
      const selected = button.classList.contains("active");
      button.setAttribute("aria-selected", String(selected));
      button.tabIndex = selected ? 0 : -1;
      button.addEventListener("click", () => {
        buttons.forEach((candidate) => {
          const active = candidate === button;
          candidate.setAttribute("aria-selected", String(active));
          candidate.tabIndex = active ? 0 : -1;
        });
      });
      button.addEventListener("keydown", (event) => {
        if (!["ArrowLeft", "ArrowRight", "Home", "End"].includes(event.key)) return;
        event.preventDefault();
        let next = index;
        if (event.key === "ArrowLeft") next = (index - 1 + buttons.length) % buttons.length;
        if (event.key === "ArrowRight") next = (index + 1) % buttons.length;
        if (event.key === "Home") next = 0;
        if (event.key === "End") next = buttons.length - 1;
        buttons[next].focus();
        buttons[next].click();
      });
    });
    container.setAttribute("role", "tablist");
  }

  function improveTabs() {
    const gen = document.querySelector(".gen-tabs");
    if (gen) {
      const buttons = [...gen.querySelectorAll("button")];
      configureTabList(gen, buttons, (button) => document.getElementById("gen-" + button.dataset.gen));
    }
    const arch = document.querySelector(".tabs");
    const archPanel = document.querySelector(".arch-layout");
    if (arch && archPanel) {
      if (!archPanel.id) archPanel.id = "architecture-tab-panel";
      configureTabList(arch, [...arch.querySelectorAll("button")], () => archPanel);
    }
  }

  function attachFactMetadata() {
    document.querySelectorAll("[data-fact]").forEach((element) => {
      const fact = data.facts[element.dataset.fact];
      if (!fact) return;
      element.classList.add("verified-fact");
      element.title = `${fact.scope}；来源核验 ${fact.verified}`;
    });
  }

  function markCurrentLinks() {
    const file = currentFile();
    document.querySelectorAll("a[href]").forEach((link) => {
      const target = link.getAttribute("href").split("#", 1)[0].split("?", 1)[0];
      if (target === file || target === "./" + file) link.setAttribute("aria-current", "page");
    });
  }

  function init() {
    addSkipLinkAndMainTarget();
    buildLayerSidebar();
    buildMobileNav();
    addReviewBanner();
    improveExternalLinks();
    improveTabs();
    attachFactMetadata();
    markCurrentLinks();
  }

  if (document.readyState === "loading") document.addEventListener("DOMContentLoaded", init);
  else init();
})();
