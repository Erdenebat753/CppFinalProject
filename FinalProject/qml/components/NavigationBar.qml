import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15

Rectangle {
    id: navigationBar
    property string currentPage: ""
    property bool showAdmin: false
    signal goHome()
    signal openSeries()
    signal openMovies()
    signal openMyList()
    signal openProfile()
    signal openAdmin()
    signal openChat()
    signal searchRequested(string query)
    color: Qt.rgba(0, 0, 0, 0.85)
    height: 72
    implicitHeight: height
    anchors.left: parent ? parent.left : undefined
    anchors.right: parent ? parent.right : undefined

    RowLayout {
        anchors.fill: parent
        anchors.margins: 32
        spacing: 28

        Label {
            id: brandLabel
            text: qsTr("NEBULA")
            color: "white"
            font.pixelSize: 22
            font.bold: true
            font.letterSpacing: 6
            Layout.alignment: Qt.AlignVCenter
            MouseArea {
                anchors.fill: parent
                onClicked: navigationBar.goHome()
            }
        }

        Repeater {
            model: [
                { key: "home", label: qsTr("홈") },
                { key: "series", label: qsTr("시리즈") },
                { key: "movies", label: qsTr("영화") },
                { key: "mylist", label: qsTr("내 목록") },
                { key: "chat", label: qsTr("챗봇") },
                { key: "admin", label: qsTr("관리자 대시보드") }
            ]
            delegate: Rectangle {
                color: "transparent"
                radius: 10
                implicitWidth: labelRow.implicitWidth + 20
                implicitHeight: Math.max(32, labelRow.implicitHeight + 10)
                Layout.preferredWidth: visible ? implicitWidth : 0
                Layout.preferredHeight: visible ? implicitHeight : 0
                Layout.alignment: Qt.AlignVCenter
                visible: modelData.key === "admin" ? navigationBar.showAdmin : true

                Rectangle {
                    anchors.fill: parent
                    radius: 10
                    color: Qt.rgba(1, 1, 1, 0.06)
                    visible: navigationBar.currentPage === modelData.key
                    border.color: "#4F46E5"
                    border.width: 2
                }

                Row {
                    id: labelRow
                    anchors.centerIn: parent
                    spacing: 4
                    Text {
                        text: modelData.label
                        color: (navigationBar.currentPage === modelData.key) ? "white" : "#ECEFF1"
                        font.weight: Font.DemiBold
                        opacity: 0.95
                    }
                }
                MouseArea {
                    anchors.fill: parent
                    cursorShape: Qt.PointingHandCursor
                    onClicked: {
                        if (modelData.key === "home") navigationBar.goHome()
                        else if (modelData.key === "series") navigationBar.openSeries()
                        else if (modelData.key === "movies") navigationBar.openMovies()
                        else if (modelData.key === "mylist") navigationBar.openMyList()
                        else if (modelData.key === "chat") navigationBar.openChat()
                        else if (modelData.key === "admin") navigationBar.openAdmin()
                    }
                }
            }
        }

        Item {
            Layout.fillWidth: true
        }

        Item { width: 12 } // small spacer before profile/search

        TextField {
            id: searchField
            placeholderText: qsTr("검색")
            Layout.preferredWidth: 220
            color: "white"
            inputMethodHints: Qt.ImhNoPredictiveText
            background: Rectangle {
                color: Qt.rgba(1, 1, 1, 0.08)
                radius: 18
                border.color: Qt.rgba(1, 1, 1, 0.2)
            }
            onAccepted: {
                if (text && text.trim().length > 0) {
                    navigationBar.searchRequested(text.trim())
                }
            }
        }

        Button {
            id: profileButton
            text: qsTr("프로필")
            padding: 10
            font.bold: true
            background: Rectangle {
                radius: 18
                color: Qt.rgba(1, 1, 1, 0.12)
            }
            contentItem: Text {
                text: profileButton.text
                color: "white"
                font.bold: true
                horizontalAlignment: Text.AlignHCenter
                verticalAlignment: Text.AlignVCenter
            }
            onClicked: navigationBar.openProfile()
        }
    }
}
