import QtQuick

// Keep the map exposed on short screens. The sheets use the same content as desktop.
Row {
    id: tabs
    required property var labels
    required property string selected
    required property int textSize
    required property string family
    signal choose(string key)
    spacing: 4
    Repeater {
        model: tabs.labels
        Rectangle {
            required property var modelData
            width: Math.max(42, label.implicitWidth + 14)
            height: 36
            radius: 17
            color: tabs.selected === modelData.key ? "#9c2f24" : "#f7eed9"
            border.color: "#b59a70"
            Text {
                id: label
                anchors.centerIn: parent
                text: modelData.title
                font.family: tabs.family
                font.pixelSize: tabs.textSize
                color: tabs.selected === modelData.key ? "white" : "#4d3a28"
            }
            MouseArea {
                anchors.fill: parent
                onClicked: tabs.choose(modelData.key)
            }
        }
    }
}
