import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15
import "../components"

Item {
    id: moviesPage
    property var categoriesModel: []
    property string userEmail: ""
    property var selectedItem: ({})
    property bool showDetails: false
    property string actionStatus: ""
    property var playHandler: null
    property var recommendedModel: []

    function loadRecommendations() {
        if (!userEmail || userEmail.length === 0) {
            recommendedModel = []
            return
        }
        recommendedModel = backend.listRecommendations(userEmail) || []
    }

    function filteredCategories() {
        const result = []
        const list = categoriesModel || []
        for (let i = 0; i < list.length; i++) {
            const cat = list[i] || {}
            const items = (cat.items || []).filter(function(it) {
                const t = (it.type || "").toLowerCase()
                return t === "" || t === "movie"
            })
            if (items.length > 0) {
                result.push({ name: cat.name, items: items })
            }
        }
        return result
    }

    Component.onCompleted: loadRecommendations()
    onUserEmailChanged: loadRecommendations()

    Flickable {
        id: contentArea
        anchors.fill: parent
        contentWidth: width
        contentHeight: contentColumn.implicitHeight + 32
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        interactive: !showDetails

        Column {
            id: contentColumn
            width: parent.width
            spacing: 24
            property int horizontalPadding: 32
            anchors.top: parent.top
            anchors.topMargin: 24

            Rectangle {
                width: parent.width
                height: 60
                color: "transparent"
                RowLayout {
                    anchors.fill: parent
                    anchors.margins: contentColumn.horizontalPadding
                    spacing: 12
                    Text {
                        text: qsTr("Movies")
                        color: "white"
                        font.pixelSize: 28
                        font.bold: true
                        Layout.fillWidth: true
                    }
                }
            }

            // 추천 섹션
            Column {
                visible: (recommendedModel || []).length > 0
                width: contentColumn.width
                spacing: 12
                anchors.horizontalCenter: parent.horizontalCenter

                Item {
                    width: parent.width - contentColumn.horizontalPadding * 2
                    height: titleLabelRec.implicitHeight
                    anchors.horizontalCenter: parent.horizontalCenter
                    Text {
                        id: titleLabelRec
                        text: qsTr("추천")
                        color: "white"
                        font.pixelSize: 20
                        font.bold: true
                    }
                }

                ListView {
                    width: parent.width - contentColumn.horizontalPadding * 2
                    height: 280
                    anchors.horizontalCenter: parent.horizontalCenter
                    orientation: ListView.Horizontal
                    spacing: 12
                    model: recommendedModel
                    clip: true
                    boundsBehavior: Flickable.StopAtBounds
                    delegate: MediaCard {
                        width: 150
                        height: 280
                        card: modelData || ({})
                        onClicked: {
                            selectedItem = modelData || ({})
                            actionStatus = ""
                            showDetails = true
                        }
                    }
                }
            }

            Repeater {
                model: filteredCategories()
                delegate: Column {
                    width: contentColumn.width
                    spacing: 12
                    property var category: modelData || ({})

                    Item {
                        width: parent.width - contentColumn.horizontalPadding * 2
                        height: titleLabel.implicitHeight
                        anchors.horizontalCenter: parent.horizontalCenter

                        Text {
                            id: titleLabel
                            text: category.name || ""
                            color: "white"
                            font.pixelSize: 20
                            font.bold: true
                            anchors.left: parent.left
                        }
                    }

                    ListView {
                        width: parent.width - contentColumn.horizontalPadding * 2
                        height: 320
                        anchors.horizontalCenter: parent.horizontalCenter
                        spacing: 16
                        orientation: ListView.Horizontal
                        model: category.items || []
                        clip: true
                        boundsBehavior: Flickable.StopAtBounds
                        delegate: MediaCard {
                            card: modelData || ({})
                            onClicked: {
                                selectedItem = modelData || ({})
                                actionStatus = ""
                                showDetails = true
                            }
                        }
                    }
                }
            }
        }
    }

    Rectangle {
        anchors.fill: parent
        visible: showDetails
        color: Qt.rgba(0, 0, 0, 0.8)
        z: 10

        Rectangle {
            id: detailCardMovies
            anchors.fill: parent
            anchors.margins: 24
            radius: 16
            color: "#0F172A"
            border.color: "#1E293B"
            border.width: 1
            z: 11

            Flickable {
                anchors.fill: parent
                contentWidth: width
                contentHeight: detailColumn.implicitHeight + 32
                clip: true
                boundsBehavior: Flickable.StopAtBounds

                Column {
                    id: detailColumn
                    width: Math.min(parent.width - 40, 1100)
                    x: (parent.width - width) / 2
                    spacing: 16
                    anchors.top: parent.top
                    anchors.topMargin: 16

                    Row {
                        width: parent.width
                        spacing: 12
                        Text {
                            text: selectedItem.title || ""
                            color: "white"
                            font.pixelSize: 28
                            font.bold: true
                            wrapMode: Text.WordWrap
                            elide: Text.ElideRight
                            width: parent.width - closeButton.width - 16
                        }
                        StyledButton {
                            id: closeButton
                            text: qsTr("Close")
                            onClicked: showDetails = false
                        }
                    }

                    Row {
                        width: parent.width
                        spacing: 12
                        Rectangle {
                            width: Math.min(320, parent.width * 0.32)
                            height: 360
                            radius: 12
                            color: "transparent"
                            clip: true
                            Image {
                                anchors.fill: parent
                                source: selectedItem.thumbnailUrl || ""
                                fillMode: Image.PreserveAspectFit
                                asynchronous: true
                                cache: true
                            }
                        }

                        Column {
                            width: parent.width - Math.min(340, parent.width * 0.33) - 12
                            spacing: 10

                            Text {
                                text: selectedItem.description || qsTr("No description available.")
                                color: "#E5E7EB"
                                font.pixelSize: 15
                                wrapMode: Text.WordWrap
                                width: parent.width
                            }

                            Row {
                                spacing: 10
                                StyledButton {
                                    text: qsTr("▶ 재생")
                                    width: 110
                                    enabled: !!playHandler
                                    onClicked: {
                                        if (playHandler && selectedItem) {
                                            playHandler(selectedItem.videoUrl || "", selectedItem.title || "")
                                        }
                                    }
                                }
                                StyledButton {
                                    text: qsTr("➕ 내 목록")
                                    enabled: !!(userEmail && userEmail.length > 0)
                                    width: 130
                                    onClicked: {
                                        const resp = backend.addToMyList(userEmail, selectedItem.title || "")
                                        actionStatus = resp.message || ""
                                    }
                                }
                                StyledButton {
                                    text: qsTr("🎬 트레일러")
                                    enabled: !!(selectedItem && selectedItem.trailerUrl && selectedItem.trailerUrl.length > 0)
                                    width: 140
                                    onClicked: Qt.openUrlExternally(selectedItem.trailerUrl)
                                }
                            }
                        }
                    }

                    Text {
                        text: actionStatus
                        color: "#A5B4FC"
                        font.pixelSize: 12
                        width: parent.width
                        horizontalAlignment: Text.AlignRight
                        wrapMode: Text.WordWrap
                    }
                }
            }
        }
    }
}
