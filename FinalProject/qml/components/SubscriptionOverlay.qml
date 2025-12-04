import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15
import "../components" as Comp

Rectangle {
    id: overlay
    property bool visibleOverlay: false
    property var plansModel: []
    property int selectedPlanIndex: 0
    property string selectedPaymentMethod: "card"
    property var profileData: ({})
    property string userEmail: ""
    property alias paymentName: paymentNameField.text
    property alias paymentPhone: paymentPhoneField.text
    property alias paymentNote: paymentNoteField.text
    property string paymentError: ""
    signal closeRequested()
    signal payRequested()
    signal cancelRequested(string reason)

    anchors.fill: parent
    visible: visibleOverlay
    color: Qt.rgba(0, 0, 0, 0.65)
    z: 110

    MouseArea {
        anchors.fill: parent
        onClicked: {
            overlay.closeRequested()
        }
    }

    Rectangle {
        id: panel
        width: Math.min(parent.width - 80, 880)
        height: Math.min(parent.height - 80, 640)
        radius: 14
        color: "#0F172A"
        border.color: "#1E293B"
        anchors.centerIn: parent
        anchors.margins: 32
        clip: true

        Flickable {
            anchors.fill: parent
            contentWidth: width
            contentHeight: contentColumn.implicitHeight + 24
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

            ColumnLayout {
                id: contentColumn
                anchors.fill: parent
                anchors.margins: 32
                spacing: 12

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 10
                    Text { text: qsTr("구독 관리"); color: "white"; font.pixelSize: 18; font.bold: true; Layout.fillWidth: true }
                    Comp.StyledButton {
                        text: qsTr("닫기")
                        filled: false
                        Layout.preferredWidth: 90
                        onClicked: overlay.closeRequested()
                    }
                }
                Text {
                    text: profileData.subscription && profileData.subscription.planName ? profileData.subscription.planName : qsTr("구독이 없습니다")
                    color: "white"
                    font.pixelSize: 16
                    font.bold: true
                }
                Text {
                    text: profileData.subscription && profileData.subscription.priceMonth
                          ? qsTr("%1 /월 - %2").arg(profileData.subscription.priceMonth).arg(profileData.subscription.maxQuality || qsTr("HD"))
                          : qsTr("신청하려면 구독을 활성화하세요")
                    color: "#C7D1E5"
                    font.pixelSize: 13
                    wrapMode: Text.WordWrap
                    Layout.fillWidth: true
                }
                Text {
                    visible: !!(profileData.subscription && (profileData.subscription.startDate || profileData.subscription.endDate))
                    text: qsTr("시작: %1   종료: %2")
                          .arg(profileData.subscription ? profileData.subscription.startDate || qsTr("없음") : qsTr("없음"))
                          .arg(profileData.subscription ? profileData.subscription.endDate || qsTr("없음") : qsTr("없음"))
                    color: "#9FB3C8"
                    font.pixelSize: 12
                }

                Flow {
                    id: planFlow
                    Layout.fillWidth: true
                    spacing: 10
                    Repeater {
                        model: plansModel || []
                        delegate: Rectangle {
                            width: {
                                var available = planFlow.width > 0 ? planFlow.width : 960
                                var cardWidth = (available - planFlow.spacing * 2) / 3
                                return Math.max(220, cardWidth)
                            }
                            height: 110
                            radius: 10
                            color: index === overlay.selectedPlanIndex ? "#111C35" : "#0B1220"
                            border.color: index === overlay.selectedPlanIndex ? "#3B82F6" : "#1E293B"
                            ColumnLayout {
                                anchors.fill: parent
                                anchors.margins: 12
                                spacing: 4
                                RowLayout {
                                    Layout.fillWidth: true
                                    Text { text: modelData.name; color: "white"; font.pixelSize: 15; font.bold: true; Layout.fillWidth: true }
                                    Text { text: qsTr("$%1").arg(modelData.priceMonth || 0); color: "#9FB3C8"; font.pixelSize: 13 }
                                }
                                Text {
                                    text: qsTr("%1일 - 프로필 %2개 - %3").arg(modelData.durationDays || 30).arg(modelData.maxProfiles || 1).arg(modelData.maxQuality || "HD")
                                    color: "#9FB3C8"
                                    font.pixelSize: 12
                                }
                                Text {
                                    text: index === overlay.selectedPlanIndex ? qsTr("선택됨") : qsTr("선택")
                                    color: index === overlay.selectedPlanIndex ? "#A5B4FC" : "#64748B"
                                    font.pixelSize: 12
                                }
                            }
                            MouseArea { anchors.fill: parent; onClicked: overlay.selectedPlanIndex = index }
                        }
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 8
                    Repeater {
                        model: [
                            { key: "card", label: qsTr("카드") },
                            { key: "carrier", label: qsTr("휴대폰 결제") }
                        ]
                        delegate: Rectangle {
                            Layout.fillWidth: true
                            Layout.preferredHeight: 44
                            radius: 10
                            color: modelData.key === overlay.selectedPaymentMethod ? "#1E293B" : "#0B1220"
                            border.color: modelData.key === overlay.selectedPaymentMethod ? "#3B82F6" : "#1E293B"
                            RowLayout {
                                anchors.fill: parent
                                anchors.margins: 12
                                spacing: 8
                                Rectangle {
                                    width: 12; height: 12; radius: 6
                                    color: modelData.key === overlay.selectedPaymentMethod ? "#3B82F6" : "#475569"
                                    border.color: "#1E293B"
                                }
                                Text { text: modelData.label; color: "white"; font.pixelSize: 13; Layout.fillWidth: true }
                                Text { text: modelData.key === "card" ? qsTr("카드 결제") : qsTr("통신사 결제"); color: "#94A3B8"; font.pixelSize: 11 }
                            }
                            MouseArea { anchors.fill: parent; onClicked: overlay.selectedPaymentMethod = modelData.key }
                        }
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 8
                    Item { Layout.fillWidth: true }
                    Comp.StyledButton {
                        text: qsTr("바로 결제")
                        Layout.preferredWidth: 200
                        onClicked: overlay.payRequested()
                    }
                    Text { id: overlayStatus; color: "#A5B4FC"; font.pixelSize: 12; wrapMode: Text.WordWrap; Layout.fillWidth: true }
                }

                Rectangle { Layout.fillWidth: true; height: 1; color: "#1E293B"; opacity: 0.6 }

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 8
                    Text { text: qsTr("구독 취소"); color: "white"; font.pixelSize: 14; font.bold: true }
                    Text { text: qsTr("구독을 즉시 해지합니다. 다음 결제는 청구되지 않습니다."); color: "#94A3B8"; font.pixelSize: 12; wrapMode: Text.WordWrap }
                    ComboBox {
                        id: cancelReasonCombo
                        Layout.fillWidth: true
                        model: [qsTr("가격이 비싸요"), qsTr("콘텐츠가 부족해요"), qsTr("잠시 쉬고 싶어요"), qsTr("기타")]
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 8
                        Comp.StyledButton {
                            text: qsTr("즉시 취소")
                            Layout.preferredWidth: 150
                            onClicked: overlay.cancelRequested(cancelReasonCombo.currentText || "")
                        }
                        Item { Layout.fillWidth: true }
                    }
                    Text { id: cancelStatus; color: "#FCA5A5"; font.pixelSize: 12; wrapMode: Text.WordWrap; Layout.fillWidth: true }
                }
            }
        }
    }
}
