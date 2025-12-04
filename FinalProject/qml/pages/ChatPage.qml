import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15

import "../components"

Page {
    id: chatPage
    property var categoriesModel
    property var playHandler
    property string userText: ""
    property string statusText: ""
    property bool loading: false
    property string assistantText: ""
    property var recommendations: []

    function sendPrompt() {
        if (!userText || userText.trim() === "")
            return
        statusText = "\uc694\uc57d\uc744 \ubcf4\ub0b4\ub294 \uc911..."
        loading = true
        const res = backend.recommendMovies(userText.trim())
        loading = false
        if (!res || res.success !== true) {
            statusText = res && res.message ? res.message : "\uc694\uc57d\uc774 \uc2e4\ud328\ud588\uc2b5\ub2c8\ub2e4."
            assistantText = ""
            recommendations = []
            return
        }
        statusText = res.message || "\uc644\ub8cc"
        assistantText = res.assistantText || ""
        recommendations = res.items || []
    }

    function clearPrompt() {
        userText = ""
        statusText = ""
        assistantText = ""
        recommendations = []
    }

    title: "\ucc57\ubd07"

    RowLayout {
        anchors.fill: parent
        anchors.margins: 24
        spacing: 16

        // \uc785\ub825 \uc601\uc5ed
        Rectangle {
            Layout.fillWidth: true
            Layout.fillHeight: true
            color: "#0f1624"
            radius: 12
            border.color: "#1f2a3d"
            border.width: 1

            ColumnLayout {
                anchors.fill: parent
                anchors.margins: 16
                spacing: 12

                Label {
                    text: "\uc9c0\uae08 \uc5b4\ub5a4 \uac78 \ubcf4\uace0 \uc2f6\ub098\uc694?"
                    font.pixelSize: 18
                    font.weight: Font.DemiBold
                    color: "#f3f5fa"
                }

                TextArea {
                    id: promptInput
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    placeholderText: "\uae30\ubd84, \uc7a5\ub974, \uc18d\ub3c4, \uc5b8\uc5b4 \ub4f1\uc744 \uc801\uc5b4\uc8fc\uc138\uc694."
                    wrapMode: TextArea.Wrap
                    text: userText
                    onTextChanged: userText = text
                    color: "#f3f5fa"
                    placeholderTextColor: "#6b7280"
                    font.pixelSize: 14
                    background: Rectangle {
                        color: "#0b111d"
                        radius: 8
                        border.color: "#1f2a3d"
                        border.width: 1
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 8

                    StyledButton {
                        text: "\uc804\uc1a1"
                        Layout.fillWidth: true
                        enabled: !loading
                        onClicked: sendPrompt()
                    }

                    StyledButton {
                        text: "\uc9c0\uc6b0\uae30"
                        Layout.preferredWidth: 100
                        onClicked: clearPrompt()
                    }
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 6

                    Label {
                        visible: statusText !== ""
                        text: statusText
                        color: "#c7d2fe"
                        font.pixelSize: 13
                        wrapMode: Label.WordWrap
                    }

                    BusyIndicator {
                        visible: loading
                        running: loading
                        implicitWidth: 24
                        implicitHeight: 24
                    }

                    Label {
                        visible: assistantText !== ""
                        text: assistantText
                        color: "#e5e7eb"
                        font.pixelSize: 14
                        wrapMode: Label.WordWrap
                    }
                }
            }
        }

        // \ucd94\ucc9c \uc601\uc5ed
        Rectangle {
            Layout.preferredWidth: 360
            Layout.fillHeight: true
            color: "#0f1624"
            radius: 12
            border.color: "#1f2a3d"
            border.width: 1

            ColumnLayout {
                anchors.fill: parent
                anchors.margins: 12
                spacing: 8

                Label {
                    text: "\ucd94\ucc9c \uacb0\uacfc"
                    font.pixelSize: 16
                    font.weight: Font.DemiBold
                    color: "#f3f5fa"
                }

                ListView {
                    id: recList
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    model: recommendations
                    spacing: 10
                    clip: true

                    delegate: Rectangle {
                        width: recList.width
                        height: 140
                        radius: 10
                        color: "#111827"
                        border.color: "#1f2a3d"
                        border.width: 1

                        RowLayout {
                            anchors.fill: parent
                            anchors.margins: 10
                            spacing: 10

                            Item {
                                Layout.preferredWidth: 90
                                Layout.preferredHeight: 120
                                clip: true

                                Image {
                                    id: thumb
                                    anchors.fill: parent
                                    fillMode: Image.PreserveAspectCrop
                                    source: modelData && modelData.thumbnailUrl && modelData.thumbnailUrl !== "" ?
                                                modelData.thumbnailUrl :
                                                (modelData && modelData.title ? Qt.resolvedUrl("../images/placeholder.png") : "")
                                }

                                Rectangle {
                                    anchors.fill: parent
                                    color: "transparent"
                                    border.color: "#1f2a3d"
                                    border.width: 1
                                }

                                Label {
                                    visible: !thumb.source || thumb.source === ""
                                    anchors.centerIn: parent
                                    text: "\uc774\ubbf8\uc9c0 \uc5c6\uc74c"
                                    color: "#9ca3af"
                                    font.pixelSize: 12
                                }
                            }

                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 4

                                Label {
                                    text: modelData && modelData.title ? modelData.title : "\uc81c\ubaa9 \uc5c6\uc74c"
                                    font.pixelSize: 15
                                    font.weight: Font.DemiBold
                                    color: "#f3f5fa"
                                    elide: Label.ElideRight
                                }

                                Label {
                                    text: (modelData && modelData.year ? modelData.year + " · " : "") +
                                          (modelData && modelData.duration ? modelData.duration : "")
                                    color: "#cbd5e1"
                                    font.pixelSize: 13
                                }

                                Label {
                                    visible: !!(modelData && modelData.reason && modelData.reason !== "")
                                    text: modelData && modelData.reason ? modelData.reason : ""
                                    color: "#e5e7eb"
                                    font.pixelSize: 13
                                    wrapMode: Label.WordWrap
                                    maximumLineCount: 2
                                }

                                RowLayout {
                                    spacing: 8

                                    StyledButton {
                                        text: "\uc7ac\uc0dd"
                                        onClicked: {
                                            if (typeof playHandler === "function")
                                                playHandler(modelData.videoUrl || "", modelData.id || "", modelData.title || "")
                                        }
                                    }
                                }
                            }
                        }
                    }

                    footer: Label {
                        visible: recList.count === 0
                        text: "\uc544\uc9c1 \ucd94\ucc9c\uc774 \uc5c6\uc2b5\ub2c8\ub2e4"
                        color: "#9ca3af"
                        font.pixelSize: 13
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                        height: 40
                        width: recList.width
                    }
                }
            }
        }
    }
}
