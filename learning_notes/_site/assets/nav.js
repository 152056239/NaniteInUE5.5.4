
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
