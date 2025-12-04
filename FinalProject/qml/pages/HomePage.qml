import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15
import "../components"

Item {
    id: homePage
    property var heroItem: ({})
    property var categoriesModel: []
    property var selectedItem: ({})
    property bool showDetails: false
    readonly property bool isSeries: !!(selectedItem && selectedItem.type && selectedItem.type.toLowerCase && selectedItem.type.toLowerCase().trim() === "series")
    property string userEmail: ""
    property string actionStatus: ""
    property var playHandler: null
    property var episodesModel: []
    property var seasonsModel: []
    property int selectedSeason: -1
    property var filteredEpisodes: []
    property var recommendedModel: []

    function updateSeasons() {
        var seasons = []
        var seen = {}
        for (var i = 0; i < (episodesModel || []).length; i++) {
            var s = episodesModel[i].season || 0
            if (!seen[s]) {
                seasons.push({ label: qsTr("시즌 %1").arg(s), value: s })
                seen[s] = true
            }
        }
        seasonsModel = seasons
        if (seasons.length > 0) {
            selectedSeason = seasons[0].value
        } else {
            selectedSeason = -1
        }
        updateFilteredEpisodes()
    }

    function updateFilteredEpisodes() {
        if (selectedSeason === -1) {
            filteredEpisodes = episodesModel || []
            return
        }
        filteredEpisodes = (episodesModel || []).filter(function(ep) { return ep.season === selectedSeason })
    }

    function loadRecommendations() {
        if (!userEmail || userEmail.length === 0) {
            recommendedModel = []
            return
        }
        recommendedModel = backend.listRecommendations(userEmail) || []
    }

    onUserEmailChanged: loadRecommendations()
    Component.onCompleted: loadRecommendations()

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
            spacing: 32
            property int horizontalPadding: 32

            HeroBanner {
                width: Math.max(0, contentColumn.width - contentColumn.horizontalPadding * 2)
                anchors.horizontalCenter: parent.horizontalCenter
                heroItem: homePage.heroItem
            }

            // 異붿쿇 ?뱀뀡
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
                    height: 300
                    anchors.horizontalCenter: parent.horizontalCenter
                    orientation: ListView.Horizontal
                    spacing: 14
                    model: recommendedModel
                    clip: true
                    boundsBehavior: Flickable.StopAtBounds
                    delegate: MediaCard {
                        width: 160
                        height: 300
                        card: modelData || ({})
                        onClicked: {
                            const item = modelData || ({})
                            homePage.selectedItem = item
                            homePage.actionStatus = ""
                            const isSeriesItem = (item.type || "").trim().toLowerCase() === "series"
                            homePage.episodesModel = isSeriesItem ? backend.listEpisodes(item.id || -1) || [] : []
                            if (isSeriesItem) {
                                homePage.updateSeasons()
                            } else {
                                homePage.seasonsModel = []
                                homePage.filteredEpisodes = []
                            }
                            homePage.showDetails = true
                        }
                    }
                }
            }

            Repeater {
                model: homePage.categoriesModel || []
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

                        Text {
                            text: qsTr("모두 보기")
                            color: "#90CAF9"
                            anchors.right: parent.right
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
                                const item = modelData || ({})
                                homePage.selectedItem = item
                                homePage.actionStatus = ""
                                const isSeriesItem = (item.type || "").trim().toLowerCase() === "series"
                                homePage.episodesModel = isSeriesItem ? backend.listEpisodes(item.id || -1) || [] : []
                                if (isSeriesItem) {
                                    homePage.updateSeasons()
                                } else {
                                    homePage.seasonsModel = []
                                    homePage.filteredEpisodes = []
                                }
                                homePage.showDetails = true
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
            id: detailCard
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
                contentHeight: detailColumn.implicitHeight + 40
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
                            text: qsTr("닫기")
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
                                text: selectedItem.description || qsTr("설명이 없습니다.")
                                color: "#E5E7EB"
                                font.pixelSize: 15
                                wrapMode: Text.WordWrap
                                width: parent.width
                            }

                            Row {
                                spacing: 10
                                StyledButton {
                                    text: qsTr("재생")
                                    width: 110
                                    enabled: !!playHandler
                                    onClicked: {
                                        if (playHandler && selectedItem) {
                                            playHandler(selectedItem.videoUrl || "", selectedItem.title || "")
                                        }
                                    }
                                }
                                StyledButton {
                                    text: qsTr("내 목록")
                                    enabled: !!(userEmail && userEmail.length > 0)
                                    width: 130
                                    onClicked: {
                                        const resp = backend.addToMyList(userEmail, selectedItem.title || "")
                                        actionStatus = resp.message || ""
                                    }
                                }
                                StyledButton {
                                    text: qsTr("트레일러")
                                    enabled: !!(selectedItem && selectedItem.trailerUrl && selectedItem.trailerUrl.length > 0)
                                    width: 140
                                    onClicked: Qt.openUrlExternally(selectedItem.trailerUrl)
                                }
                            }
                        }
                    }

                    Row {
                        width: parent.width
                        spacing: 10
                        visible: isSeries && seasonsModel && seasonsModel.length > 0
                        Text { text: qsTr("시즌"); color: "#C7D1E5"; font.pixelSize: 12 }
                        ComboBox {
                            id: seasonCombo
                            Layout.preferredWidth: 160
                            model: seasonsModel
                            textRole: "label"
                            onCurrentIndexChanged: {
                                if (currentIndex >= 0 && currentIndex < seasonsModel.length) {
                                    selectedSeason = seasonsModel[currentIndex].value
                                    updateFilteredEpisodes()
                                }
                            }
                        }
                        Item { Layout.fillWidth: true }
                    }

                    Loader {
                        width: parent.width
                        active: isSeries
                        sourceComponent: isSeries ? (filteredEpisodes && filteredEpisodes.length > 0 ? episodesListComponent : emptyEpisodesComponent) : undefined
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

    Component {
        id: emptyEpisodesComponent
        Rectangle {
            color: "#0B1220"
            radius: 10
            border.color: "#1E293B"
            height: 120
            width: parent ? parent.width : 0
            ColumnLayout {
                anchors.fill: parent
                anchors.margins: 12
                spacing: 6
                Text { text: qsTr("에피소드가 없습니다"); color: "white"; font.pixelSize: 16; font.bold: true }
                Text {
                    text: qsTr("에피소드를 추가하면 여기 표시됩니다.")
                    color: "#9FB3C8"
                    font.pixelSize: 12
                    wrapMode: Text.WordWrap
                    Layout.fillWidth: true
                }
            }
        }
    }

    Component {
        id: episodesListComponent
        ListView {
            width: parent ? parent.width : 0
            height: 320
            clip: true
            model: filteredEpisodes
            spacing: 6
            delegate: Rectangle {
                width: parent ? parent.width : 0
                height: 74
                radius: 10
                color: index % 2 === 0 ? "#0B1220" : "#0E1525"
                border.color: "#1E293B"
                RowLayout {
                    anchors.fill: parent
                    anchors.margins: 10
                    spacing: 10
                    Rectangle {
                        width: 110
                        Layout.preferredHeight: 62
                        radius: 8
                        color: "#111827"
                        border.color: "#1E293B"
                        clip: true
                        Image {
                            id: epImage
                            anchors.fill: parent
                            fillMode: Image.PreserveAspectCrop
                            asynchronous: true
                            cache: true
                            smooth: true
                            source: (modelData.stillImage && modelData.stillImage.length > 0)
                                    ? modelData.stillImage
                                    : (selectedItem.thumbnailUrl || "")
                            onStatusChanged: {
                                if (status === Image.Error && selectedItem.thumbnailUrl && selectedItem.thumbnailUrl.length > 0) {
                                    source = selectedItem.thumbnailUrl
                                }
                            }
                        }
                        Rectangle {
                            anchors.fill: parent
                            radius: 8
                            color: "#0B1220"
                            opacity: epImage.status === Image.Ready ? 0 : 0.6
                            Column {
                                anchors.centerIn: parent
                                spacing: 2
                                Text {
                                    text: qsTr("이미지 없음")
                                    color: "#C7D1E5"
                                    font.pixelSize: 10
                                    visible: epImage.status !== Image.Ready
                                }
                            }
                        }
                    }
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 2
                        Text {
                            text: qsTr("시즌 %1 · 에피소드 %2  %3").arg(modelData.season || 0).arg(modelData.episode || 0).arg(modelData.name || "")
                            color: "white"
                            font.pixelSize: 14
                            font.bold: true
                            elide: Text.ElideRight
                        }
                        Text {
                            text: modelData.overview || qsTr("줄거리가 없습니다.")
                            color: "#C7D1E5"
                            font.pixelSize: 12
                            wrapMode: Text.WordWrap
                            Layout.fillWidth: true
                            maximumLineCount: 2
                        }
                        Text {
                            text: qsTr("%1 - %2분").arg(modelData.airDate || qsTr("미정")).arg(modelData.runtime || 0)
                            color: "#9FB3C8"
                            font.pixelSize: 11
                        }
                    }
                }
            }
        }
    }
}
