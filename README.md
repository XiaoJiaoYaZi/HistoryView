# HistoryView 历史舆图

Windows Qt Quick 独立应用。直接打开根目录的 `CMakeLists.txt` 或运行以下脚本。编译只使用本仓库的 `thirdparty/mapnative`、Qt 和编译工具，不需要 MapNative 源码、Vulkan SDK 或单独的 `.spv` 文件。

## 构建与运行

使用 Windows x64、Qt 6.11.1 MinGW 64 位套件（Quick、OpenGL、Network、Multimedia，测试需要 Test，朗读可选 TextToSpeech）、MinGW 13.1.0、CMake 3.25+ 和 Ninja。默认 Qt 在 `D:\Qt\6.11.1\mingw_64`，可通过 `QTDIR` 和 `MINGW_BIN` 指定其他安装位置。将 CMake 和自定义的 Ninja 路径加入 PATH。

```bat
scripts\build.cmd
scripts\history-view.cmd --year 1415
```

本地启动优先使用 `history-data/historical`，其次查找相邻的 `HistoryView-DataBuilder/jiangshan/preview`。两者都没有时打开虚构的「云屿列岛」。旧版 `history-data/converted` 可能含受限图层，启动时不再自动读取。真实图册和音频均未随仓库或安装包发布。请先阅读[数据与授权说明](DATA-LICENSE.md)。

指定其他数据可用 `--history-data` 或 `MAPNATIVE_HISTORY_DATA`。转换步骤、字体、快捷操作和参数见[使用说明](src/README.md)。运行时默认 OpenGL，在命令提示符中先执行 `set MAPNATIVE_RENDER_BACKEND=vulkan` 可切换地图后端。

## 历史分期预览

有权本地使用相关资料时，可用受信任的江山时序源码生成单独的研究目录。转换会执行上游脚本，请先核对源码和许可范围。已验证版本为 `b738851666b7b18a22c2737846c5d321ab6b18b7`。

```bat
node scripts\convert-jiangshan.cjs --upstream history-data\upstream --with-terrain
scripts\history-view.cmd --year 250
```

转换默认使用 `--historical-only`，校验公元前 403 年至 1948 年的 17 个时期、230 幅快照及其连续性。保留政权、一级政区、城址、人物、事件、交通与水系。排除郡州府层、现代省界、现代邻国面、现代事件扩展和录音。`--with-terrain` 读取上游地形图与可用的分级瓦片。输出目录必须尚不存在。转换结果只供本地研究。设置 `HISTORYVIEW_JIANGSHAN_SOURCE` 为可信源码的绝对路径后，可用 `node --test scripts/history-conversion-test.cjs` 检查转换结果。

如需恢复现代编年，在上面的转换命令后加 `--modern-events ..\HistoryView-DataBuilder\history-modern-milestones.json`。相邻的本地构建器 `build_jiangshan.py` 已默认传入该参数。1949—2010 年的 12 条事件取自江山时序，2012—2026 年的 11 条事件取自单独保存的补录文件。现代阶段使用空的行政区快照，保留事件定位、水系和可选地形。与 `--extended-research` 互斥。可用 `scripts\history-view.cmd --year 2026` 打开最后一年。

## 无疆界图册

外部图册还可单独提供现代参照。`layers/modern_settlements.geojson` 是可选的城市点集合，使用 `dynasty: "prc"`、`modernReference: true`、`modern`、`ancient`、`label` 和 `capital` 等属性。`layers/modern_provinces.geojson` 可提供省际折线，`layers/modern_province_labels.geojson` 的 `modernProvince: true` 点支持省名检索。进入现代默认显示省界和省名，返回历史时期默认关闭。手动设置会在同一时期内保留。现代名称按现状提供参照，无法据此推断历年区划。

