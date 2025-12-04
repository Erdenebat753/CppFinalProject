import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15

Item {
    id: player
    property string trailerUrl: ""
    property string thumbnailUrl: ""
    property string titleText: ""
    property real radius: 16
    property color fallbackColor: "#111827"
    property bool webLoadFailed: false

    Rectangle {
        anchors.fill: parent
        radius: player.radius
        color: player.fallbackColor
        clip: true

        Item {
            anchors.fill: parent
            Rectangle { anchors.fill: parent; color: player.fallbackColor }
            Image {
                anchors.centerIn: parent
                width: parent.width
                height: parent.height
                source: player.thumbnailUrl || ""
                fillMode: Image.PreserveAspectFit
                asynchronous: true
                cache: true
            }
            Rectangle { anchors.fill: parent; color: "#000000"; opacity: 0.25 }
            Column {
                anchors.horizontalCenter: parent.horizontalCenter
                anchors.bottom: parent.bottom
                anchors.bottomMargin: 12
                spacing: 8
                Text {
                    text: player.titleText
                    color: "white"
                    font.pixelSize: 16
                    wrapMode: Text.WordWrap
                    width: parent.width * 0.9
                    horizontalAlignment: Text.AlignHCenter
                }
                Button {
                    text: qsTr("Watch trailer")
                    visible: (player.trailerUrl && player.trailerUrl.length > 0)
                    onClicked: Qt.openUrlExternally(player.trailerUrl)
                }
            }
        }
    }
}
