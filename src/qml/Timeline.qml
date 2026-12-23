import QtQuick

Item {
    id: root

    property var controller: null
    property string timelineFont: Qt.platform.os === "ios" || Qt.platform.os === "osx" ? "PingFang SC" : "Microsoft YaHei"
    property int textSize: 14
    property bool compact: false
    height: compact ? 80 : 128

    property var bands: controller.timelineBands
    property real viewStart: 0
    property real viewEnd: 1
    readonly property real minSpan: 1 / 16
    readonly property real trackX: 18
    readonly property real trackY: compact ? 40 : 74
    readonly property real trackHeight: compact ? 34 : 44
    readonly property real trackWidth: Math.max(10, width - trackX * 2)
    property var metrics: computeMetrics()
    readonly property real playheadProgress: progressForYear(controller.year)
    readonly property real playheadScreenX: {
        const span = Math.max(1e-9, viewEnd - viewStart);
        return (playheadProgress - viewStart) / span * trackArea.width;
    }
    readonly property bool playheadVisible: playheadScreenX >= -4 && playheadScreenX <= trackArea.width + 4

    function clampValue(v, lo, hi) {
        return Math.max(lo, Math.min(hi, v));
    }

    function computeMetrics() {
        const b = bands || [];
        const weights = [];
        const offsets = [];
        let total = 0;
        for (let i = 0; i < b.length; ++i) {
            const w = Math.max(b[i].toYear - b[i].fromYear, 60);
            weights.push(w);
            offsets.push(total);
            total += w;
        }
        return { weights: weights, offsets: offsets, total: total || 1, bands: b };
    }

    function bandIndexForYear(year) {
        const b = bands || [];
        for (let i = b.length - 1; i >= 0; --i) {
            if (year >= b[i].fromYear)
                return i;
        }
        return 0;
    }

    function bandProgress(i, year) {
        const b = bands[i];
        if (!b)
            return 0;
        const m = metrics;
        const duration = Math.max(1, b.toYear - b.fromYear);
        const local = clampValue((year - b.fromYear) / duration, 0, 1);
        return (m.offsets[i] + local * m.weights[i]) / m.total;
    }

    function progressForYear(year) {
        if (!bands || bands.length === 0)
            return 0;
        return bandProgress(bandIndexForYear(year), year);
    }

    function yearForProgress(p) {
        const b = bands || [];
        const m = metrics;
        if (b.length === 0)
            return controller.minYear;
        p = clampValue(p, 0, 0.999999);
        let idx = b.length - 1;
        while (idx > 0 && m.offsets[idx] / m.total > p)
            --idx;
        const band = b[idx];
        const weightFraction = m.weights[idx] / m.total;
        const local = weightFraction > 0 ? (p - m.offsets[idx] / m.total) / weightFraction : 0;
        return Math.round(band.fromYear + clampValue(local, 0, 1) * (band.toYear - band.fromYear));
    }

    function yearInBandX(i, year, width) {
        const b = (bands || [])[i];
        if (!b)
            return -1;
        const m = metrics;
        const duration = Math.max(1, b.toYear - b.fromYear);
        const local = clampValue((year - b.fromYear) / duration, 0, 1);
        const p = (m.offsets[i] + local * m.weights[i]) / m.total;
        return (p - viewStart) / Math.max(1e-9, viewEnd - viewStart) * width;
    }

    function revealYear() {
        const p = progressForYear(controller.year);
        if (p < viewStart || p > viewEnd) {
            const span = viewEnd - viewStart;
            const nextStart = clampValue(p - span / 2, 0, 1 - span);
            viewStart = nextStart;
            viewEnd = nextStart + span;
        }
    }

    function scrubTo(x) {
        const span = viewEnd - viewStart;
        const p = viewStart + clampValue(x / Math.max(1, trackArea.width), 0, 1) * span;
        controller.setYear(yearForProgress(p));
    }

    Connections {
        target: controller
        function onYearChanged() {
            root.revealYear();
        }
    }

    onTextSizeChanged: track.requestPaint()
    onTimelineFontChanged: track.requestPaint()
    onViewStartChanged: track.requestPaint()
    onViewEndChanged: track.requestPaint()
    onMetricsChanged: track.requestPaint()
    Component.onCompleted: track.requestPaint()

    Rectangle {
        id: background
        anchors.fill: parent
        radius: 12
        color: "#eef2e8d2"
        border.width: 1
        border.color: "#b59a70"
    }

    MouseArea {
        anchors.fill: parent
        hoverEnabled: true
        acceptedButtons: Qt.AllButtons
        onWheel: (wheel) => { wheel.accepted = true }
    }

    // Transport controls.
    Rectangle {
        id: playButton
        x: 18
        y: root.compact ? 4 : 10
        width: 36
        height: 32
        radius: 16
        color: playArea.pressed ? "#c9b28a" : "#e2d3b5"
        // Draw the transport glyphs so iOS and Windows do not select different
        // Unicode or emoji fonts for the same play button.
        Canvas {
            id: playGlyph
            anchors.centerIn: parent
            width: 18
            height: 18
            visible: !controller.playing
            onPaint: {
                const ctx = getContext("2d");
                ctx.reset();
                ctx.fillStyle = "#4d3a28";
                ctx.beginPath();
                ctx.moveTo(4, 2);
                ctx.lineTo(15, 9);
                ctx.lineTo(4, 16);
                ctx.closePath();
                ctx.fill();
            }
        }
        Row {
            anchors.centerIn: parent
            spacing: 4
            visible: controller.playing
            Repeater {
                model: 2
                Rectangle {
                    width: 4
                    height: 15
                    radius: 1
                    color: "#4d3a28"
                }
            }
        }
        MouseArea {
            id: playArea
            objectName: "timelinePlayArea"
            anchors.fill: parent
            onClicked: controller.togglePlayback()
        }
    }

    Rectangle {
        id: speedButton
        x: 60
        y: root.compact ? 4 : 10
        width: 48
        height: 32
        radius: 16
        color: speedArea.pressed ? "#c9b28a" : "#e2d3b5"
        Text {
            anchors.centerIn: parent
            text: controller.playSpeed + "×"
            color: "#4d3a28"
            font.family: root.timelineFont
            font.pixelSize: root.textSize
        }
        MouseArea {
            id: speedArea
            objectName: "timelineSpeedArea"
            anchors.fill: parent
            onClicked: controller.cyclePlaySpeed()
        }
    }

    Text {
        x: 120
        y: 21
        visible: controller.territoryOnly && !root.compact
        text: "仅版图节点"
        color: "#6a4a2d"
        font.family: root.timelineFont
        font.pixelSize: root.textSize - 1
    }

    Item {
        id: trackArea
        x: root.trackX
        y: root.trackY
        width: root.trackWidth
        height: root.trackHeight
        clip: true

        Canvas {
            id: track
            anchors.fill: parent
            onPaint: {
                const ctx = getContext("2d");
                ctx.reset();
                ctx.clearRect(0, 0, width, height);
                const b = root.bands || [];
                const m = root.metrics;
                const span = Math.max(1e-9, root.viewEnd - root.viewStart);
                ctx.save();
                ctx.beginPath();
                ctx.rect(0, 0, width, height);
                ctx.clip();
                for (let i = 0; i < b.length; ++i) {
                    const p0 = m.offsets[i] / m.total;
                    const p1 = (m.offsets[i] + m.weights[i]) / m.total;
                    const x0 = (p0 - root.viewStart) / span * width;
                    const x1 = (p1 - root.viewStart) / span * width;
                    if (x1 < 0 || x0 > width)
                        continue;
                    ctx.fillStyle = b[i].tint || "#b6a58a";
                    ctx.fillRect(x0, 0, Math.max(1, x1 - x0), height);
                    ctx.strokeStyle = "rgba(60, 38, 20, 0.35)";
                    ctx.lineWidth = 1;
                    ctx.beginPath();
                    ctx.moveTo(x0 + 0.5, 0);
                    ctx.lineTo(x0 + 0.5, height);
                    ctx.stroke();
                    if (x1 - x0 > Math.max(34, b[i].title.length * root.textSize + 4)) {
                        ctx.fillStyle = "#f4ead4";
                        ctx.font = "bold " + root.textSize + "px '" + root.timelineFont + "'";
                        ctx.textAlign = "center";
                        ctx.textBaseline = "middle";
                        ctx.fillText(b[i].title, (x0 + x1) / 2, (height - 6) / 2);
                    }
                    const phases = b[i].phaseYears || [];
                    ctx.strokeStyle = "rgba(60, 38, 20, 0.55)";
                    ctx.lineWidth = 1;
                    for (let j = 0; j < phases.length; ++j) {
                        const x = root.yearInBandX(i, phases[j], width);
                        if (x < 0 || x > width)
                            continue;
                        ctx.beginPath();
                        ctx.moveTo(x, height - 9);
                        ctx.lineTo(x, height);
                        ctx.stroke();
                    }
                    const events = b[i].eventYears || [];
                    ctx.fillStyle = "#b23a2a";
                    for (let k = 0; k < events.length; ++k) {
                        const ex = root.yearInBandX(i, events[k], width);
                        if (ex < 0 || ex > width)
                            continue;
                        ctx.beginPath();
                        ctx.arc(ex, height - 5, 1.6, 0, Math.PI * 2);
                        ctx.fill();
                    }
                }
                if (root.viewEnd - root.viewStart < 0.999999) {
                    ctx.fillStyle = "#6b4a2c";
                    ctx.fillRect(0, 0, 4, height);
                    ctx.fillRect(width - 4, 0, 4, height);
                }
                ctx.restore();
            }
        }

        Rectangle {
            id: playhead
            visible: root.playheadVisible
            x: root.playheadScreenX - width / 2
            y: -3
            width: 2
            height: root.trackHeight + 6
            color: "#3c2415"
            Behavior on x {
                enabled: controller.playing
                NumberAnimation { duration: 180; easing.type: Easing.OutCubic }
            }
        }

        Rectangle {
            visible: root.playheadVisible
            x: root.playheadScreenX - width / 2
            y: root.trackHeight - 6
            width: 11
            height: 11
            radius: 6
            color: "#3c2415"
            border.color: "#f4ead2"
            border.width: 1
            Behavior on x {
                enabled: controller.playing
                NumberAnimation { duration: 180; easing.type: Easing.OutCubic }
            }
        }

        MouseArea {
            id: trackMouse
            objectName: "timelineTrackMouse"
            anchors.fill: parent
            hoverEnabled: true
            acceptedButtons: Qt.LeftButton
            property string dragMode: "none"
            property real pressX: 0
            property real pressStart: 0
            property real pressEnd: 0

            onPressed: (mouse) => {
                pressX = mouse.x;
                pressStart = root.viewStart;
                pressEnd = root.viewEnd;
                const zoomed = root.viewEnd - root.viewStart < 0.999999;
                if (zoomed && mouse.x <= 14)
                    dragMode = "left";
                else if (zoomed && mouse.x >= width - 14)
                    dragMode = "right";
                else {
                    dragMode = "scrub";
                    root.scrubTo(mouse.x);
                }
            }
            onPositionChanged: (mouse) => {
                if (!pressed || dragMode === "none")
                    return;
                const span = root.viewEnd - root.viewStart;
                const dx = (mouse.x - pressX) / Math.max(1, width) * span;
                if (dragMode === "left") {
                    const nextStart = Math.max(0, Math.min(pressEnd - root.minSpan, pressStart + dx));
                    root.viewStart = nextStart;
                    root.viewEnd = pressEnd;
                } else if (dragMode === "right") {
                    const nextEnd = Math.min(1, Math.max(pressStart + root.minSpan, pressEnd + dx));
                    root.viewStart = pressStart;
                    root.viewEnd = nextEnd;
                } else if (dragMode === "scrub") {
                    root.scrubTo(mouse.x);
                }
            }
            onReleased: dragMode = "none"
            onDoubleClicked: {
                root.viewStart = 0;
                root.viewEnd = 1;
            }
            onWheel: (wheel) => {
                const span = root.viewEnd - root.viewStart;
                const factor = wheel.angleDelta.y > 0 ? 0.8 : 1.25;
                const nextSpan = Math.max(root.minSpan, Math.min(1, span * factor));
                const anchor = wheel.x / Math.max(1, width);
                const anchorProgress = root.viewStart + anchor * span;
                const nextStart = Math.max(0, Math.min(1 - nextSpan, anchorProgress - anchor * nextSpan));
                root.viewStart = nextStart;
                root.viewEnd = nextStart + nextSpan;
                wheel.accepted = true;
            }
        }

        // Two fingers zoom the historical range around their initial midpoint.
        // A single finger keeps the existing scrub behavior above.
        PinchHandler {
            id: timelinePinch
            objectName: "timelinePinch"
            target: null
            property real startViewStart: 0
            property real startViewEnd: 1
            property real startAnchorProgress: 0
            property real accumulatedScale: 1

            onActiveChanged: {
                if (active) {
                    startViewStart = root.viewStart;
                    startViewEnd = root.viewEnd;
                    const widthNow = Math.max(1, trackArea.width);
                    startAnchorProgress = root.viewStart
                        + centroid.position.x / widthNow * (root.viewEnd - root.viewStart);
                    accumulatedScale = 1;
                }
            }
            onScaleChanged: (delta) => {
                if (!active) return;
                accumulatedScale *= delta;
                const startSpan = startViewEnd - startViewStart;
                const nextSpan = Math.max(root.minSpan, Math.min(1,
                    startSpan / Math.max(0.001, accumulatedScale)));
                const widthNow = Math.max(1, trackArea.width);
                const anchor = centroid.position.x / widthNow;
                const nextStart = Math.max(0, Math.min(1 - nextSpan,
                    startAnchorProgress - anchor * nextSpan));
                root.viewStart = nextStart;
                root.viewEnd = nextStart + nextSpan;
            }
        }
    }

    // Preserve the current dynasty when there is no room for the full era name.
    Text {
        visible: root.compact && !bubble.visible
        x: speedButton.x + speedButton.width + 4
        y: 4
        height: 32
        width: Math.max(0, prevButton.x - x - 4)
        text: controller.dynastyTitle
        font.family: root.timelineFont
        font.pixelSize: root.textSize
        font.bold: true
        color: "#6a3924"
        verticalAlignment: Text.AlignVCenter
        horizontalAlignment: Text.AlignHCenter
        elide: Text.ElideRight
    }

    // Year bubble above the playhead.
    Rectangle {
        id: bubble
        objectName: "timelineYearBubble"
        visible: !root.compact || width + 276 <= root.width
        y: root.compact ? 8 : 46
        width: bubbleText.implicitWidth + 20
        height: 24
        radius: 12
        color: "#f7eed9"
        border.width: 1
        border.color: "#b59a70"
        x: root.compact ? (root.width - width - 40) / 2 : Math.max(6, Math.min(root.width - width - 6,
                               root.trackX + root.playheadScreenX - width / 2))
        Behavior on x {
            enabled: controller.playing
            NumberAnimation { duration: 180; easing.type: Easing.OutCubic }
        }
        Text {
            id: bubbleText
            anchors.centerIn: parent
            text: controller.yearLabel
                  + (controller.eraLabel && controller.eraLabel.length > 0 ? " · " + controller.eraLabel : "")
            color: "#3d2a1a"
            font.family: root.timelineFont
            font.pixelSize: root.textSize
        }
    }

    Rectangle {
        id: prevButton
        anchors.right: yearInputBox.left
        anchors.rightMargin: 4
        y: root.compact ? 4 : 10
        width: 28
        height: 32
        radius: 16
        color: prevArea.pressed ? "#c9b28a" : "#e2d3b5"
        Text {
            anchors.centerIn: parent
            text: "‹"
            color: "#4d3a28"
            font.family: root.timelineFont
            font.pixelSize: root.textSize + 6
        }
        MouseArea {
            id: prevArea
            anchors.fill: parent
            onClicked: controller.stepNode(-1)
        }
    }

    Rectangle {
        id: yearInputBox
        objectName: "timelineYearInputBox"
        anchors.right: nextButton.left
        anchors.rightMargin: 4
        y: root.compact ? 4 : 10
        width: 68
        height: 32
        radius: 8
        color: "#f7eed9"
        border.width: 1
        border.color: "#b59a70"
        TextInput {
            id: yearInput
            anchors.fill: parent
            horizontalAlignment: TextInput.AlignHCenter
            verticalAlignment: TextInput.AlignVCenter
            Component.onCompleted: text = String(controller.year)
            color: "#3d2a1a"
            font.family: root.timelineFont
            font.pixelSize: root.textSize
            selectByMouse: true
            validator: IntValidator { bottom: controller.minYear; top: controller.maxYear }
            onAccepted: {
                const y = parseInt(text);
                if (!isNaN(y))
                    controller.setYear(y);
                text = String(controller.year);
                focus = false;
            }
            onActiveFocusChanged: {
                if (!activeFocus)
                    text = String(controller.year);
            }
            Connections {
                target: controller
                function onYearChanged() {
                    if (!yearInput.activeFocus)
                        yearInput.text = String(controller.year);
                }
            }
        }
    }

    Rectangle {
        id: nextButton
        anchors.right: parent.right
        anchors.rightMargin: 18
        y: root.compact ? 4 : 10
        width: 28
        height: 32
        radius: 16
        color: nextArea.pressed ? "#c9b28a" : "#e2d3b5"
        Text {
            anchors.centerIn: parent
            text: "›"
            color: "#4d3a28"
            font.family: root.timelineFont
            font.pixelSize: root.textSize + 6
        }
        MouseArea {
            id: nextArea
            anchors.fill: parent
            onClicked: controller.stepNode(1)
        }
    }

    onWidthChanged: track.requestPaint()
    onHeightChanged: track.requestPaint()
}
