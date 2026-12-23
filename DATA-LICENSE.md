# 数据与授权说明

本项目的原创应用代码和 `examples/demo` 虚构示例按仓库的 [Apache License 2.0](LICENSE) 提供。第三方代码和二进制依赖沿用[各自的许可](thirdparty/mapnative/licenses/)，字体及其许可见[字体目录](src/fonts/README.md)。

## 仓库包含什么

`examples/demo` 只有手工绘制的虚构多边形和演示文字。构建时生成其余空图层，供离线启动和测试。示例中的地名、边界和事件没有历史或现实地理含义。

## 外部数据

- 历史快照、真实地名索引、现代行政区、世界轮廓、地形和录音均须另行取得。请将本地资料放在 `history-data/` 或仓库外。可选世界轮廓位于外部目录的 `layers/world_countries.geojson`，自备数据的署名可写入 `manifest.json` 的 `attribution` 字段。
- [CHGIS V6 官方条款](https://chgis.fas.harvard.edu/data/chgis/v6/) 限定学术研究用途并禁止再分发。不能依据本项目的许可证发布 CHGIS、Hartwell 或相关衍生边界。删除 `prefecture` 图层也不能证明其余几何独立于受限来源。
- 本地转换脚本仅供有权使用相应资料的研究者使用。请分别核实江山时序、DataV、地形、音频及其他来源的许可。署名和格式转换不会授予再分发权。
- 请勿将研究资料、导出结果或授权通信加入提交、附件、构建产物或公开下载。向 GitHub 发布数据、将数据放进移动应用、通过 TestFlight 或 App Store 分发是不同的使用范围，须逐项核实。

## 江山时序研究预览

[江山时序的来源说明](https://github.com/DeanChensj/jiangshan-map/blob/b738851666b7b18a22c2737846c5d321ab6b18b7/data/atlas/README.md)将政权轮廓归于 [historical-basemaps](https://github.com/aourednik/historical-basemaps)，将一级政区列为手绘，并注明缺少逐要素来源记录。郡州府中的 CHGIS V6 和 Hartwell 衍生数据另受原条款限制。上游打包脚本混合了不同来源，仓库的 GPL-3.0 标记不能覆盖所有输入。

默认的 `--historical-only` 限制导出的时期和图层，支持江山时序的河湖、古水域和地形。部分历史面与上游郡州府或现代省界存在相同边段，具体来源尚需复核。即便另行去除全部行政面，保留的城址、行迹、事件与文字仍需按各自许可审查。转换器随代码提供，生成的图册不随仓库或应用分发。

## 旧数据目录

默认构建不合并自编城址、史料示意、外部自然地理图层或现代资料。可通过 `--modern-events` 额外加载本地现代事件补录，结合上游事件生成编年。该选项不导入现代行政区，补录文件不随应用仓库提供。原始上游脚本和旧版 `history-data/converted` 仍可能含受限研究资料，请保持隔离。只有明确指定数据路径时才使用旧图册。
