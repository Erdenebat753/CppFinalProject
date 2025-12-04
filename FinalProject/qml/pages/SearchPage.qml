import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15
import "../components"

Flickable {
    id: searchPage
    property var resultsModel: []
    property string queryText: ""
    property var playHandler: null
    property string userEmail: ""

    contentWidth: width
    contentHeight: contentColumn.implicitHeight + 24
    clip: true
    boundsBehavior: Flickable.StopAtBounds
    ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

    Column {
        id: contentColumn
        width: Math.min(parent.width - 48, 1120)
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.top: parent.top
        anchors.topMargin: 24
        spacing: 16

        Text {
            text: queryText && queryText.length > 0 ? qsTr("Search results for \"%1\"").arg(queryText) : qsTr("Search")
            color: "white"
            font.pixelSize: 24
            font.bold: true
        }

        Flow {
            width: parent.width
            spacing: 16
            Repeater {
                model: resultsModel || []
                delegate: MediaCard {
                    card: modelData || ({})
                    width: 180
                    height: 320
                    onClicked: {
                        if (playHandler && card && card.videoUrl) {
                            playHandler(card.videoUrl, card.title || "")
                        }
                    }
                }
            }
        }

        Text {
            text: qsTr("No results found.")
            color: "#9FB3C8"
            visible: (resultsModel || []).length === 0
            font.pixelSize: 14
        }
    }

    onResultsModelChanged: {
        if (userEmail && userEmail.length > 0 && queryText && queryText.trim().length > 0) {
            backend.recordSearch(userEmail, queryText.trim())
        }
    }
}
