import QtQuick
import QtQuick.Window
import MapNative 1.0

Window {
    id: window
    readonly property bool ios: Qt.platform.os === "ios"
    width: ios ? Screen.width : 1280
    height: ios ? Screen.height : 800
    visible: true
    title: window.tr("历史舆图", "Historical Atlas") + " · " + atlas.dynastyTitle + " · " + atlas.yearLabel
    color: ios ? "transparent" : "#d8c8a7"

    readonly property string uiFont: atlas.uiFont || (ios || Qt.platform.os === "osx" ? "PingFang SC" : "Microsoft YaHei")
    readonly property bool styledChinese: atlas.uiFont !== "" && atlas.locale !== "en" && atlas.fontMode !== "modern"
    readonly property string headlineFont: styledChinese ? atlas.titleFont : uiFont
    readonly property string detailFont: styledChinese ? atlas.detailFont : uiFont
    readonly property bool adaptive: ios || width < 1200 || height < 740
    readonly property bool shortScreen: height < 540
    readonly property real safeLeft: ios ? map.safeInsets.left : 0
    readonly property real safeRight: ios ? map.safeInsets.right : 0
    readonly property real safeTop: ios ? map.safeInsets.top : 0
    readonly property real safeBottom: ios ? map.safeInsets.bottom : 0
    readonly property real safeWidth: width - safeLeft - safeRight
    readonly property bool narrow: safeWidth < 500
    readonly property int bodySize: atlas.bodySize
    function px(base) {
        return Math.max(adaptive ? 12 : 11, Math.round(base * bodySize / 14));
    }
    Timer {
        id: viewportTimer
        interval: 80
        onTriggered: {
            if (!map.loaded) return;
            atlas.setViewportSize(window.width, window.height);
            if (atlas.personActive) window.fitJourney();
        }
    }
    readonly property real panelTop: safeTop + (narrow ? 90 : 50)
    readonly property real room: Math.max(96, timeline.y - panelTop - 8)
    property string sheet: ""
    property bool eventsCollapsed: false
    readonly property bool bottomDock: safeWidth < 540 && height > width
    readonly property bool canRead: !atlas.personActive && !atlas.quizActive && !atlas.topicActive
                                     && !layerPanelOpen && !quizMenuOpen && !topicListOpen && sheet === ""
    readonly property bool showEvents: canRead && !eventsCollapsed && !atlas.territoryOnly
                                       && !atlas.placeTraceActive && !hasSelection && atlas.chronicleEvents.length > 0
    readonly property bool dockOpen: showEvents || (canRead && (atlas.placeTraceActive || hasSelection))
    readonly property real leftCardWidth: (dockOpen || atlas.personActive) && !adaptive ? Math.min(380, Math.floor(width * 0.245)) : 470
    function toggleEvents() {
        const opening = !showEvents;
        dismissMenus();
        if (opening) {
            atlas.closePlaceTrace();
            atlas.clearSelection();
            if (atlas.personActive) atlas.closePerson();
            if (atlas.topicActive) atlas.closeTopic();
            if (atlas.quizActive) atlas.closeQuiz();
            if (atlas.territoryOnly) atlas.setLayerGroupVisible("milestones", true);
        }
        eventsCollapsed = !opening;
    }
    readonly property bool tools: sheet === "tools"
    readonly property bool reading: adaptive && (sheet !== "" || searchResults.length > 0
        || layerPanelOpen || quizMenuOpen || topicListOpen || atlas.placeTraceActive || hasSelection)
    function dismissMenus() {
        sheet = "";
        layerPanelOpen = quizMenuOpen = topicListOpen = false;
        if (window.ios) Qt.inputMethod.reset();
        searchInput.focus = false;
        searchInput.text = "";
        Qt.inputMethod.hide();
    }
    onAdaptiveChanged: sheet = ""
    onLayerPanelOpenChanged: if (layerPanelOpen && adaptive) sheet = ""
    AtlasTabs {
        id: tabs
        objectName: "atlasTabs"
        textSize: window.bodySize
        z: 45
        visible: window.adaptive
        anchors.top: parent.top
        anchors.topMargin: window.safeTop + (window.narrow ? 48 : 7)
        anchors.right: parent.right
        anchors.rightMargin: window.safeRight + (window.narrow ? (window.safeWidth - width) / 2 : 10)
        selected: window.showEvents ? "events" : window.sheet
        family: window.uiFont
        labels: [ {key: "era", title: window.tr("朝代", "Era")},
                  {key: "legend", title: window.tr("图例", "Key")},
                  {key: "events", title: window.tr("重大事件", "Events")},
                  {key: "tools", title: window.tr("工具", "Tools")} ]
        onChoose: key => {
            if (key === "events") {
                if (atlas.chronicleEvents.length === 0) {
                    window.shareNotice = window.tr("当前时期暂无重大事件", "No events in this period");
                    shareNoticeTimer.restart();
                } else window.toggleEvents();
                return;
            }
            const next = window.sheet === key ? "" : key;
            window.dismissMenus();
            window.sheet = next;
        }
    }
    property string mapError: ""
    property bool mapReady: false
    property bool layerPanelOpen: false
    property bool quizMenuOpen: false
    property bool topicListOpen: false
    property string shareNotice: ""
    property bool posterPreview: false
    property var posterTargetUrl: ""
    property real hoverX: 0
    property real hoverY: 0
    property var searchResults: []
    property bool musicPlaying: false
    property int musicTrackIndex: 0
    property int mapRevision: 0
    property real milestoneTagOpacity: 1
    property bool milestoneSwitching: false
    property int pendingMilestoneIndex: -1
    property bool wasModernYear: false
    property bool modernCameraPending: false
    property bool placeTraceEventsOnly: false
    property string lastPlaceTraceKey: ""
    readonly property var musicTracks: Array.from(atlas.guqinTracks || [])
    readonly property var currentMusicTrack: musicTracks.length > 0
                                               ? musicTracks[musicTrackIndex % musicTracks.length]
                                               : null
    readonly property bool musicReady: atlas.guqinAvailable && currentMusicTrack !== null
                                       && (currentMusicTrack.url || "").length > 0
    readonly property var milestonePixel: {
        window.mapRevision;
        if (!map.loaded || atlas.activeMilestoneIndex < 0 || !atlas.activeMilestone.coord
            || atlas.activeMilestone.coord.length !== 2)
            return [];
        return map.visiblePixelForCoordinate(atlas.activeMilestone.coord[1],
                                             atlas.activeMilestone.coord[0]);
    }
    readonly property bool milestoneVisible: window.milestonePixel.length === 2
                                              && !atlas.territoryOnly
                                              && !atlas.personActive
                                              && !atlas.quizActive
                                              && !atlas.topicActive
    readonly property bool hasSelection: atlas.selection.title !== undefined
                                         && atlas.selection.title.length > 0
    readonly property bool hasHover: atlas.hoverInfo.title !== undefined
                                     && atlas.hoverInfo.title.length > 0
    readonly property var queryLayers: [
        "history-evidence-fill", "history-evidence-line",
        "history-polity-fill", "history-polity-border", "history-region-border",
        "history-prefecture-fill", "history-prefecture-border",
        "history-settlements", "history-capitals", "history-passes", "history-milestones", "history-milestone-labels",
        "history-corridors", "history-corridor-labels", "history-hydro-lakes", "history-hydro-rivers",
        "history-modern-provinces", "history-modern-province-label", "history-settlement-labels", "history-capital-labels"
    ].concat(atlas.affiliationLayers())

    function openSearchResult(result) {
        if (result.topicSlug !== undefined && result.topicSlug.length > 0) {
            atlas.openTopic(result.topicSlug);
        } else if (result.personKey !== undefined && result.personKey.length > 0) {
            if (atlas.compareAdding)
                atlas.addComparePerson(result.personKey);
            else
                atlas.openPerson(result.personKey);
        } else if (result.mapGroup !== undefined) {
            window.locateResult(result);
        } else {
            atlas.setYear(result.year);
            if ((result.kind === "事件" || result.kindEn === "Event")
                && atlas.activeMilestone.coord !== undefined
                && atlas.activeMilestone.coord.length === 2) {
                // A search flight takes precedence over the overview queued by the year change.
                modernFocusTimer.stop();
                window.modernCameraPending = false;
                window.eventsCollapsed = false;
                atlas.closePlaceTrace();
                atlas.clearSelection();
                map.flyTo(atlas.activeMilestone.coord[1],
                          atlas.activeMilestone.coord[0],
                          Math.max(map.zoom, 3.4), 1300);
            }
        }
    }

    function openSketch(result) {
        dismissMenus();
        locateResult(result);
    }

    function locateResult(result) {
        if (!atlas.openMapResult(result)) return;
        // Opening a result changes the map viewport when the reading dock appears.
        Qt.callLater(function() {
            const bounds = atlas.selectionBounds;
            if (bounds.west === undefined) return;
            if (result.mapGroup !== "river" && result.mapGroup !== "lake" && result.mapGroup !== "corridor" && result.mapGroup !== "evidence") {
                legendPanel.fly(bounds);
                return;
            }
            window.flyToLine(bounds);
        });
    }

    function fitJourney() {
        const bounds = atlas.personBounds;
        if (!atlas.personActive || !map.loaded || bounds.west === undefined) return;
        if (bounds.west === bounds.east && bounds.south === bounds.north) {
            legendPanel.fly(bounds);
            return;
        }
        const left = window.adaptive ? 16 : Math.min(map.width * 0.34, titleCard.x + titleCard.width + 52);
        const right = Math.min(map.width * 0.33, personPanel.width + 44);
        // The camera recenters after fitting. Reserve room for the timeline on both sides.
        const vertical = Math.min(map.height * 0.34, Math.max(window.panelTop + 38, map.height - timeline.y + 44));
        map.flyToBounds(bounds.west, bounds.south, bounds.east, bounds.north, 800,
                        left, vertical, right, vertical);
    }

    function flyToLine(bounds) {
        const left = window.adaptive ? 20 : Math.min(map.width * 0.42,
                        Math.max(titleCard.x + titleCard.width, legendPanel.x + legendPanel.width) + 20);
        map.flyToBounds(bounds.west, bounds.south, bounds.east, bounds.north, 900,
                        left, window.panelTop + 18, 32, Math.max(0, map.height - timeline.y) + 32);
    }

    function tr(zh, en) {
        return atlas.locale === "en" ? en : zh;
    }

    function choose(zh, en) {
        return atlas.locale === "en" && en && en.length > 0 ? en : zh;
    }

    function applyPendingMilestone() {
        const index = window.pendingMilestoneIndex;
        if (index < 0 || index >= atlas.chronicleEvents.length) {
            window.finishMilestoneSwitch();
            return;
        }
        atlas.openMilestone(index);
    }

    function finishMilestoneFadeOut() {
        window.milestoneTagOpacity = 0;
        window.applyPendingMilestone();
    }

    function finishMilestoneSwitch() {
        window.milestoneSwitching = false;
        window.pendingMilestoneIndex = -1;
    }

    function revealMilestoneTag() {
        if (!window.milestoneSwitching) return;
        if (!window.milestoneVisible) {
            window.milestoneTagOpacity = 1;
            window.finishMilestoneSwitch();
            return;
        }
        window.milestoneTagOpacity = 0;
        milestoneFadeIn.restart();
    }

    function selectChronicleEvent(index) {
        if (index < 0 || index >= atlas.chronicleEvents.length) return;
        window.eventsCollapsed = false;
        milestoneFadeOut.stop();
        milestoneFadeIn.stop();
        milestoneRevealTimer.stop();
        modernFocusTimer.stop();
        window.pendingMilestoneIndex = index;
        window.milestoneSwitching = true;

        // Begin the flight while the old marker fades and the next snapshot loads.
        const target = atlas.chronicleEvents[index];
        const coord = target ? target.coord : undefined;
        if (coord !== undefined && coord.length === 2)
            map.flyTo(coord[1], coord[0], Math.max(map.zoom, 3.4), 1300);
        milestoneRevealTimer.restart();

        if (window.milestoneVisible && window.milestoneTagOpacity > 0.01) {
            atlas.prepareMilestone(index);
            milestoneFadeOut.restart();
        } else {
            window.milestoneTagOpacity = 0;
            window.applyPendingMilestone();
        }
    }

    function focusModernChina() {
        // Allow space for southern labels above the timeline in globe projection.
        map.flyToBounds(73.5, 5, 135.5, 52, 500, window.safeLeft + (window.adaptive ? 12 : 85), window.panelTop,
                        window.safeRight + 12, Math.max(0, map.height - timeline.y) + 6);
    }

    onMilestoneVisibleChanged: {
        if (!window.milestoneSwitching)
            window.milestoneTagOpacity = window.milestoneVisible ? 1 : 0;
    }

    function eventYearText(year) {
        if (atlas.locale === "en")
            return year < 0 ? (-year) + " BCE" : year + " CE";
        return year < 0 ? "前" + (-year) + "年" : year + "年";
    }

    function traceVisibleRows(rows) {
        if (!window.placeTraceEventsOnly) return rows || [];
        return (rows || []).filter(function(row) {
            return (row.events && row.events.length > 0) || (row.capitalLabel || "").length > 0;
        });
    }

    function scrollToCurrentTraceRow() {
        if (!traceFlick || !traceRows) return;
        for (let i = 0; i < traceRows.children.length; ++i) {
            const row = traceRows.children[i];
            if (row.currentRow === true) {
                const alreadyVisible = row.y >= traceFlick.contentY + 8
                                       && row.y + row.height <= traceFlick.contentY + traceFlick.height - 8;
                if (alreadyVisible)
                    break;
                if (row.y + Math.min(row.height, 84) <= traceFlick.height)
                    traceFlick.contentY = 0;
                else
                    traceFlick.contentY = Math.max(0, row.y - traceFlick.height * 0.35);
                break;
            }
        }
    }

    function activateTraceEvent(event) {
        atlas.setYear(event.year);
        if (event.milestone === true) {
            Qt.callLater(function() {
                const events = atlas.chronicleEvents || [];
                for (let i = 0; i < events.length; ++i) {
                    if (events[i].year !== event.year)
                        continue;
                    const headline = String(window.choose(events[i].headline || "",
                                                          events[i].headlineEn
                                                          || events[i].headline || ""));
                    const wanted = String(event.text || "");
                    if (headline.length > 0 && (headline === wanted
                                                || headline.indexOf(wanted) >= 0
                                                || wanted.indexOf(headline) >= 0)) {
                        atlas.openMilestone(i);
                        break;
                    }
                }
            });
        }
    }

    function playCurrentMusicTrack() {
        if (!window.musicReady) return;
        musicPlayer.source = window.currentMusicTrack.url;
        window.musicPlaying = true;
        musicPlayer.play();
    }

    function toggleMusic() {
        if (!window.musicReady) return;
        if (window.musicPlaying) {
            musicPlayer.stop();
            window.musicPlaying = false;
        } else {
            window.playCurrentMusicTrack();
        }
    }

    function nextMusicTrack() {
        if (window.musicTracks.length === 0) return;
        window.musicTrackIndex = (window.musicTrackIndex + 1) % window.musicTracks.length;
        if (window.musicPlaying) window.playCurrentMusicTrack();
    }

    function exportPoster() {
        const url = atlas.nextPosterFileUrl();
        if (!url || url.toString().length === 0) {
            window.shareNotice = "海报导出失败";
            shareNoticeTimer.restart();
            return;
        }
        window.posterTargetUrl = url;
        if (atlas.quizFinished) {
            window.posterPreview = true;
            posterGrabTimer.restart();
            return;
        }
        window.contentItem.grabToImage(window.savePosterResult);
    }

    function savePosterResult(result) {
        window.posterPreview = false;
        if (result && result.saveToFile(window.posterTargetUrl)) {
            const name = atlas.lastPosterPath.split(/[\\/]/).pop();
            window.shareNotice = "海报已导出：" + name;
            shareNoticeTimer.restart();
        } else {
            window.shareNotice = "海报导出失败";
            shareNoticeTimer.restart();
        }
    }

    function localDateString() {
        const d = new Date();
        const pad = function(value) { return value < 10 ? "0" + value : "" + value; };
        return d.getFullYear() + "-" + pad(d.getMonth() + 1) + "-" + pad(d.getDate());
    }

    AtlasMusic {
        id: musicPlayer
        onFinished: if (window.musicPlaying) window.nextMusicTrack()
        onFailed: (errorString) => {
            if (errorString.length === 0) return;
            window.musicPlaying = false;
            window.shareNotice = window.tr("雅乐播放失败：", "Guqin playback failed: ") + errorString;
            shareNoticeTimer.restart();
        }
    }

    Connections {
        target: atlas
        function onLayerTextSizeChanged(id, size) {
            // The iOS native view applies the same signal through its Metal bridge.
            if (!window.ios && !map.setLayerLayoutProperty(id, "text-size", size))
                console.warn("Could not apply label size", id)
        }
        function onLayerFontChanged(id, families) {
            if (!map.setLayerLayoutProperty(id, "text-font", families))
                console.warn("Could not apply local label font", id)
        }
    }

    // On iOS the Metal surface sits below a transparent Qt window.
    Rectangle {
        visible: window.ios && window.dockOpen
        x: window.bottomDock ? 0 : map.width
        y: window.bottomDock ? map.height : 0
        width: window.width - x
        height: window.height - y
        color: "#d8c8a7"
    }

    MapItem {
        id: map
        objectName: "mapSlot"
        // Keep the origin at (0, 0) for picking and native gesture coordinates.
        width: window.dockOpen && !window.bottomDock ? Math.max(1, Math.floor((readingDock.x - 8) * window.devicePixelRatio) / window.devicePixelRatio) : window.width
        height: window.dockOpen && window.bottomDock ? Math.max(1, readingDock.y - 8) : window.height
        clip: true
        focus: true
        styleJson: atlas.styleJson
        consumeDoubleClick: true

        onLoadedChanged: {
            if (map.loaded) {
                window.mapReady = true;
                viewportTimer.restart();
            }
        }
        onMapLoadingFailed: (failure, message) => {
            window.mapReady = false;
            window.mapError = message;
        }
        onMapClicked: (x, y) => {
            if (window.adaptive && (window.sheet || window.layerPanelOpen || window.quizMenuOpen
                || window.topicListOpen || searchInput.activeFocus)) {
                window.dismissMenus();
                return;
            }
            if (!map.loaded)
                return;
            if (atlas.quizActive) {
                if (atlas.quizMode === "locate" && !atlas.quizAnswered) {
                    const coordinate = map.coordinateForPixel(x, y);
                    if (coordinate.length === 2)
                        atlas.submitQuizGuess(coordinate[0], coordinate[1]);
                }
                return;
            }
            atlas.selectFeatures(map.queryRenderedFeatures(x, y, window.queryLayers));
        }
        onMapHovered: (x, y) => {
            if (!map.loaded)
                return;
            window.hoverX = x;
            window.hoverY = y;
            hoverQueryTimer.restart();
        }
        onMapHoverLeft: {
            hoverQueryTimer.stop();
            atlas.clearHover();
        }
        onMapDoubleClicked: (x, y) => {
            if (!map.loaded)
                return;
            const hits = map.queryRenderedFeatures(x, y,
                                                   ["history-settlements", "history-capitals", "history-passes"].concat(atlas.affiliationLayers()));
            if (hits.length > 0) {
                atlas.selectFeatures(hits);
                atlas.openPlaceTraceFromSelection();
            } else {
                const coordinate = map.coordinateForPixel(x, y);
                if (coordinate.length === 2) {
                    atlas.openNearestPlace(coordinate[0], coordinate[1]);
                    atlas.openPlaceTraceFromSelection();
                }
            }
        }
    }

    Timer {
        id: hoverQueryTimer
        interval: 60
        repeat: false
        onTriggered: {
            if (map.loaded)
                atlas.hoverFeatures(map.queryRenderedFeatures(window.hoverX, window.hoverY,
                                                              window.queryLayers));
        }
    }

    Timer {
        id: shareNoticeTimer
        interval: 1800
        repeat: false
        onTriggered: window.shareNotice = ""
    }

    Timer {
        id: posterGrabTimer
        interval: 80
        repeat: false
        onTriggered: posterCard.grabToImage(window.savePosterResult)
    }

    // Search entry. The backend currently searches periods, events, ancient
    // settlements, passes and the polities/regions of the current snapshot.
    Rectangle {
        id: searchBox
        objectName: "searchBox"
        z: window.adaptive ? 44 : 11
        x: window.safeLeft + (window.adaptive && !window.narrow ? 10 : (window.safeWidth - width) / 2)
        anchors.top: parent.top
        anchors.topMargin: window.adaptive ? window.safeTop + 8 : 18
        width: Math.min(300, window.adaptive && !window.narrow ? window.safeWidth - tabs.width - 28 : window.safeWidth - 24)
        height: 34
        radius: 17
        color: "#f7eed9"
        border.width: 1
        border.color: "#b59a70"

        MouseArea {
            anchors.fill: parent
            z: -1
            hoverEnabled: true
            acceptedButtons: Qt.AllButtons
            onWheel: (wheel) => { wheel.accepted = true }
        }

        TextInput {
            id: searchInput
            objectName: "searchInput"
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            anchors.leftMargin: 14
            anchors.rightMargin: 14
            verticalAlignment: TextInput.AlignVCenter
            color: "#3d2a1a"
            font.family: window.uiFont
            font.pixelSize: window.bodySize
            selectByMouse: true
            clip: true
            onActiveFocusChanged: if (activeFocus && window.adaptive) window.sheet = ""
            // iOS Pinyin keeps the syllables in preedit until a candidate is selected.
            readonly property string query: window.ios && inputMethodComposing
                                            ? displayText.replace(/[\s'’]+/g, "") : text
            onQueryChanged: {
                const results = atlas.search(query);
                window.searchResults = Array.from(results || []);
            }
            onAccepted: {
                if (window.searchResults.length === 0) return;
                window.openSearchResult(window.searchResults[0]);
                focus = false;
                text = "";
            }
        }

        Text {
            anchors.left: searchInput.left
            anchors.right: searchInput.right
            elide: Text.ElideRight
            anchors.verticalCenter: parent.verticalCenter
            visible: searchInput.query.length === 0
            text: window.tr("搜索人物、战役、地名、交通与时期",
                                "Search people, battles, places or routes")
            color: "#9a8365"
            font.family: window.uiFont
            font.pixelSize: window.bodySize
        }
    }

    Rectangle {
        id: searchPanel
        objectName: "searchPanel"
        z: window.adaptive ? 46 : 12
        visible: window.searchResults.length > 0
        anchors.top: searchBox.bottom
        anchors.topMargin: 6
        anchors.horizontalCenter: searchBox.horizontalCenter
        width: searchBox.width
        height: Math.min(resultsColumn.implicitHeight + 12, 280, Math.max(0, timeline.y - y - 6))
        radius: 8
        color: "#f2e8d2"
        border.width: 1
        border.color: "#b59a70"

        MouseArea {
            anchors.fill: parent
            z: -1
            hoverEnabled: true
            acceptedButtons: Qt.AllButtons
            onWheel: (wheel) => { wheel.accepted = true }
        }

        Flickable {
            id: resultsFlick
            anchors.fill: parent
            anchors.margins: 6
            contentHeight: resultsColumn.implicitHeight
            clip: true
            boundsBehavior: Flickable.StopAtBounds

            Column {
                id: resultsColumn
                width: resultsFlick.width
                spacing: 2

                Repeater {
                    model: window.searchResults

                    delegate: Rectangle {
                        objectName: "searchResultItem"
                        width: resultsColumn.width
                        height: resultText.implicitHeight + 10
                        radius: 5
                        color: resultArea.containsMouse ? "#e6d8ba" : "transparent"

                        Text {
                            id: resultText
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.verticalCenter: parent.verticalCenter
                            anchors.leftMargin: 4
                            anchors.rightMargin: 4
                            text: (modelData.kind
                                   ? window.tr(modelData.kind, modelData.kindEn || modelData.kind) + " · "
                                   : "")
                                  + modelData.label
                                  + (modelData.subtitle ? "  " + modelData.subtitle : "")
                            color: "#3d2a1a"
                            font.family: window.uiFont
                            font.pixelSize: window.bodySize
                            wrapMode: Text.WordWrap
                        }
                        MouseArea {
                            id: resultArea
                            anchors.fill: parent
                            hoverEnabled: true
                            onClicked: {
                                window.openSearchResult(modelData);
                                if (window.ios) Qt.inputMethod.hide();
                                if (window.ios) Qt.inputMethod.reset();
                                searchInput.focus = false;
                                searchInput.text = "";
                            }
                        }
                    }
                }
            }
        }
    }

    // M0 title / provenance card. The entrance transition is intentionally
    // implemented in QML: later panels and cards use the same animation path.
    Rectangle {
        id: titleCard
        objectName: "titleCard"
        visible: !window.adaptive || window.sheet === "era"
        z: window.adaptive ? 36 : 0
        anchors.left: parent.left
        anchors.top: parent.top
        anchors.leftMargin: window.safeLeft + 18
        anchors.topMargin: window.adaptive ? window.panelTop : 18
        width: window.adaptive ? Math.min(470, window.safeWidth - 36) : Math.min(window.leftCardWidth, Math.max(220, searchBox.x - 28))
        height: Math.min(titleColumn.implicitHeight + 32, window.adaptive ? window.room
                          : Math.max(100, legendPanel.y - y - 8))
        radius: 10
        color: "#f2e8d2"
        border.width: 1
        border.color: "#b59a70"
        opacity: 0
        scale: 0.96
        transformOrigin: Item.TopLeft

        MouseArea {
            anchors.fill: parent
            z: -1
            hoverEnabled: true
            acceptedButtons: Qt.AllButtons
            onWheel: (wheel) => { wheel.accepted = true }
        }

        PanelScroll {
            extent: titleColumn.implicitHeight + 32
        Column {
            id: titleColumn
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.margins: 16
            spacing: 5

            Text {
                width: parent.width
                wrapMode: Text.WordWrap
                text: window.tr("HistoryView · 历史舆图", "HistoryView · Historical Atlas")
                color: "#7a5632"
                font.family: window.uiFont
                font.pixelSize: window.bodySize
                font.letterSpacing: 1.2
            }
            Text {
                objectName: "dynastyTitle"
                width: parent.width
                text: atlas.dynastyTitle
                color: "#2f1d0f"
                font.family: window.headlineFont
                font.pixelSize: window.px(window.styledChinese ? 36 : 30)
                minimumPixelSize: 16
                fontSizeMode: Text.HorizontalFit
                font.bold: true
            }
            Text {
                width: parent.width
                text: atlas.yearLabel
                      + (atlas.eraLabel && atlas.eraLabel.length > 0 ? " · " + atlas.eraLabel : "")
                color: "#6a4a2d"
                font.family: window.uiFont
                font.pixelSize: window.bodySize
                wrapMode: Text.WordWrap
            }
            Text {
                width: parent.width
                visible: text.length > 0
                text: atlas.phaseOverview
                color: "#4d3a28"
                font.family: window.uiFont
                font.pixelSize: window.bodySize
                lineHeight: 1.25
                wrapMode: Text.WordWrap
            }
            Text {
                width: parent.width
                visible: text.length > 0
                text: atlas.dynastySummary
                color: "#5a452f"
                font.family: window.uiFont
                font.pixelSize: window.bodySize
                lineHeight: 1.25
                wrapMode: Text.WordWrap
                maximumLineCount: 4
                elide: Text.ElideRight
            }
        }
        }
    }

    // Small status chip, useful for the OpenGL/Vulkan capture runs.
    Connections {
        target: map
        function onProjectionFrameChanged() {
            window.mapRevision++;
        }
        function onLoadedChanged() {
            if (!map.loaded) return;
            if (window.modernCameraPending && !window.milestoneSwitching) {
                window.modernCameraPending = false;
                modernFocusTimer.restart();
            }
        }
    }

    Rectangle {
        id: statusChip
        visible: !window.adaptive
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.margins: 18
        width: statusText.implicitWidth + 22
        height: 28
        radius: 14
        color: window.mapError.length > 0 ? "#7c2d24" : (window.mapReady ? "#2f4a32" : "#5a4628")
        opacity: 0.92

        Text {
            id: statusText
            anchors.centerIn: parent
            text: window.mapError.length > 0 ? window.tr("地图加载失败", "Map failed to load")
                  : window.mapReady ? window.tr("地图已就绪", "Map ready")
                                    : window.tr("正在渲染历史地图…", "Rendering historical map…")
            color: "#f7efdd"
            font.family: window.uiFont
            font.pixelSize: window.bodySize
        }
    }

    Rectangle {
        id: layerButton
        visible: !window.adaptive || window.tools
        z: window.adaptive ? 43 : 0
        anchors.right: parent.right
        anchors.rightMargin: window.adaptive ? window.safeRight + 10 : 0
        anchors.top: window.adaptive ? parent.top : statusChip.bottom
        anchors.topMargin: window.adaptive ? window.panelTop : 10
        width: 58
        height: window.adaptive ? 36 : 28
        radius: 14
        color: layerButtonArea.pressed ? "#c9b28a" : "#e6d8ba"
        border.width: 1
        border.color: "#b59a70"
        Text {
            anchors.centerIn: parent
            text: window.tr("图层", "Layers")
            color: "#4d3a28"
            font.family: window.uiFont
            font.pixelSize: window.bodySize
        }
        MouseArea {
            id: layerButtonArea
            anchors.fill: parent
            onClicked: { window.sheet = ""; window.layerPanelOpen = !window.layerPanelOpen }
        }
    }

    Rectangle {
        id: quizButton
        visible: !window.adaptive || window.tools
        z: window.adaptive ? 43 : 0
        anchors.right: window.adaptive ? parent.right : layerButton.left
        anchors.rightMargin: window.adaptive ? window.safeRight + 82 : 8
        anchors.top: window.adaptive ? parent.top : layerButton.top
        anchors.topMargin: window.adaptive ? window.panelTop : 0
        width: 58
        height: window.adaptive ? 36 : 28
        radius: 14
        color: quizButtonArea.pressed ? "#c9b28a" : "#e6d8ba"
        border.width: 1
        border.color: "#b59a70"
        Text {
            anchors.centerIn: parent
            text: window.tr("小试", "Quiz")
            color: "#4d3a28"
            font.family: window.uiFont
            font.pixelSize: window.bodySize
        }
        MouseArea {
            id: quizButtonArea
            anchors.fill: parent
            onClicked: { window.sheet = ""; window.quizMenuOpen = !window.quizMenuOpen }
        }
    }

    Rectangle {
        id: quizMenu
        z: 11
        visible: window.quizMenuOpen
        anchors.right: layerButton.left
        anchors.rightMargin: 8
        anchors.top: window.adaptive ? parent.top : layerButton.bottom
        anchors.topMargin: window.adaptive ? window.panelTop : 8
        width: Math.min(window.px(116), window.safeWidth - 30)
        height: quizMenuColumn.implicitHeight + 16
        radius: 8
        color: "#eef2e8d2"
        border.width: 1
        border.color: "#b59a70"

        MouseArea {
            anchors.fill: parent
            hoverEnabled: true
            acceptedButtons: Qt.AllButtons
            onWheel: (wheel) => { wheel.accepted = true }
        }

        Column {
            id: quizMenuColumn
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.margins: 8
            spacing: 4

            Rectangle {
                width: parent.width
                height: 30
                radius: 6
                color: locateMenuArea.pressed ? "#c9b28a" : "#e2d3b5"
                Text {
                    anchors.centerIn: parent
                    text: window.tr("舆图寻址", "Locate Quiz")
                    color: "#4d3a28"
                    font.family: window.uiFont
                    font.pixelSize: window.bodySize
                }
                MouseArea {
                    id: locateMenuArea
                    anchors.fill: parent
                    onClicked: {
                        window.quizMenuOpen = false;
                        atlas.startQuiz("locate");
                    }
                }
            }
            Rectangle {
                width: parent.width
                height: 30
                radius: 6
                color: dateMenuArea.pressed ? "#c9b28a" : "#e2d3b5"
                Text {
                    anchors.centerIn: parent
                    text: window.tr("看图断代", "Era Quiz")
                    color: "#4d3a28"
                    font.family: window.uiFont
                    font.pixelSize: window.bodySize
                }
                MouseArea {
                    id: dateMenuArea
                    anchors.fill: parent
                    onClicked: {
                        window.quizMenuOpen = false;
                        atlas.startQuiz("date");
                    }
                }
            }
            Rectangle {
                width: parent.width
                height: 30
                radius: 6
                color: dailyMenuArea.pressed ? "#c9b28a" : "#e2d3b5"
                Text {
                    anchors.centerIn: parent
                    text: window.tr("每日挑战", "Daily Challenge")
                    color: "#4d3a28"
                    font.family: window.uiFont
                    font.pixelSize: window.bodySize
                }
                MouseArea {
                    id: dailyMenuArea
                    anchors.fill: parent
                    onClicked: {
                        window.quizMenuOpen = false;
                        atlas.startDailyQuiz();
                    }
                }
            }
        }
    }

    Rectangle {
        id: topicButton
        visible: !window.adaptive || window.tools
        z: window.adaptive ? 43 : 0
        anchors.right: window.adaptive ? parent.right : quizButton.left
        anchors.rightMargin: window.adaptive ? window.safeRight + 154 : 8
        anchors.top: window.adaptive ? parent.top : layerButton.top
        anchors.topMargin: window.adaptive ? window.panelTop : 0
        width: 58
        height: window.adaptive ? 36 : 28
        radius: 14
        color: topicButtonArea.pressed ? "#c9b28a" : "#e6d8ba"
        border.width: 1
        border.color: "#b59a70"
        Text {
            anchors.centerIn: parent
            text: window.tr("专题", "Topics")
            color: "#4d3a28"
            font.family: window.uiFont
            font.pixelSize: window.bodySize
        }
        MouseArea {
            id: topicButtonArea
            anchors.fill: parent
            onClicked: {
                if (window.adaptive) window.sheet = "";
                window.quizMenuOpen = false;
                window.topicListOpen = !window.topicListOpen;
            }
        }
    }

    Rectangle {
        id: shareButton
        visible: !window.adaptive || window.tools
        z: window.adaptive ? 43 : 0
        anchors.right: window.adaptive ? parent.right : topicButton.left
        anchors.rightMargin: window.adaptive ? window.safeRight + 226 : 8
        anchors.top: window.adaptive ? parent.top : layerButton.top
        anchors.topMargin: window.adaptive ? window.panelTop : 0
        width: 58
        height: window.adaptive ? 36 : 28
        radius: 14
        color: shareButtonArea.pressed ? "#c9b28a" : "#e6d8ba"
        border.width: 1
        border.color: "#b59a70"
        Text {
            anchors.centerIn: parent
            text: window.tr("分享", "Share")
            color: "#4d3a28"
            font.family: window.uiFont
            font.pixelSize: window.bodySize
        }
        MouseArea {
            id: shareButtonArea
            anchors.fill: parent
            onClicked: {
                if (window.adaptive) window.sheet = "";
                if (atlas.copyShareText()) {
                    window.shareNotice = "已复制分享文案";
                    shareNoticeTimer.restart();
                }
            }
        }
    }

    Rectangle {
        id: musicNextButton
        visible: (!window.adaptive || window.tools) && window.musicPlaying && window.musicTracks.length > 1
        z: window.adaptive ? 43 : 0
        anchors.right: musicButton.left
        anchors.rightMargin: 8
        anchors.top: window.adaptive ? parent.top : layerButton.top
        anchors.topMargin: window.adaptive ? window.panelTop + 42 : 0
        width: 28
        height: window.adaptive ? 36 : 28
        radius: 14
        color: musicNextArea.pressed ? "#c9b28a" : "#e6d8ba"
        border.width: 1
        border.color: "#b59a70"
        Text {
            anchors.centerIn: parent
            text: "›"
            color: "#4d3a28"
            font.family: window.uiFont
            font.pixelSize: window.px(18)
        }
        MouseArea {
            id: musicNextArea
            anchors.fill: parent
            onClicked: window.nextMusicTrack()
        }
    }

    Rectangle {
        id: musicButton
        visible: !window.adaptive || window.tools
        z: window.adaptive ? 43 : 0
        anchors.right: window.adaptive ? parent.right : languageButton.left
        anchors.rightMargin: window.adaptive ? window.safeRight + 82 : 8
        anchors.top: window.adaptive ? parent.top : layerButton.top
        anchors.topMargin: window.adaptive ? window.panelTop + 42 : 0
        width: Math.min(window.adaptive ? window.safeWidth - 130 : window.width / 5, Math.max(58, musicLabel.implicitWidth + 20))
        height: window.adaptive ? 36 : 28
        radius: 14
        opacity: window.musicReady ? 1 : 0.45
        color: window.musicPlaying ? "#d8c19a" : (musicButtonArea.pressed ? "#c9b28a" : "#e6d8ba")
        border.width: 1
        border.color: "#b59a70"
        Text {
            id: musicLabel
            width: parent.width - 10
            horizontalAlignment: Text.AlignHCenter
            elide: Text.ElideRight
            anchors.centerIn: parent
            text: window.musicPlaying && window.currentMusicTrack
                  ? window.tr("雅乐 · " + window.currentMusicTrack.zh,
                              "Guqin · " + window.currentMusicTrack.en)
                  : window.tr("雅乐", "Guqin")
            color: "#4d3a28"
            font.family: window.uiFont
            font.pixelSize: window.bodySize
        }
        MouseArea {
            id: musicButtonArea
            anchors.fill: parent
            onClicked: window.toggleMusic()
        }
    }

    Rectangle {
        id: languageButton
        visible: !window.adaptive || window.tools
        z: window.adaptive ? 43 : 0
        anchors.right: window.adaptive ? parent.right : shareButton.left
        anchors.rightMargin: window.adaptive ? window.safeRight + 10 : 8
        anchors.top: window.adaptive ? parent.top : layerButton.top
        anchors.topMargin: window.adaptive ? window.panelTop + 42 : 0
        width: 58
        height: window.adaptive ? 36 : 28
        radius: 14
        color: languageButtonArea.pressed ? "#c9b28a" : "#e6d8ba"
        border.width: 1
        border.color: "#b59a70"
        Text {
            anchors.centerIn: parent
            text: atlas.locale === "en" ? "中" : "EN"
            color: "#4d3a28"
            font.family: window.uiFont
            font.pixelSize: window.bodySize
        }
        MouseArea {
            id: languageButtonArea
            anchors.fill: parent
            onClicked: atlas.toggleLocale()
        }
    }

    Rectangle {
        id: layerPanel
        objectName: "layerPanel"
        z: 10
        anchors.right: parent.right
        anchors.top: window.adaptive ? parent.top : layerButton.bottom
        anchors.topMargin: window.adaptive ? window.panelTop : 8
        anchors.rightMargin: window.safeRight + 18
        width: Math.min(window.px(204), window.safeWidth - 30)
        height: Math.min(Math.max(96, timeline.y - y - 8), layerColumn.implicitHeight + 24)
        radius: 10
        color: "#eef2e8d2"
        border.width: 1
        border.color: "#b59a70"
        visible: window.layerPanelOpen
        opacity: window.layerPanelOpen ? 1 : 0
        scale: window.layerPanelOpen ? 1 : 0.96
        transformOrigin: Item.TopRight
        Behavior on opacity { NumberAnimation { duration: 140 } }
        Behavior on scale { NumberAnimation { duration: 140; easing.type: Easing.OutCubic } }

        MouseArea {
            anchors.fill: parent
            z: -1
            hoverEnabled: true
            acceptedButtons: Qt.AllButtons
            onWheel: (wheel) => { wheel.accepted = true }
        }

        PanelScroll {
            extent: layerColumn.implicitHeight + 24
        Column {
            id: layerColumn
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.margins: 12
            spacing: 2

            Text {
                text: window.tr("图层", "Layers")
                color: "#6a4a2d"
                font.family: window.uiFont
                font.pixelSize: window.px(13)
            }

            Repeater {
                model: [
                    { key: "polities", label: "历史疆域", initial: true },
                    { key: "evidence", label: window.tr("史料示意", "Historical sketches"), initial: true },
                    { key: "regions", label: "州道政区", initial: true },
                    { key: "terrain", label: window.tr("地形晕渲", "Shaded relief"), initial: true },
                    { key: "hydro", label: window.tr("河流湖泊", "Rivers and lakes"), initial: true },
                    { key: "settlements", label: "古地名", initial: true },
                    { key: "milestones", label: "重大事件", initial: true },
                    { key: "corridors", label: window.tr("交通与长城", "Routes and walls"), initial: true },
                    { key: "ghost", label: "上一阶段残影", initial: true },
                    { key: "modernProvinces", label: "现代省界", initial: false },
                    { key: "modernProvinceNames", label: "现代省名", initial: false },
                    { key: "neighbors", label: "周边国家", initial: false }
                ]

                delegate: Rectangle {
                    width: layerColumn.width
                    height: 27
                    color: "transparent"
                    visible: modelData.key === "evidence" ? (atlas.legendMeta.sketches || []).length > 0
                             : modelData.key === "terrain" ? atlas.hasTerrain
                             : modelData.key === "neighbors" ? atlas.historicalBoundaries && atlas.hasNeighbors
                             : ["modernProvinces", "modernProvinceNames"].includes(modelData.key) ? atlas.hasModernProvinces
                             : atlas.historicalBoundaries || ["hydro", "settlements", "milestones", "corridors"].includes(modelData.key)
                    id: layerRow
                    readonly property string trackedLayer: ({modernProvinces: "history-modern-provinces",
                                                              modernProvinceNames: "history-modern-province-label",
                                                              settlements: "history-settlements", hydro: "history-hydro-rivers",
                                                              corridors: "history-corridors"})[modelData.key] || ""
                    property bool checked: modelData.key === "milestones" ? !atlas.territoryOnly
                                           : modelData.key === "evidence" ? atlas.legendMeta.sketchesVisible !== false
                                           : trackedLayer ? atlas.layerVisible(trackedLayer) : modelData.initial
                    Connections {
                        target: atlas
                        enabled: trackedLayer !== ""
                        function onLayerVisibilityChanged(layer, visible) {
                            if (layer === trackedLayer) checked = visible;
                        }
                    }

                    Rectangle {
                        id: checkBox
                        anchors.left: parent.left
                        anchors.verticalCenter: parent.verticalCenter
                        width: 14
                        height: 14
                        radius: 3
                        color: checked ? "#7a5632" : "transparent"
                        border.width: 1
                        border.color: "#8a6f4d"
                        Text {
                            anchors.centerIn: parent
                            text: "✓"
                            visible: checked
                            color: "#f7efdd"
                            font.pixelSize: window.px(12)
                        }
                    }
                    Text {
                        anchors.left: checkBox.right
                        anchors.leftMargin: 8
                        anchors.verticalCenter: parent.verticalCenter
                        text: modelData.key === "settlements" && atlas.year >= 1949
                              ? window.tr("现代地名", "Modern cities") : modelData.label
                        color: "#3d2a1a"
                        font.family: window.uiFont
                        font.pixelSize: window.bodySize
                    }
                    MouseArea {
                        objectName: "layer-toggle-" + modelData.key
                        anchors.fill: parent
                        onClicked: {
                            const next = !checked;
                            if (modelData.key !== "milestones" && modelData.key !== "evidence") checked = next;
                            atlas.setLayerGroupVisible(modelData.key, next);
                        }
                    }
                }
            }
            Rectangle { visible: atlas.uiFont !== ""; width: parent.width; height: 1; color: "#cab694" }
            Text {
                visible: atlas.uiFont !== ""
                topPadding: 5
                bottomPadding: 3
                text: window.tr("地图文字风格", "Map lettering")
                font.family: window.uiFont
                font.pixelSize: window.px(13)
                color: "#6a4a2d"
            }
            Row {
                objectName: "fontModeRow"
                visible: atlas.uiFont !== ""
                width: parent.width
                spacing: 3
                Repeater {
                    model: ["historical", "classic", "modern"]
                    delegate: Rectangle {
                        required property int index
                        required property string modelData
                        objectName: "fontMode-" + modelData
                        readonly property bool selected: atlas.fontMode === modelData
                        width: (layerColumn.width - 6) / 3
                        height: 30
                        color: selected ? "#75472d" : fontMouse.containsMouse ? "#e4d3b3" : "#f8efdc"
                        border.color: selected ? "#75472d" : "#bfaa86"
                        radius: 5
                        Text {
                            anchors.centerIn: parent
                            text: window.tr(["沉浸", "古典", "清晰"][index], ["Era", "Classic", "Modern"][index])
                            color: parent.selected ? "#fff6e5" : "#472e1a"
                            font.family: window.uiFont
                            font.pixelSize: window.px(13)
                        }
                        MouseArea {
                            id: fontMouse
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: atlas.fontMode = modelData
                        }
                    }
                }
            }
        }
        }
    }

    Rectangle {
        objectName: "openEvents"
        visible: !window.adaptive && !window.showEvents && atlas.chronicleEvents.length > 0
        anchors.right: statusChip.left
        anchors.rightMargin: 8
        anchors.verticalCenter: statusChip.verticalCenter
        width: openLabel.implicitWidth + 24
        height: 28
        radius: 14
        color: "#f7eed9"
        border.color: "#b59a70"
        Text {
            id: openLabel
            anchors.centerIn: parent
            text: window.tr("重大事件", "Events")
            font.family: window.uiFont
            font.pixelSize: window.bodySize
            color: "#783625"
        }
        MouseArea { anchors.fill: parent; onClicked: window.toggleEvents() }
    }

    // One reserved area, independent of whether a geographic anchor is on screen.
    Item {
        id: readingDock
        objectName: "readingDock"
        visible: window.dockOpen
        z: 7
        anchors.right: parent.right
        anchors.rightMargin: window.safeRight + (window.adaptive ? 8 : 18)
        anchors.bottom: timeline.top
        anchors.bottomMargin: window.adaptive ? 6 : 12
        width: window.bottomDock ? window.safeWidth - 16
               : window.adaptive ? Math.round(Math.max(222, Math.min(340, window.safeWidth * 0.36)))
                                 : Math.min(window.px(340), Math.floor(window.width * 0.3))
        height: window.bottomDock ? Math.round(window.room * 0.4)
                : Math.max(1, timeline.y - anchors.bottomMargin - (window.adaptive ? window.panelTop
                                                                                 : layerButton.y + layerButton.height + 8))
    }

    component RelatedLinks: Column {
        required property var links
        width: parent.width
        spacing: 6
        visible: links.length > 0
        Repeater {
            model: parent.links
            delegate: Rectangle {
                required property var modelData
                width: parent.width
                height: relatedTitle.implicitHeight + 14
                radius: 6
                color: relatedArea.pressed ? "#314e48" : "#45665d"
                Text {
                    id: relatedTitle
                    anchors.centerIn: parent
                    width: parent.width - 20
                    text: (modelData.mapGroup === "settlement" ? window.tr("城址", "Site") : window.tr("战役", "Battle"))
                          + "   " + window.eventYearText(modelData.year) + " · "
                          + window.choose(modelData.title, modelData.titleEn) + "   ›"
                    color: "#fff7e6"
                    font.family: window.uiFont
                    font.pixelSize: window.px(13)
                    wrapMode: Text.Wrap
                }
                MouseArea {
                    id: relatedArea
                    objectName: "related-" + modelData.mapGroup + "-" + modelData.year
                    anchors.fill: parent
                    cursorShape: Qt.PointingHandCursor
                    onClicked: window.locateResult(modelData)
                }
            }
        }
    }

    component JourneyLinks: Flow {
        required property var links
        width: parent.width
        visible: links.length > 0
        spacing: 6
        Repeater {
            model: parent.links
            delegate: Rectangle {
                required property var modelData
                width: routeName.implicitWidth + 22
                height: 32
                radius: 6
                color: routeButton.pressed ? "#56301f" : "#75402c"
                Text {
                    id: routeName
                    anchors.centerIn: parent
                    text: window.tr(modelData.zh + "行迹  ›", modelData.en + "  ›")
                    color: "#fff5df"
                    font.family: window.uiFont
                    font.pixelSize: window.px(13)
                }
                MouseArea {
                    id: routeButton
                    objectName: "journey-" + modelData.key
                    anchors.fill: parent
                    cursorShape: Qt.PointingHandCursor
                    onClicked: atlas.openPerson(modelData.key)
                }
            }
        }
    }

    Rectangle {
        id: chroniclePanel
        objectName: "chroniclePanel"
        parent: readingDock
        anchors.fill: parent
        visible: window.showEvents
        radius: 10
        color: "#f2e8d2"
        border.width: 1
        border.color: "#b59a70"

        Text {
            anchors.left: parent.left
            anchors.leftMargin: 12
            anchors.right: closeEvents.left
            anchors.rightMargin: 4
            anchors.verticalCenter: closeEvents.verticalCenter
            text: window.tr("重大事件 · ", "Major events · ") + atlas.dynastyTitle
            color: "#7a3928"
            font.family: window.uiFont
            font.pixelSize: window.bodySize
            font.bold: true
            elide: Text.ElideRight
        }
        Rectangle {
            id: closeEvents
            objectName: "closeEvents"
            anchors.top: parent.top
            anchors.right: parent.right
            anchors.margins: 6
            width: 28
            height: width
            radius: width / 2
            color: closeEventsMouse.pressed ? "#c9b28a" : "#e8d8bb"
            Text {
                anchors.centerIn: parent
                text: "×"
                font.pixelSize: window.px(17)
                color: "#654731"
            }
            MouseArea {
                id: closeEventsMouse
                anchors.fill: parent
                anchors.margins: -5
                onClicked: window.eventsCollapsed = true
            }
        }
        ListView {
            id: eventListView
            objectName: "eventList"
            anchors.fill: parent
            anchors.margins: 8
            anchors.topMargin: 40
            clip: true
            spacing: 4
            boundsBehavior: Flickable.StopAtBounds
            model: atlas.chronicleEvents
            currentIndex: atlas.activeMilestoneIndex
            highlightFollowsCurrentItem: false
            function reveal() {
                const target = atlas.activeMilestoneIndex;
                if (!visible || target < 0 || target >= count) return;
                forceLayout();
                positionViewAtIndex(target, target === count - 1 ? ListView.End : ListView.Beginning);
                // Wrapped source text can change the last delegate's height after a model reset.
                if (target === count - 1) Qt.callLater(function() {
                    if (target !== atlas.activeMilestoneIndex || !visible) return;
                    forceLayout();
                    positionViewAtEnd();
                });
            }
            onModelChanged: Qt.callLater(reveal)
            onCurrentIndexChanged: Qt.callLater(reveal)
            onVisibleChanged: Qt.callLater(reveal)
            onHeightChanged: Qt.callLater(reveal)
            Component.onCompleted: Qt.callLater(reveal)
            delegate: Rectangle {
                id: eventRow
                objectName: "eventRow" + index
                required property int index
                required property var modelData
                readonly property bool active: index === atlas.activeMilestoneIndex
                width: eventListView.width
                height: eventText.implicitHeight + 16
                onHeightChanged: if (active) Qt.callLater(eventListView.reveal)
                radius: 6
                color: active ? "#fdf5e3" : (eventRowArea.containsMouse ? "#eadcc2" : "transparent")
                border.width: active ? 1 : 0
                border.color: "#c5a479"
                MouseArea {
                    id: eventRowArea
                    anchors.fill: parent
                    hoverEnabled: true
                    onClicked: window.selectChronicleEvent(eventRow.index)
                }
                Column {
                    id: eventText
                    x: 10
                    y: 8
                    width: parent.width - 20
                    spacing: 4
                    Text {
                        width: parent.width
                        text: {
                            const event = eventRow.modelData;
                            const era = window.choose(event.eraLabel || "", event.eraLabelEn || "");
                            return window.eventYearText(event.year) + (eventRow.active && era ? " · " + era : "");
                        }
                        color: eventRow.active ? "#9c2f24" : "#826341"
                        font.family: window.uiFont
                        font.pixelSize: window.px(12)
                        font.bold: eventRow.active
                        wrapMode: Text.Wrap
                    }
                    Text {
                        width: parent.width
                        text: window.choose(eventRow.modelData.headline, eventRow.modelData.headlineEn)
                        color: "#3d2a1a"
                        font.family: eventRow.active ? window.detailFont : window.uiFont
                        font.pixelSize: eventRow.active ? window.bodySize : window.px(13)
                        font.bold: eventRow.active
                        lineHeight: 1.15
                        wrapMode: Text.Wrap
                    }
                    Text {
                        objectName: "eventSite"
                        visible: eventRow.active && !!eventRow.modelData.site
                        width: parent.width
                        text: window.tr("地点：", "Site: ") + window.choose(eventRow.modelData.site || "", eventRow.modelData.siteEn)
                        color: "#8c3829"
                        font.family: window.uiFont
                        font.pixelSize: window.px(12)
                        font.underline: true
                        wrapMode: Text.Wrap
                        MouseArea {
                            anchors.fill: parent
                            anchors.margins: -2
                            cursorShape: Qt.PointingHandCursor
                            onClicked: {
                                const coord = eventRow.modelData.coord;
                                if (coord && coord.length === 2) atlas.openPlaceTraceAt(coord[1], coord[0]);
                            }
                        }
                    }
                    Text {
                        visible: eventRow.active && text.length > 0
                        width: parent.width
                        text: window.choose(eventRow.modelData.detail || "", eventRow.modelData.detailEn || "")
                        font.family: window.uiFont
                        font.pixelSize: window.px(13)
                        lineHeight: 1.2
                        wrapMode: Text.Wrap
                        color: "#4b3724"
                    }
                    RelatedLinks { links: eventRow.active ? (eventRow.modelData.relatedRecords || []) : [] }
                    JourneyLinks { links: eventRow.active ? (eventRow.modelData.journeys || []) : [] }
                    Text {
                        visible: eventRow.active && !!eventRow.modelData.source
                        width: parent.width
                        text: window.tr("出处：", "Source: ") + (eventRow.modelData.source || "")
                        color: "#826341"
                        font.family: window.uiFont
                        font.pixelSize: window.px(11)
                        wrapMode: Text.Wrap
                    }
                }
            }
        }

        Connections {
            target: atlas
            function onYearChanged() {
                const modern = atlas.year >= 1949;
                if (modern !== window.wasModernYear) {
                    if (modern && !window.milestoneSwitching) {
                        if (map.loaded) modernFocusTimer.restart();
                        else window.modernCameraPending = true;
                    }
                }
                window.wasModernYear = modern;
                if (atlas.placeTraceActive)
                    atlas.refreshPlaceTrace();
            }
            function onPlaceTraceChanged() {
                if (!atlas.placeTraceActive) {
                    window.lastPlaceTraceKey = "";
                    return;
                }
                const key = String(atlas.placeTrace.latitude) + ","
                            + String(atlas.placeTrace.longitude) + "|"
                            + String(atlas.placeTrace.heading || "");
                if (key !== window.lastPlaceTraceKey) {
                    window.lastPlaceTraceKey = key;
                    window.placeTraceEventsOnly = false;
                    if (traceFlick)
                        traceFlick.contentY = 0;
                }
                traceScrollTimer.restart();
            }
            property string fittedJourney: ""
            function onPersonChanged() {
                const key = atlas.personActive ? JSON.stringify([atlas.personInfo.key, atlas.personBounds]) : "";
                if (key === fittedJourney) return;
                fittedJourney = key;
                if (key) Qt.callLater(window.fitJourney);
            }
            function onCorridorFocusChanged() {
                const bounds = atlas.corridorFocusBounds;
                if ((atlas.corridorFocus || "").length > 0 && bounds
                    && bounds.west !== undefined) {
                    window.flyToLine(bounds);
                }
            }
        }
    }

    NumberAnimation {
        id: milestoneFadeOut
        target: window
        property: "milestoneTagOpacity"
        to: 0
        duration: 260
        easing.type: Easing.OutCubic
        onFinished: window.finishMilestoneFadeOut()
    }

    NumberAnimation {
        id: milestoneFadeIn
        target: window
        property: "milestoneTagOpacity"
        to: 1
        duration: 320
        easing.type: Easing.InOutSine
        onFinished: window.finishMilestoneSwitch()
    }

    Timer {
        id: milestoneRevealTimer
        interval: 420
        repeat: false
        onTriggered: window.revealMilestoneTag()
    }

    Timer {
        id: modernFocusTimer
        interval: 80
        repeat: false
        onTriggered: {
            if (!window.milestoneSwitching && window.wasModernYear)
                window.focusModernChina();
        }
    }

    Timer {
        id: traceScrollTimer
        interval: 80
        repeat: false
        onTriggered: window.scrollToCurrentTraceRow()
    }

    Rectangle {
        id: milestoneMarker
        objectName: "milestoneMarker"
        readonly property var pixel: {
            if (!window.dockOpen || !map.loaded) return [];
            if (window.showEvents) return window.milestonePixel;
            if (!atlas.placeTraceActive) return [];
            window.mapRevision;
            return map.visiblePixelForCoordinate(atlas.placeTrace.latitude, atlas.placeTrace.longitude);
        }
        visible: pixel.length === 2 && opacity > 0.001
        opacity: atlas.placeTraceActive ? 1 : window.milestoneTagOpacity
        z: 1
        width: 26
        height: 26
        x: pixel.length === 2 ? pixel[0] - width / 2 : 0
        y: pixel.length === 2 ? pixel[1] - height / 2 : 0
        color: "transparent"

        Rectangle {
            id: milestonePulse
            anchors.centerIn: parent
            width: 14
            height: 14
            radius: 7
            color: "#d58b1f"
            opacity: 0.45
            scale: 1
            NumberAnimation on scale {
                from: 0.7
                to: 2.0
                duration: 1400
                loops: Animation.Infinite
                easing.type: Easing.OutCubic
            }
            NumberAnimation on opacity {
                from: 0.55
                to: 0.0
                duration: 1400
                loops: Animation.Infinite
            }
        }
        Rectangle {
            anchors.centerIn: parent
            width: 11
            height: 11
            radius: 5.5
            color: "#b23a2a"
            border.width: 2
            border.color: "#f7efdd"
        }
    }

    Rectangle {
        id: contextPanel
        parent: readingDock
        anchors.fill: parent
        visible: !atlas.placeTraceActive && window.hasSelection
        radius: 10
        color: "#f2e8d2"
        border.width: 1
        border.color: "#b59a70"
        opacity: visible ? 1 : 0
        scale: visible ? 1 : 0.96
        transformOrigin: Item.TopRight
        Behavior on opacity { NumberAnimation { duration: 150 } }
        Behavior on scale { NumberAnimation { duration: 150; easing.type: Easing.OutCubic } }

        MouseArea {
            anchors.fill: parent
            hoverEnabled: true
            acceptedButtons: Qt.AllButtons
            onWheel: (wheel) => { wheel.accepted = true }
        }

        PanelScroll {
            extent: contextColumn.implicitHeight + 28
        Column {
            id: contextColumn
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.margins: 14
            spacing: 6

            Item {
                width: parent.width
                height: 22
                Text {
                    id: contextKind
                    anchors.left: parent.left
                    anchors.verticalCenter: parent.verticalCenter
                    text: atlas.selection.kind || ""
                    color: "#7a5632"
                    font.family: window.uiFont
                    font.pixelSize: window.px(13)
                    font.letterSpacing: 1
                }
                Rectangle {
                    id: closeButton
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    width: 22
                    height: 22
                    radius: 11
                    color: closeArea.pressed ? "#c9b28a" : "#e2d3b5"
                    Text {
                        anchors.centerIn: parent
                        text: "×"
                        color: "#4d3a28"
                        font.family: window.uiFont
                        font.pixelSize: window.px(15)
                    }
                    MouseArea {
                        id: closeArea
                        anchors.fill: parent
                        onClicked: atlas.clearSelection()
                    }
                }
            }
            Text {
                width: parent.width
                text: atlas.selection.title || ""
                color: "#2f1d0f"
                font.family: window.uiFont
                font.pixelSize: window.px(20)
                font.bold: true
                wrapMode: Text.WordWrap
            }
            Text {
                width: parent.width
                visible: text.length > 0
                text: atlas.selection.subtitle || ""
                color: "#6a4a2d"
                font.family: window.uiFont
                font.pixelSize: window.bodySize
                wrapMode: Text.WordWrap
            }
            RelatedLinks { links: atlas.selection.relatedRecords || [] }
            Rectangle {
                width: parent.width
                visible: (atlas.selection.body || "").length > 0
                height: contextBody.implicitHeight + 14
                radius: 6
                color: "#eadcc2"
                Text {
                    id: contextBody
                    anchors.fill: parent
                    anchors.margins: 7
                    text: atlas.selection.body || ""
                    color: "#4b3724"
                    font.family: window.uiFont
                    font.pixelSize: window.bodySize
                    lineHeight: 1.25
                    wrapMode: Text.WordWrap
                }
            }
            JourneyLinks { links: atlas.selection.journeys || [] }
            Text {
                width: parent.width
                visible: atlas.selection.modernProvinces !== undefined
                         && atlas.selection.modernProvinces.length > 0
                text: window.tr("今属：", "Today: ")
                      + (atlas.selection.modernProvinces || []).join(
                          atlas.locale === "en" ? ", " : "、")
                color: "#6a4a2d"
                font.family: window.uiFont
                font.pixelSize: window.px(13)
                wrapMode: Text.WordWrap
            }
            Rectangle {
                width: parent.width
                height: 30
                radius: 6
                visible: (atlas.selection.properties || {}).layer !== "evidence"
                         && (!atlas.selection.geometry || !["LineString", "MultiLineString"].includes(atlas.selection.geometry.type))
                color: traceOpenArea.pressed ? "#c9b28a" : "#e2d3b5"
                Text {
                    anchors.centerIn: parent
                    width: parent.width - 30
                    elide: Text.ElideRight
                    text: window.tr("点地溯源 · 古今政区沿革", "Place genealogy · Historical administration")
                    color: "#4d3a28"
                    font.family: window.uiFont
                    font.pixelSize: window.bodySize
                }
                MouseArea {
                    id: traceOpenArea
                    anchors.fill: parent
                    onClicked: atlas.openPlaceTraceFromSelection()
                }
            }
            Rectangle {
                width: parent.width
                visible: atlas.selection.genealogy !== undefined
                         && atlas.selection.genealogy.length > 0
                height: 150
                radius: 6
                color: "#eadcc2"

                Column {
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.top: parent.top
                    anchors.margins: 7
                    spacing: 3

                    Text {
                        text: window.tr("据点沿革（按当前数据库各时期最近据点）",
                                        "Place genealogy (nearest settlement in each period)")
                        color: "#7a5632"
                        font.family: window.uiFont
                        font.pixelSize: window.px(12)
                    }
                    Flickable {
                        width: parent.width
                        height: 120
                        clip: true
                        contentHeight: genealogyColumn.implicitHeight
                        boundsBehavior: Flickable.StopAtBounds

                        Column {
                            id: genealogyColumn
                            width: parent.width
                            spacing: 2

                            Repeater {
                                model: atlas.selection.genealogy || []

                                delegate: Text {
                                    width: genealogyColumn.width
                                    text: (modelData.dynasty || "") + " · " + (modelData.ancient || "")
                                          + ((modelData.modern || "").length > 0
                                             ? "（今 " + modelData.modern + "）" : "")
                                    color: "#4b3724"
                                    font.family: window.uiFont
                                    font.pixelSize: window.px(12)
                                    elide: Text.ElideRight
                                }
                            }
                        }
                    }
                }
            }
            Rectangle {
                width: parent.width
                visible: atlas.selectionBounds.west !== undefined
                height: 30
                radius: 6
                color: focusArea.pressed ? "#c9b28a" : "#e2d3b5"
                Text {
                    anchors.centerIn: parent
                    text: window.tr("定位到要素", "Focus on feature")
                    color: "#4d3a28"
                    font.family: window.uiFont
                    font.pixelSize: window.bodySize
                }
                MouseArea {
                    id: focusArea
                    anchors.fill: parent
                    onClicked: {
                        const bounds = atlas.selectionBounds;
                        if ((atlas.selection.geometry || {}).type === "LineString" || (atlas.selection.properties || {}).layer === "evidence") window.flyToLine(bounds);
                        else map.fitBounds(bounds.west, bounds.south, bounds.east, bounds.north);
                    }
                }
            }
            Rectangle {
                width: parent.width
                visible: atlas.selection.year !== undefined && atlas.selection.year !== null && atlas.selection.year !== atlas.year
                height: 30
                radius: 6
                color: jumpArea.pressed ? "#c9b28a" : "#e2d3b5"
                Text {
                    anchors.centerIn: parent
                    text: atlas.locale === "en"
                          ? "Jump to "
                            + (atlas.selection.year < 0 ? (-atlas.selection.year) + " BCE"
                                                        : atlas.selection.year + " CE")
                          : "跳转到 "
                            + (atlas.selection.year < 0 ? "前" + (-atlas.selection.year)
                                                        : atlas.selection.year)
                            + " 年"
                    color: "#4d3a28"
                    font.family: window.uiFont
                    font.pixelSize: window.bodySize
                }
                MouseArea {
                    id: jumpArea
                    anchors.fill: parent
                    onClicked: atlas.setYear(atlas.selection.year)
                }
            }
        }
        }
    }

    Rectangle {
        id: placeTracePanel
        objectName: "placeTracePanel"
        parent: readingDock
        anchors.fill: parent
        visible: atlas.placeTraceActive
        radius: 10
        color: "#f2e8d2"
        border.width: 1
        border.color: "#b59a70"

        MouseArea {
            anchors.fill: parent
            hoverEnabled: true
            acceptedButtons: Qt.AllButtons
            onWheel: (wheel) => { wheel.accepted = true }
        }

        PanelScroll {
            extent: placeTraceColumn.implicitHeight + 28
        Column {
            id: placeTraceColumn
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            height: placeTracePanel.height - 28
            anchors.margins: 14
            spacing: 6

            Item {
                width: parent.width
                height: 22
                Text {
                    anchors.left: parent.left
                    anchors.verticalCenter: parent.verticalCenter
                    width: parent.width - 30
                    elide: Text.ElideRight
                    text: window.tr("点地溯源 · 古今政区沿革",
                                    "Place genealogy · Historical administration")
                    color: "#7a5632"
                    font.family: window.uiFont
                    font.pixelSize: window.px(13)
                    font.letterSpacing: 1
                }
                Rectangle {
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    width: 22
                    height: 22
                    radius: 11
                    color: traceCloseArea.pressed ? "#c9b28a" : "#e2d3b5"
                    Text {
                        anchors.centerIn: parent
                        text: "×"
                        color: "#4d3a28"
                        font.family: window.uiFont
                        font.pixelSize: window.px(15)
                    }
                    MouseArea {
                        id: traceCloseArea
                        objectName: "traceClose"
                        anchors.fill: parent
                        onClicked: atlas.closePlaceTrace()
                    }
                }
            }

            Text {
                width: parent.width
                text: atlas.placeTrace.heading || ""
                color: "#2f1d0f"
                font.family: window.uiFont
                font.pixelSize: window.px(20)
                font.bold: true
                wrapMode: Text.WordWrap
            }
            Item {
                width: parent.width
                height: Math.max(traceSubtitle.implicitHeight,
                                 traceEventsPill.visible ? traceEventsPill.height : 0)
                Text {
                    id: traceSubtitle
                    width: parent.width - (traceEventsPill.visible ? traceEventsPill.width + 8 : 0)
                    visible: text.length > 0
                    text: atlas.placeTrace.subtitle || ""
                    color: "#6a4a2d"
                    font.family: window.uiFont
                    font.pixelSize: window.px(13)
                    wrapMode: Text.WordWrap
                }
                Rectangle {
                    id: traceEventsPill
                    anchors.right: parent.right
                    anchors.top: parent.top
                    visible: (atlas.placeTrace.totalEvents || 0) > 0
                    height: 24
                    width: traceEventsPillText.implicitWidth + 16
                    radius: 12
                    color: window.placeTraceEventsOnly ? "#9c2f24" : "#f2e8d2"
                    border.width: 1
                    border.color: "#b55a4a"
                    Text {
                        id: traceEventsPillText
                        anchors.centerIn: parent
                        text: window.placeTraceEventsOnly
                              ? window.tr("历代全览", "All Dynasties")
                              : window.tr("史事纪要 · ", "Chronicles · ")
                                + (atlas.placeTrace.totalEvents || 0)
                        color: window.placeTraceEventsOnly ? "#ffffff" : "#9c2f24"
                        font.family: window.uiFont
                        font.pixelSize: window.px(12)
                    }
                    MouseArea {
                        anchors.fill: parent
                        cursorShape: Qt.PointingHandCursor
                        onClicked: {
                            window.placeTraceEventsOnly = !window.placeTraceEventsOnly;
                            traceFlick.contentY = 0;
                        }
                    }
                }
            }
            Rectangle {
                width: parent.width
                visible: (atlas.placeTrace.tag || "").length > 0
                         || (atlas.placeTrace.description || "").length > 0
                height: traceLoreBox.implicitHeight + 16
                radius: 6
                color: "#f0e1ca"
                border.width: 1
                border.color: "#d7bda0"
                Column {
                    id: traceLoreBox
                    x: 8
                    y: 8
                    width: parent.width - 16
                    spacing: 4
                    Row {
                        width: parent.width
                        spacing: 6
                        Rectangle {
                            height: 18
                            width: loreTitleText.implicitWidth + 12
                            radius: 4
                            color: "#9c2f24"
                            Text {
                                id: loreTitleText
                                anchors.centerIn: parent
                                text: window.tr("名城形胜", "City lore")
                                color: "#ffffff"
                                font.family: window.uiFont
                                font.pixelSize: window.px(11)
                                font.bold: true
                            }
                        }
                        Text {
                            width: parent.width - loreTitleText.implicitWidth - 18
                            visible: text.length > 0
                            text: atlas.placeTrace.tag || ""
                            color: "#7a2e1d"
                            font.family: window.uiFont
                            font.pixelSize: window.px(13)
                            font.bold: true
                            wrapMode: Text.WordWrap
                        }
                    }
                    Text {
                        width: parent.width
                        visible: text.length > 0
                        text: atlas.placeTrace.description || ""
                        color: "#4b3724"
                        font.family: window.uiFont
                        font.pixelSize: window.px(13)
                        lineHeight: 1.25
                        wrapMode: Text.WordWrap
                    }
                }
            }
            Flickable {
                id: traceFlick
                width: parent.width
                height: Math.max(130, parent.height - y)
                clip: true
                contentWidth: width
                contentHeight: traceRows.implicitHeight
                boundsBehavior: Flickable.StopAtBounds

                Column {
                    id: traceRows
                    width: traceFlick.width
                    spacing: 8

                    Repeater {
                        model: window.traceVisibleRows(atlas.placeTrace.rows || [])

                        delegate: Rectangle {
                            property bool currentRow: modelData.isCurrent === true
                            width: traceRows.width
                            height: traceBody.implicitHeight + 14
                            radius: 6
                            color: currentRow ? "#f0d7c4" : "#eadcc2"
                            border.width: currentRow ? 2 : 0
                            border.color: "#b23a2a"

                            MouseArea {
                                anchors.fill: parent
                                cursorShape: Qt.PointingHandCursor
                                onClicked: atlas.setYear(modelData.focusYear)
                            }

                            Row {
                                id: traceBody
                                x: 8
                                y: 7
                                width: parent.width - 16
                                spacing: 8

                                Text {
                                    id: traceEraText
                                    width: 44
                                    text: modelData.dynasty || ""
                                    color: currentRow ? "#9c2f24" : "#6a5a48"
                                    font.family: window.uiFont
                                    font.pixelSize: window.bodySize
                                    font.bold: currentRow
                                    wrapMode: Text.WordWrap
                                }
                                Column {
                                    width: traceBody.width - traceEraText.width - traceBody.spacing
                                    spacing: 3
                                    Item {
                                        width: parent.width
                                        height: Math.max(traceMainText.implicitHeight,
                                                         traceCapitalPill.visible ? traceCapitalPill.height : 0)
                                        Text {
                                            id: traceMainText
                                            width: parent.width - (traceCapitalPill.visible ? traceCapitalPill.width + 6 : 0)
                                            text: modelData.mainText || ""
                                            color: "#3d2a1a"
                                            font.family: window.uiFont
                                            font.pixelSize: window.bodySize
                                            wrapMode: Text.WordWrap
                                        }
                                        Rectangle {
                                            id: traceCapitalPill
                                            visible: (modelData.capitalLabel || "").length > 0
                                            anchors.right: parent.right
                                            anchors.top: parent.top
                                            height: 18
                                            width: capitalLabelText.implicitWidth + 12
                                            radius: 4
                                            color: "#f8e9dd"
                                            border.width: 1
                                            border.color: "#c77b6b"
                                            Text {
                                                id: capitalLabelText
                                                anchors.centerIn: parent
                                                text: modelData.capitalLabel || ""
                                                color: "#9c2f24"
                                                font.family: window.uiFont
                                                font.pixelSize: window.px(11)
                                                font.bold: true
                                            }
                                        }
                                    }
                                    Text {
                                        width: parent.width
                                        visible: text.length > 0
                                        text: modelData.subText || ""
                                        color: "#7a5632"
                                        font.family: window.uiFont
                                        font.pixelSize: window.px(12)
                                        wrapMode: Text.WordWrap
                                    }
                                    Rectangle {
                                        visible: (modelData.events || []).length > 0
                                        width: parent.width
                                        height: traceEventsColumn.implicitHeight + 10
                                        color: "transparent"

                                        Rectangle {
                                            x: 0
                                            y: 4
                                            width: 2
                                            height: parent.height - 8
                                            radius: 1
                                            color: "#b5452f"
                                            opacity: 0.34
                                        }
                                        Column {
                                            id: traceEventsColumn
                                            x: 8
                                            y: 4
                                            width: parent.width - 8
                                            spacing: 3

                                            Repeater {
                                                model: modelData.events || []

                                                delegate: Item {
                                                    width: parent.width
                                                    height: traceEventRow.implicitHeight + 4

                                                    Rectangle {
                                                        anchors.fill: parent
                                                        radius: 5
                                                        color: traceEventHover.containsMouse ? "#e6c6b2" : "transparent"
                                                    }
                                                    Row {
                                                        id: traceEventRow
                                                        x: 2
                                                        width: parent.width - 4
                                                        spacing: 4
                                                        Text {
                                                            id: traceEventArrow
                                                            text: "▸"
                                                            color: "#b23a2a"
                                                            font.pixelSize: window.px(12)
                                                        }
                                                        Text {
                                                            id: traceEventYear
                                                            text: window.eventYearText(modelData.year)
                                                            color: "#b23a2a"
                                                            font.family: window.uiFont
                                                            font.pixelSize: window.px(12)
                                                            font.bold: true
                                                        }
                                                        Text {
                                                            width: parent.width - traceEventArrow.implicitWidth
                                                                   - traceEventYear.implicitWidth - 12
                                                            text: modelData.text
                                                            color: "#4b3724"
                                                            font.family: window.uiFont
                                                            font.pixelSize: window.px(12)
                                                            lineHeight: 1.15
                                                            wrapMode: Text.WordWrap
                                                        }
                                                    }
                                                    MouseArea {
                                                        id: traceEventHover
                                                        anchors.fill: parent
                                                        hoverEnabled: true
                                                        cursorShape: Qt.PointingHandCursor
                                                        onClicked: window.activateTraceEvent(modelData)
                                                    }
                                                }
                                            }
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
        }
    }

    Rectangle {
        id: personPanel
        z: 6
        visible: atlas.personActive && !atlas.quizActive && !atlas.topicActive
        anchors.right: parent.right
        anchors.top: window.adaptive ? parent.top : layerButton.bottom
        anchors.topMargin: window.adaptive ? window.panelTop : 8
        anchors.rightMargin: window.safeRight + 18
        width: Math.min(340, window.safeWidth - 30)
        height: Math.min(window.adaptive ? window.room : timeline.y - y - 12, personColumn.implicitHeight + 28)
        radius: 10
        color: "#f2e8d2"
        border.width: 1
        border.color: "#b59a70"

        MouseArea {
            anchors.fill: parent
            hoverEnabled: true
            acceptedButtons: Qt.AllButtons
            onWheel: (wheel) => { wheel.accepted = true }
        }

        PanelScroll {
            extent: personColumn.implicitHeight + 28
        Column {
            id: personColumn
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.margins: 14
            spacing: 6

            Item {
                width: parent.width
                height: 22
                Text {
                    anchors.left: parent.left
                    anchors.verticalCenter: parent.verticalCenter
                    text: window.tr(atlas.personInfo.kind || "",
                                    atlas.personInfo.kindEn || atlas.personInfo.kind || "")
                    color: "#7a5632"
                    font.family: window.uiFont
                    font.pixelSize: window.px(13)
                    font.letterSpacing: 1
                }
                Rectangle {
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    width: 22
                    height: 22
                    radius: 11
                    color: personClose.pressed ? "#c9b28a" : "#e2d3b5"
                    Text {
                        anchors.centerIn: parent
                        text: "×"
                        color: "#4d3a28"
                        font.family: window.uiFont
                        font.pixelSize: window.px(15)
                    }
                    MouseArea {
                        id: personClose
                        anchors.fill: parent
                        onClicked: atlas.closePerson()
                    }
                }
            }
            Text {
                width: parent.width
                text: window.choose(atlas.personInfo.title || "", atlas.personInfo.titleEn || "")
                color: "#2f1d0f"
                font.family: window.uiFont
                font.pixelSize: window.px(20)
                font.bold: true
                wrapMode: Text.WordWrap
            }
            Text {
                width: parent.width
                text: window.choose(atlas.personInfo.subtitle || "", atlas.personInfo.subtitleEn || "")
                color: "#6a4a2d"
                font.family: window.uiFont
                font.pixelSize: window.px(13)
                wrapMode: Text.WordWrap
            }
            Flow {
                width: parent.width
                spacing: 10
                visible: atlas.personInfo.camps !== undefined && atlas.personInfo.camps.length > 0

                Repeater {
                    model: atlas.personInfo.camps || []

                    delegate: Row {
                        spacing: 4
                        Rectangle {
                            width: 10
                            height: 10
                            radius: 2
                            color: modelData.color
                        }
                        Text {
                            text: modelData.zh || ""
                            color: "#4d3a28"
                            font.family: window.uiFont
                            font.pixelSize: window.px(13)
                        }
                    }
                }
            }
            Text {
                width: parent.width
                visible: text.length > 0
                text: window.choose(atlas.personInfo.description || "", atlas.personInfo.descriptionEn || "")
                color: "#4b3724"
                font.family: window.uiFont
                font.pixelSize: window.px(13)
                lineHeight: 1.2
                wrapMode: Text.WordWrap
                maximumLineCount: 4
                elide: Text.ElideRight
            }
            Item {
                width: parent.width
                height: visible ? sharedTimelineColumn.implicitHeight : 0
                visible: atlas.personRangeEnd > atlas.personRangeStart

                Column {
                    id: sharedTimelineColumn
                    width: parent.width
                    spacing: 3

                    Text {
                        text: window.tr("同世标尺", "Shared timeline")
                        color: "#7a5632"
                        font.family: window.uiFont
                        font.pixelSize: window.px(12)
                    }
                    Repeater {
                        model: [atlas.personInfo].concat(atlas.personCompare || [])

                        delegate: Item {
                            width: sharedTimelineColumn.width
                            height: 30
                            Text {
                                width: parent.width
                                text: window.choose(modelData.title || "", modelData.titleEn || "")
                                color: "#4b3724"
                                font.family: window.uiFont
                                font.pixelSize: window.px(12)
                                elide: Text.ElideRight
                            }
                            Rectangle {
                                id: personTimelineTrack
                                y: 16
                                width: parent.width
                                height: 5
                                radius: 2
                                color: "#d9c8aa"
                            }
                            Rectangle {
                                y: 16
                                height: 5
                                radius: 2
                                color: modelData.color || "#8c3a2a"
                                x: Math.max(0, Math.min(1,
                                          (modelData.spanStart - atlas.personRangeStart)
                                          / Math.max(1, atlas.personRangeEnd - atlas.personRangeStart)))
                                   * personTimelineTrack.width
                                width: Math.max(2, Math.min(1,
                                               (modelData.spanEnd - modelData.spanStart)
                                               / Math.max(1, atlas.personRangeEnd - atlas.personRangeStart)))
                                       * personTimelineTrack.width
                            }
                            Rectangle {
                                y: 12
                                width: 2
                                height: 13
                                color: "#2f1d0f"
                                x: Math.max(0, Math.min(1,
                                          (atlas.year - atlas.personRangeStart)
                                          / Math.max(1, atlas.personRangeEnd - atlas.personRangeStart)))
                                   * personTimelineTrack.width
                            }
                        }
                    }
                }
            }
            Text {
                text: atlas.locale === "en"
                      ? "Stop " + (atlas.personStopIndex + 1) + " / " + atlas.personStopCount
                      : "第 " + (atlas.personStopIndex + 1) + " / " + atlas.personStopCount + " 站"
                color: "#8a6f4d"
                font.family: window.uiFont
                font.pixelSize: window.px(12)
            }
            Rectangle {
                width: parent.width
                height: stopColumn.implicitHeight + 14
                radius: 6
                color: "#eadcc2"
                Column {
                    id: stopColumn
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.top: parent.top
                    anchors.margins: 7
                    spacing: 3
                    Text {
                        width: parent.width
                        text: window.choose(atlas.personStop.titleZh || atlas.personStop.ancientZh || "",
                                            atlas.personStop.titleEn || atlas.personStop.ancientEn || "")
                        color: "#3d2a1a"
                        font.family: window.uiFont
                        font.pixelSize: window.bodySize
                        font.bold: true
                        wrapMode: Text.WordWrap
                    }
                    Text {
                        width: parent.width
                        text: atlas.personStop.year !== undefined
                              ? (atlas.locale === "en"
                                 ? (atlas.personStop.year < 0
                                    ? (-atlas.personStop.year) + " BCE"
                                    : atlas.personStop.year + " CE")
                                 : (atlas.personStop.year < 0
                                    ? "前" + (-atlas.personStop.year)
                                    : atlas.personStop.year) + "年")
                              : ""
                        color: "#7a5632"
                        font.family: window.uiFont
                        font.pixelSize: window.px(13)
                    }
                    Text {
                        width: parent.width
                        visible: text.length > 0
                        text: window.choose(atlas.personStop.descZh || "", atlas.personStop.descEn || "")
                        color: "#4b3724"
                        font.family: window.uiFont
                        font.pixelSize: window.px(13)
                        lineHeight: 1.2
                        wrapMode: Text.WordWrap
                        maximumLineCount: 6
                        elide: Text.ElideRight
                    }
                    Text {
                        width: parent.width
                        visible: text.length > 0
                        text: window.choose(atlas.personStop.quoteZh || "", atlas.personStop.quoteEn || "")
                        color: "#7d654b"
                        font.family: window.uiFont
                        font.pixelSize: window.px(12)
                        lineHeight: 1.2
                        wrapMode: Text.WordWrap
                        maximumLineCount: 4
                        elide: Text.ElideRight
                    }
                }
            }
            Flow {
                width: parent.width
                spacing: 6
                Rectangle {
                    width: 92
                    height: 30
                    radius: 6
                    color: prevStop.pressed ? "#c9b28a" : "#e2d3b5"
                    Text {
                        anchors.centerIn: parent
                        text: window.tr("‹ 上一站", "‹ Previous")
                        color: "#4d3a28"
                        font.family: window.uiFont
                        font.pixelSize: window.bodySize
                    }
                    MouseArea {
                        id: prevStop
                        anchors.fill: parent
                        onClicked: atlas.stepPerson(-1)
                    }
                }
                Rectangle {
                    width: 92
                    height: 30
                    radius: 6
                    color: nextStop.pressed ? "#c9b28a" : "#e2d3b5"
                    Text {
                        anchors.centerIn: parent
                        text: window.tr("下一站 ›", "Next ›")
                        color: "#4d3a28"
                        font.family: window.uiFont
                        font.pixelSize: window.bodySize
                    }
                    MouseArea {
                        id: nextStop
                        anchors.fill: parent
                        onClicked: atlas.stepPerson(1)
                    }
                }
                Rectangle {
                    width: 92
                    height: 30
                    radius: 6
                    color: personPlay.pressed ? "#c9b28a" : "#e2d3b5"
                    Text {
                        anchors.centerIn: parent
                        text: atlas.personPlaying ? window.tr("暂停巡礼", "Pause tour")
                                                  : window.tr("自动巡礼", "Auto tour")
                        color: "#4d3a28"
                        font.family: window.uiFont
                        font.pixelSize: window.bodySize
                    }
                    MouseArea {
                        id: personPlay
                        anchors.fill: parent
                        onClicked: atlas.togglePersonPlayback()
                    }
                }
            }
            Rectangle {
                visible: atlas.ttsAvailable
                width: parent.width
                height: 28
                radius: 6
                color: personSpeak.pressed ? "#c9b28a" : "#e2d3b5"
                Text {
                    anchors.centerIn: parent
                    text: atlas.ttsSpeaking ? window.tr("停止朗读", "Stop reading")
                                            : window.tr("朗读当前站", "Read current stop")
                    color: "#4d3a28"
                    font.family: window.uiFont
                    font.pixelSize: window.px(13)
                }
                MouseArea {
                    id: personSpeak
                    anchors.fill: parent
                    onClicked: atlas.ttsSpeaking ? atlas.stopSpeaking() : atlas.speakCurrent()
                }
            }
            Column {
                width: parent.width
                spacing: 4
                visible: atlas.personCompare !== undefined && atlas.personCompare.length > 0

                Repeater {
                    model: atlas.personCompare || []

                    delegate: Item {
                        width: parent.width
                        height: (modelData.shared !== undefined && modelData.shared.length > 0) ? 52
                                : (modelData.stopTitle !== undefined && modelData.stopTitle.length > 0 ? 36 : 24)
                        Rectangle {
                            anchors.left: parent.left
                            anchors.verticalCenter: parent.verticalCenter
                            width: 10
                            height: 10
                            radius: 2
                            color: modelData.color
                        }
                        Text {
                            id: compareTitle
                            anchors.left: parent.left
                            anchors.leftMargin: 16
                            anchors.right: removeCompare.left
                            anchors.rightMargin: 6
                            anchors.top: parent.top
                            anchors.topMargin: 1
                            text: window.choose(modelData.title || "", modelData.titleEn || "")
                            color: "#4d3a28"
                            font.family: window.uiFont
                            font.pixelSize: window.px(13)
                            elide: Text.ElideRight
                        }
                        Text {
                            id: compareStop
                            anchors.left: parent.left
                            anchors.leftMargin: 16
                            anchors.right: removeCompare.left
                            anchors.rightMargin: 6
                            anchors.top: compareTitle.bottom
                            visible: text.length > 0
                            text: (modelData.singleYear ? window.tr("末站 · ", "Last stop · ") : "")
                                  + window.choose(modelData.stopTitle || "", modelData.stopTitleEn || "")
                                  + (modelData.stopYear !== undefined
                                     ? " · " + (atlas.locale === "en"
                                                ? (modelData.stopYear < 0
                                                   ? (-modelData.stopYear) + " BCE"
                                                   : modelData.stopYear + " CE")
                                                : (modelData.stopYear < 0
                                                   ? "前" + (-modelData.stopYear)
                                                   : modelData.stopYear) + "年")
                                     : "")
                            color: "#8a6f4d"
                            font.family: window.uiFont
                            font.pixelSize: window.px(12)
                            elide: Text.ElideRight
                        }
                        Text {
                            anchors.left: parent.left
                            anchors.leftMargin: 16
                            anchors.right: removeCompare.left
                            anchors.rightMargin: 6
                            anchors.top: compareStop.bottom
                            visible: modelData.shared !== undefined && modelData.shared.length > 0
                            text: window.tr("交集：", "Shared: ")
                                  + ((modelData.shared || []).join(
                                      atlas.locale === "en" ? ", " : "、"))
                            color: "#8c3a2a"
                            font.family: window.uiFont
                            font.pixelSize: window.px(12)
                            elide: Text.ElideRight
                        }
                        Rectangle {
                            id: removeCompare
                            anchors.right: parent.right
                            anchors.verticalCenter: parent.verticalCenter
                            width: 20
                            height: 20
                            radius: 10
                            color: removeCompareArea.pressed ? "#c9b28a" : "#e2d3b5"
                            Text {
                                anchors.centerIn: parent
                                text: "×"
                                color: "#4d3a28"
                                font.family: window.uiFont
                                font.pixelSize: window.bodySize
                            }
                            MouseArea {
                                id: removeCompareArea
                                anchors.fill: parent
                                onClicked: atlas.removeComparePerson(modelData.key)
                            }
                        }
                    }
                }
            }
            Rectangle {
                width: parent.width
                height: 28
                radius: 6
                color: compareButton.pressed ? "#c9b28a" : "#e2d3b5"
                Text {
                    anchors.centerIn: parent
                    text: atlas.compareAdding ? window.tr("取消添加对比", "Cancel compare")
                                              : window.tr("添加对比人物", "Add compare person")
                    color: "#4d3a28"
                    font.family: window.uiFont
                    font.pixelSize: window.px(13)
                }
                MouseArea {
                    id: compareButton
                    anchors.fill: parent
                    onClicked: {
                        atlas.beginComparePerson();
                        if (atlas.compareAdding)
                            searchInput.forceActiveFocus();
                    }
                }
            }
            Text {
                width: parent.width
                visible: atlas.compareAdding
                text: window.tr("请在顶部搜索框选择人物结果，最多添加 2 位对照人物。",
                                "Pick a person result in the top search box; up to 2 compare people.")
                color: "#8a6f4d"
                font.family: window.uiFont
                font.pixelSize: window.px(12)
                wrapMode: Text.WordWrap
            }
        }
        }
    }

    Rectangle {
        id: quizPanel
        z: 8
        visible: atlas.quizActive && !atlas.topicActive
        anchors.right: parent.right
        anchors.top: window.adaptive ? parent.top : layerButton.bottom
        anchors.topMargin: window.adaptive ? window.panelTop : 8
        anchors.rightMargin: window.safeRight + 18
        width: Math.min(340, window.safeWidth - 30)
        height: window.adaptive ? Math.min(window.room, quizColumn.implicitHeight + 28) : quizColumn.implicitHeight + 28
        radius: 10
        color: "#f2e8d2"
        border.width: 1
        border.color: "#b59a70"

        MouseArea {
            anchors.fill: parent
            hoverEnabled: true
            acceptedButtons: Qt.AllButtons
            onWheel: (wheel) => { wheel.accepted = true }
        }

        PanelScroll {
            extent: quizColumn.implicitHeight + 28
        Column {
            id: quizColumn
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.margins: 14
            spacing: 7

            Item {
                width: parent.width
                height: 22
                Text {
                    anchors.left: parent.left
                    anchors.verticalCenter: parent.verticalCenter
                    text: window.tr("舆图小试", "Atlas Quiz")
                    color: "#7a5632"
                    font.family: window.uiFont
                    font.pixelSize: window.px(13)
                    font.letterSpacing: 1
                }
                Rectangle {
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    width: 22
                    height: 22
                    radius: 11
                    color: quizClose.pressed ? "#c9b28a" : "#e2d3b5"
                    Text {
                        anchors.centerIn: parent
                        text: "×"
                        color: "#4d3a28"
                        font.family: window.uiFont
                        font.pixelSize: window.px(15)
                    }
                    MouseArea {
                        id: quizClose
                        anchors.fill: parent
                        onClicked: atlas.closeQuiz()
                    }
                }
            }

            Text {
                visible: !atlas.quizFinished
                text: atlas.locale === "en"
                      ? (atlas.quizDaily ? "Daily challenge · " : "")
                        + (atlas.quizMode === "date" ? "Era Quiz" : "Locate Quiz")
                        + " · " + (atlas.quizIndex + 1) + " / " + atlas.quizCount
                        + " · Score " + atlas.quizScore
                      : (atlas.quizDaily ? "每日挑战 · " : "")
                        + (atlas.quizMode === "date" ? "看图断代" : "舆图寻址")
                        + " · 第 " + (atlas.quizIndex + 1) + " / " + atlas.quizCount + " 题"
                        + " · 得分 " + atlas.quizScore
                color: "#8a6f4d"
                font.family: window.uiFont
                font.pixelSize: window.px(12)
            }
            Text {
                visible: atlas.quizDaily
                text: window.tr("今日最佳：", "Today's best: ") + atlas.dailyBestScore
                color: "#8a6f4d"
                font.family: window.uiFont
                font.pixelSize: window.px(12)
            }
            Text {
                visible: !atlas.quizFinished
                width: parent.width
                text: window.choose(atlas.quizQuestion.prompt || "", atlas.quizQuestion.promptEn || "")
                color: "#2f1d0f"
                font.family: window.uiFont
                font.pixelSize: window.px(16)
                font.bold: true
                wrapMode: Text.WordWrap
            }
            Text {
                visible: !atlas.quizFinished && atlas.quizMode === "locate" && !atlas.quizAnswered
                width: parent.width
                text: window.tr("请在地图上点击你判断的位置；越接近得分越高。",
                                "Click your best guess on the map; closer guesses score higher.")
                color: "#6a4a2d"
                font.family: window.uiFont
                font.pixelSize: window.px(13)
                wrapMode: Text.WordWrap
            }
            Item {
                width: parent.width
                height: visible ? quizOptionsColumn.implicitHeight : 0
                visible: !atlas.quizFinished && atlas.quizMode === "date" && !atlas.quizAnswered

                Column {
                    id: quizOptionsColumn
                    width: parent.width
                    spacing: 7

                    Repeater {
                        model: atlas.quizQuestion.options || []

                        delegate: Rectangle {
                            width: quizOptionsColumn.width
                            height: 32
                            radius: 6
                            color: optionArea.pressed ? "#c9b28a" : "#e2d3b5"
                            Text {
                                anchors.centerIn: parent
                                width: parent.width - 16
                                text: window.choose(modelData, (atlas.quizQuestion.optionsEn || [])[index] || "")
                                color: "#4d3a28"
                                font.family: window.uiFont
                                font.pixelSize: window.bodySize
                                horizontalAlignment: Text.AlignHCenter
                                elide: Text.ElideRight
                            }
                            MouseArea {
                                id: optionArea
                                anchors.fill: parent
                                onClicked: atlas.answerQuizOption(index)
                            }
                        }
                    }
                }
            }
            Text {
                visible: !atlas.quizFinished && atlas.quizAnswered
                width: parent.width
                text: atlas.quizFeedback || ""
                color: "#4b3724"
                font.family: window.uiFont
                font.pixelSize: window.px(13)
                wrapMode: Text.WordWrap
            }
            Rectangle {
                visible: !atlas.quizFinished && atlas.quizAnswered
                width: parent.width
                height: 30
                radius: 6
                color: quizNext.pressed ? "#c9b28a" : "#e2d3b5"
                Text {
                    anchors.centerIn: parent
                    text: atlas.quizIndex + 1 < atlas.quizCount
                          ? window.tr("下一题", "Next question")
                          : window.tr("查看结果", "See results")
                    color: "#4d3a28"
                    font.family: window.uiFont
                    font.pixelSize: window.bodySize
                }
                MouseArea {
                    id: quizNext
                    anchors.fill: parent
                    onClicked: atlas.nextQuizQuestion()
                }
            }
            Text {
                visible: atlas.quizFinished
                text: window.tr("小试结束 · 总分 ", "Quiz complete · Total ")
                      + atlas.quizScore + " / " + (atlas.quizCount * 20)
                color: "#8a6f4d"
                font.family: window.uiFont
                font.pixelSize: window.px(13)
            }
            Text {
                visible: atlas.quizFinished
                width: parent.width
                text: atlas.quizTitle || ""
                color: "#2f1d0f"
                font.family: window.uiFont
                font.pixelSize: window.px(20)
                font.bold: true
            }
            Rectangle {
                visible: atlas.quizFinished
                width: parent.width
                height: 32
                radius: 6
                color: quizPoster.pressed ? "#c9b28a" : "#e2d3b5"
                Text {
                    anchors.centerIn: parent
                    text: window.tr("导出海报", "Export poster")
                    color: "#4d3a28"
                    font.family: window.uiFont
                    font.pixelSize: window.bodySize
                }
                MouseArea {
                    id: quizPoster
                    anchors.fill: parent
                    onClicked: window.exportPoster()
                }
            }
            Rectangle {
                visible: atlas.quizFinished
                width: parent.width
                height: 32
                radius: 6
                color: quizAgain.pressed ? "#c9b28a" : "#e2d3b5"
                Text {
                    anchors.centerIn: parent
                    text: window.tr("再来一局", "Play again")
                    color: "#4d3a28"
                    font.family: window.uiFont
                    font.pixelSize: window.bodySize
                }
                MouseArea {
                    id: quizAgain
                    anchors.fill: parent
                    onClicked: atlas.startQuiz(atlas.quizMode)
                }
            }
        }
        }
    }

    Rectangle {
        id: topicListPanel
        z: 9
        visible: window.topicListOpen
        anchors.right: parent.right
        anchors.top: window.adaptive ? parent.top : layerButton.bottom
        anchors.topMargin: window.adaptive ? window.panelTop : 8
        anchors.rightMargin: window.safeRight + 18
        width: Math.min(340, window.safeWidth - 30)
        height: window.adaptive ? Math.min(window.room, 440) : 440
        radius: 10
        color: "#f2e8d2"
        border.width: 1
        border.color: "#b59a70"

        MouseArea {
            anchors.fill: parent
            hoverEnabled: true
            acceptedButtons: Qt.AllButtons
            onWheel: (wheel) => { wheel.accepted = true }
        }

        Column {
            id: topicListColumn
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.margins: 14
            spacing: 6

            Item {
                width: parent.width
                height: 22
                Text {
                    anchors.left: parent.left
                    anchors.verticalCenter: parent.verticalCenter
                    text: window.tr("专题图志", "Topics")
                    color: "#7a5632"
                    font.family: window.uiFont
                    font.pixelSize: window.px(13)
                    font.letterSpacing: 1
                }
                Rectangle {
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    width: 22
                    height: 22
                    radius: 11
                    color: topicListClose.pressed ? "#c9b28a" : "#e2d3b5"
                    Text {
                        anchors.centerIn: parent
                        text: "×"
                        color: "#4d3a28"
                        font.family: window.uiFont
                        font.pixelSize: window.px(15)
                    }
                    MouseArea {
                        id: topicListClose
                        anchors.fill: parent
                        onClicked: window.topicListOpen = false
                    }
                }
            }
            Flickable {
                width: parent.width
                height: Math.max(48, topicListPanel.height - 70)
                clip: true
                contentHeight: topicRows.implicitHeight
                boundsBehavior: Flickable.StopAtBounds

                Column {
                    id: topicRows
                    width: parent.width
                    spacing: 6

                    Repeater {
                        model: atlas.topicList

                        delegate: Rectangle {
                            width: topicRows.width
                            height: topicRowColumn.implicitHeight + 12
                            radius: 6
                            color: topicRowArea.pressed ? "#c9b28a" : "#eadcc2"

                            Column {
                                id: topicRowColumn
                                anchors.left: parent.left
                                anchors.right: parent.right
                                anchors.top: parent.top
                                anchors.margins: 7
                                spacing: 2
                                Text {
                                    width: parent.width
                                    text: window.choose(modelData.category || "", modelData.categoryEn || "")
                                    color: "#8a6f4d"
                                    font.family: window.uiFont
                                    font.pixelSize: window.px(12)
                                }
                                Text {
                                    width: parent.width
                                    text: window.choose(modelData.title || "", modelData.titleEn || "")
                                    color: "#3d2a1a"
                                    font.family: window.uiFont
                                    font.pixelSize: window.bodySize
                                    wrapMode: Text.WordWrap
                                    maximumLineCount: 2
                                    elide: Text.ElideRight
                                }
                            }
                            MouseArea {
                                id: topicRowArea
                                anchors.fill: parent
                                onClicked: {
                                    atlas.openTopic(modelData.slug);
                                    window.topicListOpen = false;
                                }
                            }
                        }
                    }
                }
            }
        }
    }

    Rectangle {
        id: topicPanel
        z: 9
        visible: atlas.topicActive
        anchors.right: parent.right
        anchors.top: window.adaptive ? parent.top : layerButton.bottom
        anchors.topMargin: window.adaptive ? window.panelTop : 8
        anchors.rightMargin: window.safeRight + 18
        width: Math.min(400, window.safeWidth - 30)
        height: window.adaptive ? Math.min(window.room, 520) : 520
        radius: 10
        color: "#f2e8d2"
        border.width: 1
        border.color: "#b59a70"

        MouseArea {
            anchors.fill: parent
            hoverEnabled: true
            acceptedButtons: Qt.AllButtons
            onWheel: (wheel) => { wheel.accepted = true }
        }

        Column {
            id: topicPanelColumn
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.margins: 14
            spacing: 6

            Item {
                width: parent.width
                height: 22
                Text {
                    anchors.left: parent.left
                    anchors.verticalCenter: parent.verticalCenter
                    text: window.choose(atlas.topicInfo.category || "",
                                        atlas.topicInfo.categoryEn || "")
                          || window.tr("专题图志", "Topics")
                    color: "#7a5632"
                    font.family: window.uiFont
                    font.pixelSize: window.px(13)
                    font.letterSpacing: 1
                }
                Rectangle {
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    width: 22
                    height: 22
                    radius: 11
                    color: topicClose.pressed ? "#c9b28a" : "#e2d3b5"
                    Text {
                        anchors.centerIn: parent
                        text: "×"
                        color: "#4d3a28"
                        font.family: window.uiFont
                        font.pixelSize: window.px(15)
                    }
                    MouseArea {
                        id: topicClose
                        anchors.fill: parent
                        onClicked: atlas.closeTopic()
                    }
                }
            }
            Flickable {
                width: parent.width
                height: Math.max(48, topicPanel.height - 110)
                clip: true
                contentHeight: topicArticle.implicitHeight
                boundsBehavior: Flickable.StopAtBounds

                Column {
                    id: topicArticle
                    width: parent.width
                    spacing: 8

                    Text {
                        width: parent.width
                        text: window.choose(atlas.topicInfo.title || "", atlas.topicInfo.titleEn || "")
                        color: "#2f1d0f"
                        font.family: window.uiFont
                        font.pixelSize: window.px(17)
                        font.bold: true
                        wrapMode: Text.WordWrap
                    }
                    Text {
                        width: parent.width
                        visible: text.length > 0
                        text: atlas.topicInfo.poem || ""
                        color: "#5d4226"
                        font.family: window.uiFont
                        font.pixelSize: window.bodySize
                        font.italic: true
                        lineHeight: 1.35
                        wrapMode: Text.WordWrap
                    }
                    Text {
                        width: parent.width
                        visible: text.length > 0
                        text: atlas.topicInfo.poemAuthor || ""
                        color: "#8a6f4d"
                        font.family: window.uiFont
                        font.pixelSize: window.px(12)
                        wrapMode: Text.WordWrap
                    }
                    Text {
                        width: parent.width
                        text: window.choose(atlas.topicInfo.summary || "", atlas.topicInfo.summaryEn || "")
                        color: "#4b3724"
                        font.family: window.uiFont
                        font.pixelSize: window.bodySize
                        lineHeight: 1.3
                        wrapMode: Text.WordWrap
                    }
                    Text {
                        width: parent.width
                        visible: text.length > 0
                        text: window.tr("关键词：", "Keywords: ")
                              + ((atlas.topicInfo.keywords || []).join(" · "))
                        color: "#8a6f4d"
                        font.family: window.uiFont
                        font.pixelSize: window.px(12)
                        wrapMode: Text.WordWrap
                    }
                    Text {
                        width: parent.width
                        visible: atlas.topicInfo.places !== undefined
                                 && atlas.topicInfo.places.length > 0
                        text: window.tr("专题地点：", "Topic places: ")
                              + (atlas.topicInfo.places || []).map(function(place) {
                                    return atlas.locale === "en"
                                            ? (place.nameEn || place.name)
                                            : place.name;
                                }).join(" → ")
                        color: "#2b5b84"
                        font.family: window.uiFont
                        font.pixelSize: window.px(12)
                        wrapMode: Text.WordWrap
                    }
                }
            }
            Flow {
                width: parent.width
                spacing: 6
                Rectangle {
                    width: window.px(150)
                    height: 30
                    radius: 6
                    color: topicJumpArea.pressed ? "#c9b28a" : "#e2d3b5"
                    Text {
                        anchors.centerIn: parent
                        text: window.tr("跳到专题地图 ", "Open topic map ")
                              + (atlas.topicInfo.year !== undefined ? atlas.topicInfo.year : "")
                        color: "#4d3a28"
                        font.family: window.uiFont
                        font.pixelSize: window.px(13)
                    }
                    MouseArea {
                        id: topicJumpArea
                        anchors.fill: parent
                        onClicked: {
                            atlas.setYear(atlas.topicInfo.year);
                            if (atlas.topicInfo.placeBounds !== undefined
                                    && atlas.topicInfo.placeBounds.west !== undefined)
                                map.fitBounds(atlas.topicInfo.placeBounds.west,
                                              atlas.topicInfo.placeBounds.south,
                                              atlas.topicInfo.placeBounds.east,
                                              atlas.topicInfo.placeBounds.north);
                        }
                    }
                }
                Rectangle {
                    width: window.px(90)
                    height: 30
                    radius: 6
                    color: topicCloseArea.pressed ? "#c9b28a" : "#e2d3b5"
                    Text {
                        anchors.centerIn: parent
                        text: window.tr("关闭专题", "Close topic")
                        color: "#4d3a28"
                        font.family: window.uiFont
                        font.pixelSize: window.px(13)
                    }
                    MouseArea {
                        id: topicCloseArea
                        anchors.fill: parent
                        onClicked: atlas.closeTopic()
                    }
                }
                Rectangle {
                    visible: atlas.ttsAvailable
                    width: 82
                    height: 30
                    radius: 6
                    color: topicSpeak.pressed ? "#c9b28a" : "#e2d3b5"
                    Text {
                        anchors.centerIn: parent
                        text: atlas.ttsSpeaking ? window.tr("停止", "Stop") : window.tr("朗读", "Read")
                        color: "#4d3a28"
                        font.family: window.uiFont
                        font.pixelSize: window.px(13)
                    }
                    MouseArea {
                        id: topicSpeak
                        anchors.fill: parent
                        onClicked: atlas.ttsSpeaking ? atlas.stopSpeaking() : atlas.speakCurrent()
                    }
                }
            }
        }
    }

    Rectangle {
        id: shareToast
        z: 20
        visible: window.shareNotice.length > 0
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 140
        width: Math.min(window.safeWidth - 20, shareToastText.implicitWidth + 24)
        height: Math.max(30, shareToastText.implicitHeight + 10)
        radius: 15
        color: "#3d2a1a"
        opacity: 0.95

        Text {
            id: shareToastText
            width: parent.width - 24
            wrapMode: Text.Wrap
            horizontalAlignment: Text.AlignHCenter
            anchors.centerIn: parent
            text: window.shareNotice
            color: "#f7efdd"
            font.family: window.uiFont
            font.pixelSize: window.bodySize
        }
    }

    Rectangle {
        id: posterCard
        z: 50
        visible: window.posterPreview
        anchors.centerIn: parent
        width: 720
        height: 960
        radius: 18
        color: "#f4ead2"
        border.width: 2
        border.color: "#b59a70"

        Column {
            anchors.fill: parent
            anchors.margins: 56
            spacing: 18

            Row {
                spacing: 14
                Rectangle {
                    width: 58
                    height: 58
                    radius: 8
                    color: "#8c3a2a"
                    Text {
                        anchors.centerIn: parent
                        text: "舆"
                        color: "#f7efdd"
                        font.family: window.uiFont
                        font.pixelSize: 32
                        font.bold: true
                    }
                }
                Column {
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: 2
                    Text {
                        text: "HistoryView"
                        color: "#2f1d0f"
                        font.family: window.uiFont
                        font.pixelSize: 28
                        font.bold: true
                    }
                    Text {
                        text: "历史舆图 · 舆图小试"
                        color: "#7a5632"
                        font.family: window.uiFont
                        font.pixelSize: 15
                        font.letterSpacing: 2
                    }
                }
            }
            Rectangle {
                width: parent.width
                height: 1
                color: "#c9b28a"
            }
            Text {
                text: atlas.quizDaily ? "每日挑战" : (atlas.quizMode === "date" ? "看图断代" : "舆图寻址")
                color: "#7a5632"
                font.family: window.uiFont
                font.pixelSize: 18
                font.letterSpacing: 2
            }
            Text {
                text: atlas.quizScore
                color: "#8c3a2a"
                font.family: window.uiFont
                font.pixelSize: 150
                font.bold: true
            }
            Text {
                text: "/ " + (atlas.quizCount * 20)
                color: "#7a5632"
                font.family: window.uiFont
                font.pixelSize: 22
            }
            Text {
                text: atlas.quizTitle || ""
                color: "#2f1d0f"
                font.family: window.uiFont
                font.pixelSize: 46
                font.bold: true
            }
            Text {
                text: "共 " + atlas.quizCount + " 题 · " + atlas.yearLabel
                color: "#4b3724"
                font.family: window.uiFont
                font.pixelSize: 16
            }
            Item { height: 1; width: 1 }
            Rectangle {
                width: parent.width
                height: 1
                color: "#c9b28a"
            }
            Text {
                text: window.localDateString()
                color: "#7a5632"
                font.family: window.uiFont
                font.pixelSize: 15
            }
            Text {
                text: atlas.attribution
                width: parent.width
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.Wrap
                color: "#8a6f4d"
                font.family: window.uiFont
                font.pixelSize: 14
            }
        }
    }

    Rectangle {
        id: hoverTip
        z: 7
        visible: window.hasHover && !window.reading && !searchInput.activeFocus
        x: Math.max(0, Math.min(map.width - width - 8, window.hoverX + 16))
        y: Math.max(0, Math.min(map.height - height - 8, window.hoverY + 16))
        width: hoverText.implicitWidth + 16
        height: hoverText.implicitHeight + 10
        radius: 6
        color: "#f7eed9"
        border.width: 1
        border.color: "#b59a70"
        Text {
            id: hoverText
            anchors.centerIn: parent
            text: (atlas.hoverInfo.kind ? atlas.hoverInfo.kind + " · " : "")
                  + (atlas.hoverInfo.title || "")
            color: "#3d2a1a"
            font.family: window.uiFont
            font.pixelSize: window.bodySize
        }
    }

    Rectangle {
        id: legendPanel
        visible: !window.adaptive || window.sheet === "legend"
        z: window.adaptive ? 36 : 0
        function fly(bounds) {
            if (!bounds || bounds.west === undefined) return;
            modernFocusTimer.stop();
            window.modernCameraPending = false;
            if (bounds.west === bounds.east && bounds.south === bounds.north) {
                map.flyTo(bounds.south, bounds.west, 5, 900);
                return;
            }
            map.flyToBounds(bounds.west, bounds.south, bounds.east, bounds.north, 900,
                            20, window.panelTop, 20, Math.max(0, map.height - timeline.y) + 12);
        }
        function overview() { fly(atlas.legendBounds("phase")); }
        function choosePhase(year) {
            atlas.setYear(year);
            overview();
        }
        anchors.left: parent.left
        anchors.bottom: attributionRect.top
        anchors.leftMargin: window.safeLeft + 18
        anchors.bottomMargin: 8
        width: Math.min(430, window.leftCardWidth, window.safeWidth - 36)
        height: Math.min(legendColumn.implicitHeight + 20, window.adaptive ? window.room - attributionRect.height - 8
                          : Math.max(80, attributionRect.y - 150))
        radius: 8
        color: "#eef2e8d2"
        border.width: 1
        border.color: "#b59a70"

        MouseArea {
            anchors.fill: parent
            z: -1
            cursorShape: Qt.PointingHandCursor
            onClicked: (mouse) => { if (mouse.button === Qt.LeftButton) legendPanel.overview(); }
            hoverEnabled: true
            acceptedButtons: Qt.AllButtons
            onWheel: (wheel) => { wheel.accepted = true }
        }

        PanelScroll {
            extent: legendColumn.implicitHeight + 20
        Column {
            id: legendColumn
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.margins: 10
            spacing: 5

            Text {
                width: parent.width
                objectName: "legendBadge"
                text: atlas.legendMeta.badge || ""
                color: "#a23b2a"
                font.family: window.detailFont
                font.pixelSize: window.bodySize
                font.bold: true
                wrapMode: Text.WordWrap
            }
            Flow {
                width: parent.width
                spacing: 4

                Repeater {
                    model: atlas.legendMeta.dots || []

                    delegate: Item {
                        width: 7
                        height: 7
                        Rectangle {
                            anchors.centerIn: parent
                            width: modelData.active ? 8 : 6
                            height: width
                            radius: width / 2
                            color: modelData.active ? "#b23a2a" : "#c7b9a4"
                        }
                        MouseArea {
                            anchors.fill: parent
                            cursorShape: Qt.PointingHandCursor
                            objectName: "legendPhase" + index
                            anchors.margins: -2
                            onClicked: legendPanel.choosePhase(modelData.startYear)
                        }
                    }
                }
            }
            Text {
                width: parent.width
                visible: text.length > 0
                text: atlas.legendMeta.caption || ""
                color: "#2f1d0f"
                font.family: window.uiFont
                font.pixelSize: window.px(16)
                font.bold: true
                lineHeight: 1.15
                wrapMode: Text.WordWrap
            }
            Flow {
                width: parent.width
                spacing: 7
                visible: (atlas.legendMeta.sketches || []).length > 0
                Repeater {
                    model: atlas.legendMeta.sketches || []
                    delegate: Rectangle {
                        required property var modelData
                        width: Math.min(parent.width, sketchName.implicitWidth + 20)
                        height: sketchName.implicitHeight + 10
                        radius: 5
                        border.color: modelData.tint
                        color: sketchButton.containsMouse ? "#fff9ef" : "#f6edd9"
                        Text {
                            id: sketchName
                            anchors.centerIn: parent
                            width: parent.width - 20
                            elide: Text.ElideRight
                            text: window.choose(modelData.title, modelData.titleEn)
                            font.family: window.uiFont
                            font.pixelSize: window.px(13)
                            color: "#382a1c"
                        }
                        MouseArea {
                            id: sketchButton
                            objectName: "sketch-" + modelData.mapIndex
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            // Opening a hidden layer rebuilds the legend and destroys this delegate.
                            onClicked: Qt.callLater(window.openSketch, Object.assign({}, modelData))
                        }
                    }
                }
            }
            Flow {
                width: parent.width
                spacing: 8

                Repeater {
                    model: atlas.legendItems

                    delegate: Item {
                        width: legendChipRow.implicitWidth
                        height: legendChipRow.implicitHeight

                        Row {
                            id: legendChipRow
                            spacing: 4
                            Rectangle {
                                width: 12
                                height: 12
                                radius: modelData.seatGroup ? 6 : 3
                                color: modelData.tint
                                opacity: modelData.seatGroup ? 0.9 : 0.55
                                border.width: 1
                                border.color: modelData.tint
                            }
                            Text {
                                text: window.tr(modelData.title, modelData.titleEn || modelData.title)
                                color: "#3d2a1a"
                                font.family: window.uiFont
                                font.pixelSize: window.bodySize
                            }
                        }
                        MouseArea {
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            objectName: "legendPolity" + index
                            onEntered: { if (!modelData.seatGroup) atlas.hoverLegend(modelData.title); }
                            onExited: atlas.clearHover()
                            onClicked: {
                                if (modelData.seatGroup) {
                                    atlas.setLayerGroupVisible("settlements", true);
                                    legendPanel.fly(atlas.legendBounds(modelData.seatGroup));
                                    return;
                                }
                                atlas.selectLegend(modelData.title);
                                legendPanel.fly(atlas.selectionBounds);
                            }
                        }
                    }
                }
                Item {
                    visible: atlas.legendMeta.hasNeighbors === true
                    width: neighborsRow.implicitWidth
                    height: neighborsRow.implicitHeight
                    Row {
                        id: neighborsRow
                        spacing: 4
                        Rectangle {
                            width: 12
                            height: 12
                            radius: 3
                            color: "transparent"
                            border.width: 1.2
                            border.color: "#a47b55"
                        }
                        Text {
                            text: window.tr("同期周边政权", "Neighboring polities")
                            color: "#6a4a2d"
                            font.family: window.uiFont
                            font.pixelSize: window.bodySize
                        }
                    }
                    MouseArea {
                        objectName: "legendNeighbors"
                        anchors.fill: parent
                        cursorShape: Qt.PointingHandCursor
                        onClicked: {
                            atlas.setLayerGroupVisible("neighbors", true);
                            legendPanel.fly(atlas.legendBounds("neighbors"));
                        }
                    }
                }
            }
            Rectangle {
                visible: atlas.legendMeta.hasPasses === true
                         || (atlas.legendMeta.corridors || []).length > 0
                width: parent.width
                height: 1
                color: "#c9b596"
                opacity: 0.7
            }
            Flow {
                width: parent.width
                spacing: 10
                visible: atlas.legendMeta.hasPasses === true
                         || (atlas.legendMeta.corridors || []).length > 0

                Item {
                    visible: atlas.legendMeta.hasPasses === true
                    width: passesRow.implicitWidth
                    height: passesRow.implicitHeight
                    Row {
                        id: passesRow
                        spacing: 4
                        Text {
                            text: "⛩"
                            color: "#8c3b22"
                            font.pixelSize: window.px(13)
                        }
                        Text {
                            text: window.tr("名关雄隘", "Strategic Passes")
                            color: "#5d4226"
                            font.family: window.uiFont
                            font.pixelSize: window.px(13)
                        }
                    }
                    MouseArea {
                        objectName: "legendPasses"
                        anchors.fill: parent
                        cursorShape: Qt.PointingHandCursor
                        onClicked: {
                            atlas.setLayerVisible("history-passes", true);
                            atlas.setLayerVisible("history-pass-labels", true);
                            legendPanel.fly(atlas.legendBounds("passes"));
                        }
                    }
                }
                Repeater {
                    model: atlas.legendMeta.corridors || []

                    delegate: Item {
                        id: corridorChip
                        property bool focused: modelData.group === atlas.corridorFocus
                        width: corridorChipRow.implicitWidth + 12
                        height: corridorChipRow.implicitHeight + 6

                        Rectangle {
                            anchors.fill: parent
                            radius: 12
                            color: focused ? "#f2ddc9"
                                           : (corridorChipMouse.containsMouse ? "#f5e8d5" : "transparent")
                        }
                        Row {
                            id: corridorChipRow
                            x: 6
                            y: 3
                            spacing: 4
                            Canvas {
                                width: 18
                                height: 14
                                property var dashPattern: modelData.dash || []
                                property string strokeColor: modelData.color || "#8a4e2a"
                                onDashPatternChanged: requestPaint()
                                onPaint: {
                                    const ctx = getContext("2d");
                                    ctx.clearRect(0, 0, width, height);
                                    ctx.strokeStyle = strokeColor;
                                    ctx.lineWidth = 2.2;
                                    ctx.lineCap = "round";
                                    ctx.setLineDash(dashPattern);
                                    ctx.beginPath();
                                    ctx.moveTo(1, 7);
                                    ctx.lineTo(17, 7);
                                    ctx.stroke();
                                }
                            }
                            Text {
                                text: modelData.label || ""
                                color: focused ? "#8c2f22" : "#5d4226"
                                font.family: window.uiFont
                                font.pixelSize: window.px(13)
                                font.bold: focused
                            }
                        }
                        MouseArea {
                            id: corridorChipMouse
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            objectName: "legendRoute" + index
                            onClicked: {
                                const leaving = corridorChip.focused;
                                atlas.toggleCorridorFocus(modelData.group);
                                if (leaving) legendPanel.overview();
                            }
                        }
                    }
                }
            }
            Row {
                width: parent.width
                visible: (atlas.corridorFocus || "").length > 0
                spacing: 8

                Text {
                    width: parent.width - clearFocusChip.width - 8
                    text: atlas.legendMeta.focusLabel || ""
                    color: "#5d4226"
                    font.family: window.uiFont
                    font.pixelSize: window.bodySize
                    font.bold: true
                    wrapMode: Text.WordWrap
                }
                Rectangle {
                    id: clearFocusChip
                    width: clearFocusText.implicitWidth + 18
                    height: 24
                    radius: 12
                    color: clearFocusArea.containsMouse ? "#ead9c0" : "#fbf6ec"
                    border.width: 1
                    border.color: "#c9b28a"
                    Text {
                        id: clearFocusText
                        anchors.centerIn: parent
                        text: window.tr("退出聚焦", "Clear focus")
                        color: "#5d4226"
                        font.family: window.uiFont
                        font.pixelSize: window.px(12)
                    }
                    MouseArea {
                        id: clearFocusArea
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: { atlas.clearCorridorFocus(); legendPanel.overview(); }
                    }
                }
            }
        }
        }
    }

    Rectangle {
        id: attributionRect
        visible: !window.adaptive || window.sheet === "legend"
        z: window.adaptive ? 36 : 0
        anchors.left: parent.left
        anchors.bottom: timeline.top
        anchors.leftMargin: window.safeLeft + 18
        anchors.bottomMargin: window.adaptive ? 4 : 18
        width: Math.min((window.dockOpen || atlas.personActive) && !window.adaptive ? window.leftCardWidth : 610, window.safeWidth - 36)
        height: window.adaptive ? Math.min(window.room / 3, attribution.implicitHeight + 16) : attribution.implicitHeight + 16
        radius: 8
        color: "#d9f2e8d2"
        border.width: 1
        border.color: "#b59a70"

        MouseArea {
            anchors.fill: parent
            z: -1
            hoverEnabled: true
            acceptedButtons: Qt.AllButtons
            onWheel: (wheel) => { wheel.accepted = true }
        }

        PanelScroll {
            extent: attribution.implicitHeight + 16
            Text {
                id: attribution
                x: 10
                y: 8
                width: parent.width - 20
                verticalAlignment: Text.AlignVCenter
                TapHandler {
                    enabled: atlas.attribution.includes("OpenStreetMap")
                    onTapped: Qt.openUrlExternally("https://www.openstreetmap.org/copyright")
                }
                text: atlas.attribution
                color: "#5c4430"
                font.family: window.uiFont
                font.pixelSize: window.px(13)
                wrapMode: Text.WordWrap
            }
        }
    }


    Timeline {
        id: timeline
        objectName: "atlasTimeline"
        textSize: window.bodySize
        timelineFont: window.uiFont
        controller: atlas
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.leftMargin: window.adaptive ? window.safeLeft + 6 : 18
        anchors.rightMargin: window.adaptive ? window.safeRight + 6 : 18
        anchors.bottomMargin: window.adaptive ? window.safeBottom + 6 : 18
        compact: window.adaptive
    }

    Rectangle {
        visible: window.mapError.length > 0 || atlas.error.length > 0
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: timeline.top
        anchors.bottomMargin: 12
        width: Math.min(760, window.safeWidth - 40)
        height: errorText.implicitHeight + 20
        radius: 8
        color: "#e8bdb5"
        border.color: "#8f3b2d"

        Text {
            id: errorText
            anchors.fill: parent
            anchors.margins: 10
            text: window.mapError.length > 0 ? window.mapError : atlas.error
            color: "#4b1f18"
            font.family: window.uiFont
            font.pixelSize: window.bodySize
            wrapMode: Text.WordWrap
            verticalAlignment: Text.AlignVCenter
        }
    }

    ParallelAnimation {
        id: entrance
        NumberAnimation {
            target: titleCard
            property: "opacity"
            from: 0
            to: 1
            duration: 450
            easing.type: Easing.OutCubic
        }
        NumberAnimation {
            target: titleCard
            property: "scale"
            from: 0.96
            to: 1
            duration: 450
            easing.type: Easing.OutCubic
        }
    }

    Shortcut { sequence: "Left"; onActivated: atlas.stepNode(-1) }
    Shortcut { sequence: "Right"; onActivated: atlas.stepNode(1) }
    Shortcut { sequence: "Shift+Left"; onActivated: atlas.setYear(atlas.year - 10) }
    Shortcut { sequence: "Shift+Right"; onActivated: atlas.setYear(atlas.year + 10) }
    Shortcut { sequence: "Space"; onActivated: atlas.togglePlayback() }
    Shortcut {
        sequence: "Escape"
        onActivated: {
            if (window.sheet || window.layerPanelOpen || window.topicListOpen || window.quizMenuOpen
                || searchInput.activeFocus || searchInput.text) window.dismissMenus();
            else if (atlas.placeTraceActive) atlas.closePlaceTrace();
            else if (window.hasSelection) atlas.clearSelection();
            else if (window.showEvents) window.eventsCollapsed = true;
        }
    }
    Shortcut {
        sequence: "Ctrl+K"
        onActivated: searchInput.forceActiveFocus()
    }

    Component.onCompleted: {
        entrance.start();
        window.wasModernYear = atlas.year >= 1949;
        window.modernCameraPending = window.wasModernYear;
        if (window.wasModernYear)
            Qt.callLater(function() {
                window.modernCameraPending = false;
                window.focusModernChina();
            });
    }

    onWidthChanged: {
        viewportTimer.restart();
        if (map.loaded && window.wasModernYear && !window.milestoneSwitching)
            modernFocusTimer.restart();
    }

    onHeightChanged: {
        viewportTimer.restart();
        if (map.loaded && window.wasModernYear && !window.milestoneSwitching)
            modernFocusTimer.restart();
    }
}
