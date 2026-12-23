# HistoryView 历史舆图

Windows Qt Quick 独立应用。直接打开根目录的 `CMakeLists.txt` 或运行以下脚本。编译只使用本仓库的 `thirdparty/mapnative`、Qt 和编译工具，不需要 MapNative 源码、Vulkan SDK 或单独的 `.spv` 文件。

## 构建与运行

使用 Windows x64、Qt 6.11.1 MinGW 64 位套件（Quick、OpenGL、Network、Multimedia，测试需要 Test，朗读可选 TextToSpeech）、MinGW 13.1.0、CMake 3.25+ 和 Ninja。默认 Qt 在 `D:\Qt\6.11.1\mingw_64`，可通过 `QTDIR` 和 `MINGW_BIN` 指定其他安装位置。将 CMake 和自定义的 Ninja 路径加入 PATH。

```bat
scripts\build.cmd
scripts\history-view.cmd --year 1415
```

仓库自带公开图册 `data/atlas`，构建后启动会自动读取它。也可以用 `--history-data` 或 `MAPNATIVE_HISTORY_DATA` 指定其他目录。没有公开图册时应用才回退到虚构的「云屿列岛」。请先阅读[数据与授权说明](DATA-LICENSE.md)以及[公开图册说明](data/atlas/README.md)。

运行时默认 OpenGL，在命令提示符中先执行 `set MAPNATIVE_RENDER_BACKEND=vulkan` 可切换地图后端。

## 公开数据

数据已经随本仓库发布在 [`data/atlas`](data/atlas)，包括历史快照、历史内容、河湖、现代 OSM 城市与省界参照、全球陆地轮廓和地形资源。数据目录保留 `manifest.json`、`ATTRIBUTION.md`、`GPL-3.0.txt` 和 `SHA256SUMS`。

公开图册固定在江山时序提交 `b738851666b7b18a22c2737846c5d321ab6b18b7`。HistoryView 使用公开筛选版，排除了 CHGIS/Hartwell 郡州府层、DataV 现代省界、现代邻国面和音频。筛选可能让部分历史轮廓不完整，数据仍属于示意资料。详细许可和筛选范围见[数据与授权说明](DATA-LICENSE.md)。

现代事件补录位于 [`data/history-modern-milestones.json`](data/history-modern-milestones.json)，应用使用的现代城市、省名和省际线位于 `data/atlas/layers`。OSM 数据需要保留 © OpenStreetMap contributors 和 ODbL 1.0 署名。

## 研究版转换

有权本地使用相关资料时，可用受信任的江山时序源码生成单独的研究目录。转换会执行上游脚本，请先核对源码和许可范围。已验证版本为 `b738851666b7b18a22c2737846c5d321ab6b18b7`。

```bat
node scripts\convert-jiangshan.cjs --upstream history-data\upstream --with-terrain
scripts\history-view.cmd --year 250
```

研究版转换默认使用 `--historical-only`，输出目录应放在仓库外。研究版输入可能包含不能再分发的参考资料，不能覆盖仓库中的公开 `data/atlas`，也不能随应用商店包发布。现代事件补录可通过 `--modern-events` 指向本地文件生成研究版本。

## 图册格式和功能

`layers/modern_settlements.geojson` 是城市点集合，`layers/modern_provinces.geojson` 提供省际折线，`layers/modern_province_labels.geojson` 提供省名检索。进入现代年份时默认显示省界和省名，返回历史时期默认关闭。现代名称按现状提供参照，无法据此推断历年区划。

`assets/terrain_relief.webp` 使用 Web Mercator，范围为东经 59.92° 至 148.08°、北纬 10.4389° 至 57.0363°。有地形瓦片时切换到瓦片。地形与河湖可分别开关。`hydro_rivers.geojson` 和 `hydro_lakes.geojson` 支持按名称、英文名和拼音查找。

其余操作、键盘快捷键、测试命令和已知限制见[使用说明](src/README.md)。
