# HistoryView 公开图册

这是随 HistoryView 仓库发布的可编辑 GeoJSON 和 JSON 数据。它来自 [江山时序 Jiangshan Atlas](https://github.com/DeanChensj/jiangshan-map/tree/b738851666b7b18a22c2737846c5d321ab6b18b7)，固定上游提交为 `b738851666b7b18a22c2737846c5d321ab6b18b7`。

## 内容

- `snapshots/` 含 231 个时段快照，覆盖公元前 403 年至公元 2026 年。历史疆域和政区面主要覆盖至 1948 年，现代快照为空面并保留事件与现代参照层
- `content/` 含历史地名、人物、事件、行迹、专题和多语言索引
- `layers/` 含水系、关隘、城址、事件、现代城市、现代省名与省际共用线，以及 Natural Earth 全球陆地轮廓
- `assets/` 含地形晕渲图和 283 个分级瓦片
- `manifest.json` 记录版本、范围、统计和许可摘要
- `SHA256SUMS` 可用于核对数据是否完整

## 许可与来源

江山时序明示可公开的历史数据、内容和地形资源按 GPL-3.0 提供。请保留 `GPL-3.0.txt`、本文件和 `ATTRIBUTION.md`。政权轮廓以 [historical-basemaps](https://github.com/aourednik/historical-basemaps) 为起点，一级政区据上游说明为手绘，其他内容由上游项目整理。历史图形为示意性近似，逐要素来源和准确性不能由本项目保证。

`modern_settlements.geojson`、`modern_provinces.geojson` 和 `modern_province_labels.geojson` 是独立的 OpenStreetMap 衍生数据，按 ODbL 1.0 提供。详情见 `ATTRIBUTION.md`。

本公开版排除了上游的 CHGIS/Hartwell 郡州府层、DataV 现代省界、现代邻国面和音频。HistoryView 额外加入的现代事件位于仓库根目录的 `data/history-modern-milestones.json`。

## 筛选说明

公开快照来自上游导出后经过独立筛选。筛选删除了与已知 CHGIS、Hartwell 或 DataV 参考线段完整重合的多边形子面。剩余数据仍可能与其他来源局部共线，部分轮廓也可能不完整。这个过程减少了已知混合来源的直接复用，但不能替代权利审查。

## 使用限制

这些数据用于历史地图浏览和研究。它们不是测绘成果，不构成现代国界或行政区的法律主张。复用时请同时遵守 GPL-3.0、ODbL 1.0 和 Natural Earth 的署名要求，并保留各自的来源说明。
