# HistoryView 数据与授权说明

仓库中的程序代码按根目录 `LICENSE` 的 Apache-2.0 发布。`data/atlas` 是随仓库发布的独立数据集，适用的许可、署名和来源以该目录的 `README.md`、`ATTRIBUTION.md`、`manifest.json` 和 `SHA256SUMS` 为准。

## 公开图册

公开图册来自 [江山时序 Jiangshan Atlas](https://github.com/DeanChensj/jiangshan-map)，固定在提交 `b738851666b7b18a22c2737846c5d321ab6b18b7`。HistoryView 只选取上游明示可按 GPL-3.0 发布的政权轮廓、一级政区、历史地名、事件、行迹、人物资料、水系和地形资源，并保留上游 GPL-3.0 文本和署名。

为降低混合来源带来的再分发风险，公开版没有包含上游的郡、州、府级 `prefecture` 图层，也没有包含 DataV 现代省界面、现代邻国面和古琴录音。历史图形是示意性资料，不能作为测绘、边界或历史事实的权威依据。

`data/atlas/snapshots/` 保存 230 幅历史快照和 1 幅现代空快照。公开筛选时移除了完整复用 CHGIS、Hartwell 或 DataV 参考线段的多边形子面。筛选不能证明每一条剩余边线的独立来源，部分轮廓可能因此不完整。筛选脚本和审查摘要保留在构建者的私有工作目录，没有把受限输入文件带入本仓库。

## OSM 数据

以下文件构成独立的 OSM 衍生数据库，按 ODbL 1.0 提供，并保留 © OpenStreetMap contributors 署名。

- `data/atlas/layers/modern_settlements.geojson`
- `data/atlas/layers/modern_provinces.geojson`
- `data/atlas/layers/modern_province_labels.geojson`

这些数据由 2026 年 12 月 23 日的 Overpass 查询结果筛选、简化和转换而来。项目没有使用 OSM 国界作为历史疆域，也没有把现代参照层解释为各历史年份的行政区。

## 其他资源

- `world_countries.geojson` 是 Natural Earth 1:50m Land，按 Natural Earth 条款作为公共领域资料使用
- `assets/terrain_relief.webp` 和 `assets/terrain/` 是江山时序说明中发布的 GPL-3.0 地形晕渲和瓦片
- `data/history-modern-milestones.json` 是 HistoryView 的现代事件补录，按 GPL-3.0 随代码发布

发布应用时应同时保留 `data/atlas/ATTRIBUTION.md` 中的署名，并向用户提供对应许可文本。仓库里的数据许可不会替代 App Store 审核、地图展示合规、当地测绘法规或其他上架要求。使用者需要自行核对目标地区和发行渠道的要求。

## 本地研究资料

`HistoryView-DataBuilder` 的未筛选研究目录可能含 CHGIS、Hartwell 或其他不能随本项目再分发的输入。它不属于本仓库，也没有被本次提交引用。不要把研究目录、原始缓存或受限图层复制到公开仓库、安装包或应用商店包。
