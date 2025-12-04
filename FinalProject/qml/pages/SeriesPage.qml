import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15
import "../components"

Item {
    id: seriesPage
    property var categoriesModel: []
    property string userEmail: ""
    property var selectedItem: ({})
    property bool showDetails: false
    property string actionStatus: ""
    property var playHandler: null
    property var episodesModel: []
    property var seasonsModel: []
    property int selectedSeason: -1
    property var filteredEpisodes: []
    property var recommendedModel: []

    readonly property bool isSeries: (
        (((selectedItem && selectedItem.type) ? selectedItem.type.trim().toLowerCase() : "") === "series") ||
        ((episodesModel && episodesModel.length > 0))
    )

    onSelectedItemChanged: {
        if (selectedItem && selectedItem.id) {
            episodesModel = backend.listEpisodes(selectedItem.id) || []
            updateSeasons()
            console.log("[SeriesPage] selected", selectedItem.id, "episodes", (episodesModel || []).length)
        } else {
            episodesModel = []
            seasonsModel = []
            filteredEpisodes = []
            selectedSeason = -1
        }
    }

    function updateSeasons() {
        var seasons = []
        var seen = {}
        for (var i = 0; i < (episodesModel || []).length; i++) {
            var s = episodesModel[i].season || 0
            if (!seen[s]) {
                seasons.push({ label: qsTr("\uc2dc\uc98c %1").arg(s), value: s })
                seen[s] = true
            }
        }
        seasonsModel = seasons
        if (seasons.length > 0) {
            selectedSeason = Number(seasons[0].value)
        } else {
            selectedSeason = -1
        }
        updateFilteredEpisodes()
        console.log("[SeriesPage] seasons", seasons.length, "selectedSeason", selectedSeason)
    }

    function updateFilteredEpisodes() {
        if (selectedSeason === -1) {
            filteredEpisodes = episodesModel || []
            return
        }
        filteredEpisodes = (episodesModel || []).filter(function(ep) { return ep.season == selectedSeason })
        console.log("[SeriesPage] filtered episodes", (filteredEpisodes || []).length, "for season", selectedSeason)
    }

    function filteredCategories() {
        const result = []
        const list = categoriesModel || []
        for (let i = 0; i < list.length; i++) {
            const cat = list[i] || {}
            const items = (cat.items || []).filter(function(it) {
                const t = (it.type || "").trim().toLowerCase()
                return t === "series"
            })
            if (items.length > 0) {
                result.push({ name: cat.name, items: items })
            }
        }
        return result
    }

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
                        text: qsTr("\uc2dc\ub9ac\uc988")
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
                        text: qsTr("\ucd94\ucc9c")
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
                            episodesModel = backend.listEpisodes(selectedItem.id || -1) || []
                            updateSeasons()
                            showDetails = true
                            console.log("[SeriesPage] open detail for", selectedItem.id)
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
                                const isSeriesItem = (selectedItem.type || "").trim().toLowerCase() === "series"
                                if (isSeriesItem) {
                                    episodesModel = backend.listEpisodes(selectedItem.id || -1) || []
                                    updateSeasons()
                                } else {
                                    episodesModel = []
                                    seasonsModel = []
                                    filteredEpisodes = []
                                    selectedSeason = -1
                                }
                                showDetails = true
                                console.log("[SeriesPage] open detail for", selectedItem.id, "isSeries", isSeriesItem)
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
            id: detailCardSeries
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
                            text: qsTr("\ub2eb\uae30")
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
                                text: selectedItem.description || qsTr("\uc124\uba85\uc774 \uc5c6\uc2b5\ub2c8\ub2e4.")
                                color: "#E5E7EB"
                                font.pixelSize: 15
                                wrapMode: Text.WordWrap
                                width: parent.width
                            }

                            Row {
                                spacing: 10
                                StyledButton {
                                    text: qsTr("\uc7ac\uc0dd")
                                    width: 110
                                    enabled: !!playHandler
                                    onClicked: {
                                        if (playHandler && selectedItem) {
                                            playHandler(selectedItem.videoUrl || "", selectedItem.title || "")
                                        }
                                    }
                                }
                                StyledButton {
                                    text: qsTr("\ub0b4 \ubaa9\ub85d")
                                    enabled: !!(userEmail && userEmail.length > 0)
                                    width: 130
                                    onClicked: {
                                        const resp = backend.addToMyList(userEmail, selectedItem.title || "")
                                        actionStatus = resp.message || ""
                                    }
                                }
                                StyledButton {
                                    text: qsTr("\ud2b8\ub808\uc77c\ub7ec")
                                    enabled: !!(selectedItem && selectedItem.trailerUrl && selectedItem.trailerUrl.length > 0)
                                    width: 140
                                    onClicked: Qt.openUrlExternally(selectedItem.trailerUrl)
                                }
                            }
                        }
                    }

                    Rectangle {
                        width: parent.width
                        // Ensure the block is visible even with few items
                        height: Math.max(220, Math.min((filteredEpisodes ? filteredEpisodes.length : 0) * 82 + 80, 520))
                        radius: 12
                        color: "#0B1220"
                        border.color: "#1E293B"
                        border.width: 1
                        anchors.horizontalCenter: parent.horizontalCenter
                        ColumnLayout {
                            id: contentLayout
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.margins: 12
                            spacing: 8

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 10
                                Text {
                                    text: qsTr("\uc5d0\ud53c\uc18c\ub4dc")
                                    color: "#C7D1E5"
                                    font.pixelSize: 14
                                    font.bold: true
                                }
                                Item { Layout.fillWidth: true }
                            }

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 10
                                visible: seasonsModel && seasonsModel.length > 0
                                Text {
                                text: qsTr("\uc2dc\uc98c")
                                color: "#C7D1E5"
                                font.pixelSize: 12
                                }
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
                                id: episodesLoader
                                Layout.fillWidth: true
                                Layout.preferredHeight: Math.max(220, Math.min((filteredEpisodes ? filteredEpisodes.length : 0) * 82 + 80, 520))
                                active: true
                                sourceComponent: (filteredEpisodes && filteredEpisodes.length > 0)
                                                  ? episodesListComponent
                                                  : emptyEpisodesComponent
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

    Component {
        id: emptyEpisodesComponent
        Rectangle {
            color: "#0B1220"
            radius: 10
            border.color: "#1E293B"
            height: 120
            implicitHeight: height
            width: parent ? parent.width : 0
            ColumnLayout {
                anchors.fill: parent
                anchors.margins: 12
                spacing: 6
                Text { text: qsTr("\uc5d0\ud53c\uc18c\ub4dc\uac00 \uc5c6\uc2b5\ub2c8\ub2e4"); color: "white"; font.pixelSize: 16; font.bold: true }
                Text {
                    text: qsTr("\uc5d0\ud53c\uc18c\ub4dc\ub97c \ucd94\uac00\ud558\uba74 \uc5ec\uae30 \ud45c\uc2dc\ub429\ub2c8\ub2e4.")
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
        Item {
            width: parent ? parent.width : 0
            implicitHeight: listColumn.implicitHeight

            Column {
                id: listColumn
                width: parent.width
                spacing: 6
                Repeater {
                    model: filteredEpisodes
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
                                            text: qsTr("\uc774\ubbf8\uc9c0 \uc5c6\uc74c")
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
                                    text: qsTr("\uc2dc\uc98c %1 \ubc88 \uc5d0\ud53c\uc18c\ub4dc %2  %3").arg(modelData.season || 0).arg(modelData.episode || 0).arg(modelData.name || "")
                                    color: "white"
                                    font.pixelSize: 14
                                    font.bold: true
                                    elide: Text.ElideRight
                                }
                                Text {
                                    text: modelData.overview || qsTr("\uc8fc\ub7fc\uc774 \uc5c6\uc2b5\ub2c8\ub2e4.")
                                    color: "#C7D1E5"
                                    font.pixelSize: 12
                                    wrapMode: Text.WordWrap
                                    Layout.fillWidth: true
                                    maximumLineCount: 2
                                }
                                Text {
                                    text: qsTr("%1 - %2\ubd84").arg(modelData.airDate || qsTr("\ubbf8\uc815")).arg(modelData.runtime || 0)
                                    color: "#9FB3C8"
                                    font.pixelSize: 11
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}