使用 OpenStreetMap 数据的图册需要在 `manifest.json` 的 `attribution` 保留 © OpenStreetMap contributors 和 ODbL 1.0。点击地图署名可打开[版权说明](https://www.openstreetmap.org/copyright)。按 [ODbL 1.0](https://opendatacommons.org/licenses/odbl/1-0/) 独立管理这些数据，公开使用前核对衍生数据库提供方式和其他图层的再分发条件。应用仓库不含这些数据。

外部图册可在 `manifest.json` 设置 `"historicalBoundaries": false`，同时为分期提供带 `bbox` 的空快照。图例用这个范围返回全图，图层面板隐去疆域、政区和邻国等选项。无行政边界的江山时序图册使用这种格式。解压数据包后用 `--history-data` 指向其中的 `converted` 目录。

`assets/terrain_relief.webp` 使用 Web Mercator，范围为东经 59.92° 至 148.08°、北纬 10.4389° 至 57.0363°。单图在放大后继续显示，有地形瓦片时切换到瓦片。地形与河湖可分别开关。`hydro_rivers.geojson` 和 `hydro_lakes.geojson` 支持按名称、英文名和拼音查找。未标时段的水系定位时保留当前年份，设有 `appear` 的记录跳到选录起年。地名可以通过 `historyCitation` 显示资料名称。

### 按年份标记城址隶属

外部图册可用 `manifest.json` 的 `seatColors` 对象把政权名映射到颜色，例如 `{"青岛邦":"#226699"}`。`layers/settlements.geojson` 中的 `affiliation` 指向该名称。彩色外圈随城址图层和年份切换。点击图例可以缩放到该组城址。圆圈大小仅区分都城和普通点位，不表示辖境。

`adminPath` 用 ` · ` 分隔政权、州、郡、县等已知层级，支持连写或分层搜索。`adminEvidence`、`adminNote` 和 `role` 显示在详情里。离线地图的 `label` 使用纯汉字。某一年有单独考证时，按 `appear`（含）与 `vanish`（不含）分割原记录，只给对应时段设置隶属信息。各段保留同一浏览分期内原记录的 `recordStart` 和 `recordEnd`（两端均含），便于按地名搜索时优先选择当前年份。

有 `adminPath` 的点位还可按 `role` 和 `affiliation` 搜索。例如可把一组待考的记录设为独立的灰色图例项，并在 `adminNote` 说明原因。

### 按年份显示史料示意

可选文件 `layers/evidence.geojson` 是 GeoJSON FeatureCollection。用 `Polygon` 表示半透明推定范围，用 `LineString` 表示参照线。两者都用虚线绘制轮廓或线段。每条记录在 `properties` 设置 `layer` 为 `evidence`，用 `appear`（含）和 `vanish`（不含）限定年份，用 `tint` 指定颜色。示意层独立于行政快照，可与 `historicalBoundaries` 为 `false` 的图册一起使用。

`title` 与 `kind` 用于图例或详情，`detail` 写史实依据，`limits` 写推定限制，`source` 标记出处。前四项可提供带 `_en` 后缀的英文版本。搜索匹配标题、类别及 `aliases`。当年有记录时，图层面板可关闭“史料示意”。从图例或搜索打开条目会重新显示图层并定位。

城址和战役优先于示意面响应点击。借河道标出协议所涉河流时，用 `kindCode` 为 `agreement` 的线段。它与河流重叠时优先响应，选中后保留原色虚线。示意面不用于判定政区归属。

## 战役与人物行迹

战役可用 `relatedSeatId` 指定城址的正整数 `seatId`，用 `relatedSeatYear` 指定打开该城址的年份。客户端只在目标年份找到唯一匹配时提供城址按钮。指定年份的城址详情会列出对应的战事，点击即可切换到战役发生年。城址和战役可以共用坐标，关联只依据显式编号与年份。

外部图册可在 `layers/milestones.geojson` 添加 `Point`，设置 `layer` 为 `battle`，`dynasty` 对应分期键，`year` 为事件年份。地图只在该年标点，右侧大事列表保留整个分期的条目。搜索或点击同年不同战役时，各自显示对应的地点、解说和出处。可用 `headline`、`site`、`detail` 和对应的 `_en` 字段提供中英文内容。`label` 为离线汉字标注，`aliases` 是别名字符串，`pinyinKeys` 是拼音数组，`source` 是出处文字。

在战役的 `journeys` 数组中列出行迹键。每个键对应 `content/person_profiles.json` 的 `journeyKey` 和 `content/historical_journeys.json` 的 `key`。行迹的 `stops` 按访问顺序排列，每站给出 `year`、`coord`（经度、纬度）、`ancientZh`、`titleZh` 和 `descZh`，可另填 `ancientEn`、`titleEn` 和 `descEn`。

从列表或详情进入人物行迹后，可逐站浏览、自动巡礼或添加对比人物。当前站带深色外圈，金色圆点表示共同地点。两站都有古名时按古名匹配，缺少古名时才按坐标近似匹配。单年行迹随年份切换退出。对比栏中的末站仅表示该行迹最后一条记录。命令行可用 `--person <行迹键> --person-step 1 --compare-person <另一行迹键>`。仓库的自动测试仅使用虚构战役和人物。

## 历史交通图层

使用外部图册时，可在图层面板切换“历史交通”，从图例选择当年的路线组。点击地图上的线路或短标签可查看整条路线，搜索支持中英文标题、拼音索引、别名和途经地。选中当前时段的路线会保留年份，其他结果跳至选录起年。

`layers/corridors.geojson` 使用 GeoJSON `LineString`。每条记录提供 `layer`（`corridor`）、唯一 `key`、`kind`、`title`、`summary` 和包含首尾的整数年份 `from`、`to`。公元前年份为负值，跳过零年。可选 `title_en`、`summary_en`、`via`、`aliases`、`label` 和 `content/name_pinyin.json` 中以标题为键的拼音。离线地图只为纯汉字短标签生成标注，取线路中间的一个折点放置。`kind` 可用 `canal`、`wall`、`sea` 或 `road`。陆路按 `key` 区分以 `silk` 开头的丝路、`zhidao` 和其他古驿道。

## 验证与打包

默认测试用虚构样例验证时间轴交互与跨时期渲染。在 CMake 配置前运行 `npm ci` 安装 `pngjs`，可增加 OpenGL 与 Vulkan 截图对比。仅编译应用可加 `-DBUILD_TESTING=OFF`。

如需运行依赖特定研究资料的控制器和界面回归，配置时传 `scripts\build.cmd -DHISTORY_DATA_DIR=路径`，或使用默认的 `history-data/converted`。这些测试依赖完整的研究版本，含拼音和现代事件扩展。测试目录不会加入安装包。

```bat
npm ci
scripts\build.cmd -DBUILD_TESTING=ON
scripts\test.cmd
powershell -ExecutionPolicy Bypass -File scripts\package-history.ps1
```

安装目录为 `build-qt6/history-install`，包含 Qt 运行库、插件、地图 DLL、九款字体和随附声明。运行 `bin/mapnative-history.exe` 默认也可以体验虚构示例。安装包仅供本地验证，对外发行前需复核第三方组件、地图和数据授权。

## 更新地图依赖

`thirdparty/mapnative` 是 Windows x64 Release 二进制包。`libmapnative-quick.a` 包含 `MapItem` 和桌面缓存设置，`libqmapnative.dll.a` 是 `libqmapnative.dll` 的导入库，`shaderc_shared.dll` 供 Vulkan 进程内编译着色器。`cmake` 目录导出 `MapNative::mapnative-quick` 和 `MapNative::qmapnative`，并检查 Qt 与编译器版本。相关许可见 [MapNative 及其依赖](thirdparty/mapnative/licenses/) 和[字体说明](src/fonts/README.md)。

仅在升级库时，进入单独的 MapNative 仓库，在已配置 Qt 6、Quick、OpenGL 和 Vulkan 的 Release 构建目录中执行以下命令。将安装前缀改为实际的 HistoryView 路径。更新后重新构建并运行测试，将库、头文件、CMake 和许可一起提交。

```powershell
cmake --build build-qt6 --target mapnative-quick --parallel 4
cmake --install build-qt6 --component MapNativeQuick --prefix E:/HistoryView/thirdparty/mapnative
```
