# 维护与贡献指南

## 修改现有结论

1. 找到支撑结论的第一方来源，并确认它覆盖同一 API、架构、SKU、形态和版本。
2. 判断结论属于规范保证、架构事实、产品规格、实验结果还是工程推断。
3. 补足数值的单位、方向/聚合范围、dense/sparse、理论/实测等上下文。
4. 只更新实际复核过的页面 `last-reviewed`；跨页高风险事实同时更新 `site-data.js` 的 `verified`。
5. 在 `CHANGELOG.md` 的 Unreleased 中写明用户可见变化。
6. 运行 `python3 gpu-knowledge-site/check_site.py`。

## 新增页面

- 文件名使用小写英文和连字符，并加入 `site-data.js` 的 `pages`。
- 必须包含唯一 `title`、`description`、`content-status`、`last-reviewed`、`content-scope`。
- 引入 `styles.css`、`site-data.js` 和 `site.js`，正文放在一个 `main` 中。
- 页面开头声明适用范围，页末列出直接支撑正文的官方/原始来源。
- 在 `index.html` 专题区增加入口，并补充 README 页面表。
- 所有页内 ID 唯一；本地链接和目标锚点必须存在。

最小 Head：

```html
<meta name="description" content="...">
<meta name="content-status" content="reviewed">
<meta name="last-reviewed" content="YYYY-MM-DD">
<meta name="content-scope" content="...">
<link rel="stylesheet" href="./styles.css">
<script src="./site-data.js" defer></script>
<script src="./site.js" defer></script>
```

## 新增统一事实

只把会跨页面复用、容易漂移或风险较高的值加入 `site-data.js`：

```js
"vendor.arch.fact": {
  "value": 32,
  "unit": "warps/SM",
  "scope": "exact architecture or SKU",
  "source": "https://official-source.example/",
  "verified": "YYYY-MM-DD"
}
```

正文用 `<span data-fact="vendor.arch.fact">32</span>` 引用。显示文本要带读者需要的单位；注册表值用于治理和溯源，不会在运行时覆盖正文，但检查器会要求可见文本包含完全一致的注册值。

## 性能数据

提交实测表格时必须同时提供：

- 完整硬件/软件环境；
- 输入数据、Shape、分辨率或模型阶段；
- warm-up、样本数、同步位置和统计方式；
- 正确性/质量阈值；
- 原始样本或可重新运行的命令；
- 结果是冷启动、稳态、P50、P95 还是峰值。

没有这些条件时，把内容写成测量方法或空白实验模板，不填模拟结果。

## 提交前检查

```bash
node --check gpu-knowledge-site/site-data.js
node --check gpu-knowledge-site/site.js
python3 gpu-knowledge-site/check_site.py
```

可联网环境下再运行：

```bash
python3 gpu-knowledge-site/check_site.py --external
```

外链返回 403/429 可能是防爬或限流，需人工打开；404/410 应修复或改用官方归档。
