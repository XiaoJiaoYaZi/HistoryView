import QtQuick

Flickable {
    required property real extent
    anchors.fill: parent
    contentWidth: width
    contentHeight: extent
    boundsBehavior: Flickable.StopAtBounds
    clip: true
    interactive: contentHeight > height
    onVisibleChanged: if (!visible) contentY = 0
}
