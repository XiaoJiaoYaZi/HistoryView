# 数据署名和来源

## 江山时序 Jiangshan Atlas

公开历史图册来自 [DeanChensj/jiangshan-map](https://github.com/DeanChensj/jiangshan-map)，固定提交 `b738851666b7b18a22c2737846c5d321ab6b18b7`。请注明“江山时序 Jiangshan Atlas”，并保留本目录的 `GPL-3.0.txt`。上游说明将政权轮廓追溯到 [aourednik/historical-basemaps](https://github.com/aourednik/historical-basemaps)，一级政区列为手绘内容。

HistoryView 只发布公开筛选版。公开版不含 CHGIS/Hartwell 郡州府层、DataV 现代省界、现代邻国面和古琴录音。历史边界是示意性近似，不能作为权威边界资料。

## OpenStreetMap

`layers/modern_settlements.geojson`、`layers/modern_provinces.geojson` 和 `layers/modern_province_labels.geojson` 是 OSM 衍生数据。署名为 © OpenStreetMap contributors，许可为 [ODbL 1.0](https://opendatacommons.org/licenses/odbl/1-0/)。版权说明见 [OpenStreetMap Copyright](https://www.openstreetmap.org/copyright)。

数据来自 2026-12-23 的 Overpass 提取结果，经过筛选、去重、标注转换和共用线简化。变更后的可机读数据库就是本目录中的三个 GeoJSON 文件。

## Natural Earth

`layers/world_countries.geojson` 使用 [Natural Earth 1:50m Land](https://github.com/nvkelso/natural-earth-vector)，按 [Natural Earth terms of use](https://www.naturalearthdata.com/about/terms-of-use/) 作为公共领域资料使用。

## 地形与水系

`assets/terrain_relief.webp` 和 `assets/terrain/` 来自江山时序发布的地形资源。上游说明将地形晕渲和瓦片按 GPL-3.0 提供，河流、湖泊和古水域按上游说明使用公共领域资料。

## HistoryView 补录

`data/history-modern-milestones.json` 含 2012 至 2026 年的 11 条现代事件补录，按 GPL-3.0 随 HistoryView 发布。每条记录保留其来源字段。

## 免责声明

数据是浏览和研究用途的示意资料。HistoryView 不保证历史边界、现代参照或事件记录完整、准确或适合任何法律、测绘、导航、规划、商业或公共安全用途。
