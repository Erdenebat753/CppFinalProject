import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15
import "../components" as Comp
import "../components" as Subs

Rectangle {
    id: profilePage
    property string userEmail: ""
    property var profileData: ({})
    property int activeProfileId: -1
    property var plansModel: ([])
    property int selectedPlanIndex: 0
    property string selectedPaymentMethod: "card"
    property bool autoRenew: true
    property bool demoCancelled: false
    property bool subscriptionOverlayVisible: false
    property string cancelReason: "too_expensive"
    property bool paymentOverlayVisible: false
    property string paymentName: ""
    property string paymentPhone: ""
    property string paymentNote: ""
    property string paymentError: ""
    property string statusMessageText: ""

    color: "#0B0F1A"
    gradient: Gradient {
        GradientStop { position: 0.0; color: "#0F172A" }
        GradientStop { position: 1.0; color: "#0B0F1A" }
    }

    function refreshProfile() {
        if (!userEmail || userEmail.trim() === "")
            return
        profileData = backend.userProfile(userEmail)
        activeProfileId = profileData.activeProfileId || -1
        demoCancelled = false
    }

    function loadPlans() {
        plansModel = backend.listPlans()
        if (plansModel && plansModel.length > 0) {
            selectedPlanIndex = 0
        }
    }

    onUserEmailChanged: {
        refreshProfile()
        loadPlans()
    }
    Component.onCompleted: {
        refreshProfile()
        loadPlans()
    }

    Flickable {
        anchors.fill: parent
        contentWidth: width
        contentHeight: contentColumn.implicitHeight + 32
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

        ColumnLayout {
            id: contentColumn
            width: Math.min(parent.width - 48, 1080)
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.top: parent.top
            anchors.topMargin: 24
            spacing: 18

            // Header
            RowLayout {
                Layout.fillWidth: true
                spacing: 14

                Rectangle {
                    width: 72; height: 72; radius: 36
                    color: "#111827"
                    border.color: "#1E293B"
                    Image {
                        anchors.fill: parent
                        fillMode: Image.PreserveAspectFit
                        source: (profileData.profiles && profileData.profiles.length > 0 && profileData.profiles[0].avatarUrl) ? profileData.profiles[0].avatarUrl : ""
                        visible: source !== ""
                    }
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 6
                    Text { text: qsTr("프로필"); color: "white"; font.pixelSize: 26; font.bold: true }
                    Text { text: userEmail || qsTr("알 수 없는 사용자"); color: "#9FB3C8"; font.pixelSize: 14 }
                    RowLayout {
                        spacing: 8
                        Rectangle {
                            height: 26; radius: 13; color: "#0F172A"; border.color: "#1E293B"
                            Text { anchors.centerIn: parent; text: qsTr("역할: %1").arg(profileData.user ? profileData.user.role : "user"); color: "#C7D1E5"; font.pixelSize: 12 }
                        }
                        Rectangle {
                            height: 26; radius: 13; color: "#0F172A"; border.color: "#1E293B"
                            Text { anchors.centerIn: parent; text: qsTr("생성일: %1").arg(profileData.user ? profileData.user.createdAt : qsTr("없음")); color: "#C7D1E5"; font.pixelSize: 12 }
                        }
                    }
                }

                Comp.StyledButton {
                    text: qsTr("새로고침")
                    filled: false
                    Layout.preferredWidth: 110
                    onClicked: refreshProfile()
                }
                Comp.StyledButton {
                    text: qsTr("구독 관리")
                    Layout.preferredWidth: 110
                    onClicked: {
                        if (!plansModel || plansModel.length === 0) {
                            statusMessageText = qsTr("현재 이용 가능한 요금제가 없습니다.")
                            return
                        }
                        paymentName = profileData.user && profileData.user.email ? profileData.user.email : userEmail
                        paymentPhone = ""
                        paymentNote = ""
                        paymentError = ""
                        subscriptionOverlayVisible = true
                    }
                }
            }

            Text {
                id: statusMessageLabel
                visible: statusMessageText !== ""
                text: statusMessageText
                color: "#A5B4FC"
                font.pixelSize: 12
                wrapMode: Text.WordWrap
                Layout.fillWidth: true
            }

            // Stats row
            RowLayout {
                Layout.fillWidth: true
                spacing: 12
                Repeater {
                    model: [
                        { title: qsTr("프로필"), value: (profileData.counts && profileData.counts.profiles) || 0 },
                        { title: qsTr("시청 기록"), value: (profileData.counts && profileData.counts.history) || 0 },
                        { title: qsTr("내 목록"), value: (profileData.counts && profileData.counts.myList) || 0 }
                    ]
                    delegate: Rectangle {
                        Layout.fillWidth: true
                        Layout.preferredHeight: 90
                        radius: 12
                        color: "#0F172A"
                        border.color: "#1E293B"
                        Column {
                            anchors.fill: parent
                            anchors.margins: 12
                            spacing: 6
                            Text { text: modelData.title; color: "#9FB3C8"; font.pixelSize: 12 }
                            Text { text: modelData.value; color: "white"; font.pixelSize: 24; font.bold: true }
                        }
                    }
                }
            }

            // Main grid
            GridLayout {
                id: mainGrid
                Layout.fillWidth: true
                columns: contentColumn.width > 960 ? 2 : 1
                columnSpacing: 16
                rowSpacing: 16

                // 구독 카드
                // ?? ??? ??????? ??
                Item { Layout.fillWidth: true; Layout.columnSpan: mainGrid.columns; height: 0 }

// Profiles
                Rectangle {
                    Layout.fillWidth: true
                    radius: 12
                    color: "#0F172A"
                    border.color: "#1E293B"
                    implicitHeight: profilesColumn.implicitHeight + 40
                ColumnLayout {
                    id: profilesColumn
                    anchors.fill: parent
                    anchors.margins: 20
                    spacing: 10
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 10
                        Text { text: qsTr("프로필"); color: "white"; font.pixelSize: 18; font.bold: true }
                        Item { Layout.fillWidth: true }
                        Text {
                            color: "#94A3B8"; font.pixelSize: 12
                            text: {
                                const max = (profileData.subscription && profileData.subscription.maxProfiles) ? profileData.subscription.maxProfiles : 1
                                const active = (profileData.profiles || []).filter(p => p.isActive).length
                                return qsTr("%1 / %2").arg(active).arg(max)
                            }
                        }
                    }

                    // Add profile form
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 8
                        TextField {
                            id: newProfileName
                            Layout.fillWidth: true
                            placeholderText: qsTr("프로필 이름")
                        }
                        CheckBox {
                            id: newProfileKid
                            text: qsTr("아동용")
                        }
                        Comp.StyledButton {
                            text: qsTr("추가")
                            Layout.preferredWidth: 80
                            onClicked: {
                                const name = (newProfileName.text || "").trim()
                                const max = (profileData.subscription && profileData.subscription.maxProfiles) ? profileData.subscription.maxProfiles : 1
                                const active = (profileData.profiles || []).filter(p => p.isActive).length
                                if (name.length === 0) {
                                    profileStatus.text = qsTr("이름을 입력하세요.")
                                    return
                                }
                                if (active >= max) {
                                    profileStatus.text = qsTr("플랜에 허용된 프로필 수를 초과했습니다.")
                                    return
                                }
                                const resp = backend.saveProfile(profilePage.userEmail, 0, name, "", newProfileKid.checked)
                                if (resp && resp.success) {
                                    profileStatus.text = qsTr("프로필이 추가되었습니다.")
                                    newProfileName.text = ""
                                    newProfileKid.checked = false
                                    refreshProfile()
                                } else {
                                    profileStatus.text = resp && resp.message ? resp.message : qsTr("프로필 추가에 실패했습니다.")
                                }
                            }
                        }
                    }
                    Text { id: profileStatus; color: "#A5B4FC"; font.pixelSize: 12; wrapMode: Text.WordWrap; Layout.fillWidth: true }

                    ListView {
                        id: profilesList
                        Layout.fillWidth: true
                        Layout.preferredHeight: 180
                        clip: true
                        model: profileData.profiles || []
                        delegate: Rectangle {
                            width: parent ? parent.width : profilesList.width
                            height: 56
                            radius: 8
                            color: index % 2 === 0 ? "#0B1220" : "#0E1525"
                            border.color: "#1E293B"
                            RowLayout {
                                anchors.fill: parent
                                anchors.margins: 10
                                spacing: 10
                                Rectangle {
                                    width: 32; height: 32; radius: 16
                                    color: (modelData.avatarUrl && modelData.avatarUrl !== "") ? "#1E293B" : "#111827"
                                    border.color: "#1E293B"
                                    Image {
                                        anchors.fill: parent
                                        fillMode: Image.PreserveAspectCrop
                                        source: modelData.avatarUrl || ""
                                        visible: (modelData.avatarUrl && modelData.avatarUrl !== "")
                                    }
                                }
                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: 2
                                    Text { text: modelData.name || ""; color: "white"; font.pixelSize: 14; font.bold: true }
                                    Text {
                                        text: (modelData.isKid ? qsTr("아동용") : qsTr("일반")) + " \u2022 " + (modelData.createdAt || "")
                                        color: "#9FB3C8"
                                        font.pixelSize: 11
                                        elide: Text.ElideRight
                                    }
                                }
                                Rectangle {
                                    width: 14; height: 14; radius: 7
                                    color: (modelData.id === activeProfileId) ? "#3B82F6" : "transparent"
                                    border.color: "#3B82F6"
                                }
                                Comp.StyledButton {
                                    text: modelData.id === activeProfileId ? qsTr("현재") : qsTr("사용")
                                    Layout.preferredWidth: 70
                            filled: modelData.id !== activeProfileId
                            onClicked: {
                                if (modelData.id !== activeProfileId) {
                                    const resp = backend.setActiveProfile(profilePage.userEmail, modelData.id)
                                    if (resp && resp.success) {
                                        activeProfileId = modelData.id
                                        refreshProfile()
                                        if (typeof homePage !== "undefined" && homePage.loadRecommendations)
                                            homePage.loadRecommendations()
                                        if (typeof myListPage !== "undefined" && myListPage.refreshList)
                                            myListPage.refreshList()
                                        if (typeof moviesPage !== "undefined" && moviesPage.loadRecommendations)
                                            moviesPage.loadRecommendations()
                                    } else {
                                        profileStatus.text = resp && resp.message ? resp.message : qsTr("활성 프로필 설정 실패")
                                    }
                                }
                            }
                                }
                            }
                        }
                        footer: Component {
                                Text {
                                    text: qsTr("프로필이 없습니다.")
                                    color: "#9FB3C8"
                                    horizontalAlignment: Text.AlignHCenter
                                    width: profilesList.width
                                    visible: profilesList.count === 0
                                }
                            }
                        }
                    }
                }

                // 내 목록
                Rectangle {
                    Layout.fillWidth: true
                    radius: 12
                    color: "#0F172A"
                    border.color: "#1E293B"
                    implicitHeight: myListColumn.implicitHeight + 40
                    ColumnLayout {
                        id: myListColumn
                        anchors.fill: parent
                        anchors.margins: 20
                        spacing: 10
                        Text { text: qsTr("내 목록"); color: "white"; font.pixelSize: 18; font.bold: true }
                        ListView {
                            id: myListView
                            Layout.fillWidth: true
                            Layout.preferredHeight: 200
                            model: profileData.myList || []
                            clip: true
                            delegate: Rectangle {
                                width: parent ? parent.width : myListView.width
                                height: 68
                                radius: 8
                                color: index % 2 === 0 ? "#0B1220" : "#0E1525"
                                border.color: "#1E293B"
                                RowLayout {
                                    anchors.fill: parent
                                    anchors.margins: 10
                                    spacing: 10
                                    Rectangle {
                                        width: 68; height: 46; radius: 8
                                        color: modelData.accentColor || "#1E293B"
                                        Image {
                                            anchors.fill: parent
                                            fillMode: Image.PreserveAspectCrop
                                            source: modelData.thumbnailUrl || ""
                                            visible: (modelData.thumbnailUrl && modelData.thumbnailUrl !== "")
                                        }
                                    }
                                    ColumnLayout {
                                        Layout.fillWidth: true
                                        spacing: 2
                                        Text { text: modelData.title || ""; color: "white"; font.pixelSize: 14; font.bold: true; elide: Text.ElideRight }
                                        Text { text: qsTr("%1분").arg(modelData.runtime || 0); color: "#9FB3C8"; font.pixelSize: 11 }
                                        Text { text: qsTr("%1 추가됨").arg(modelData.addedAt || ""); color: "#7587A8"; font.pixelSize: 11 }
                                    }
                                }
                            }
                            footer: Component {
                                Text {
                                    text: qsTr("저장된 컨텐츠가 없습니다.")
                                    color: "#9FB3C8"
                                    horizontalAlignment: Text.AlignHCenter
                                    width: myListView.width
                                    visible: myListView.count === 0
                                }
                            }
                        }
                    }
                }

                // 시청 기록
                Rectangle {
                    Layout.fillWidth: true
                    radius: 12
                    color: "#0F172A"
                    border.color: "#1E293B"
                    implicitHeight: historyColumn.implicitHeight + 40
                    ColumnLayout {
                        id: historyColumn
                        anchors.fill: parent
                        anchors.margins: 20
                        spacing: 10
                        Text { text: qsTr("시청 기록"); color: "white"; font.pixelSize: 18; font.bold: true }
                        ListView {
                            id: historyList
                            Layout.fillWidth: true
                            Layout.preferredHeight: 200
                            model: profileData.history || []
                            clip: true
                            delegate: Rectangle {
                                width: parent ? parent.width : historyList.width
                                height: 68
                                radius: 8
                                color: index % 2 === 0 ? "#0B1220" : "#0E1525"
                                border.color: "#1E293B"
                                RowLayout {
                                    anchors.fill: parent
                                    anchors.margins: 10
                                    spacing: 10
                                    Rectangle {
                                        width: 62; height: 46; radius: 8
                                        color: "#111827"
                                        Image {
                                            anchors.fill: parent
                                            fillMode: Image.PreserveAspectCrop
                                            source: modelData.thumbnailUrl || ""
                                            visible: (modelData.thumbnailUrl && modelData.thumbnailUrl !== "")
                                        }
                                    }
                                    ColumnLayout {
                                        Layout.fillWidth: true
                                        spacing: 2
                                        Text { text: modelData.title || ""; color: "white"; font.pixelSize: 14; font.bold: true; elide: Text.ElideRight }
                                        Text {
                                            text: qsTr("진행 %1 / %2분").arg(Math.floor((modelData.positionSec || 0) / 60)).arg(modelData.runtime || 0)
                                            color: "#9FB3C8"
                                            font.pixelSize: 11
                                        }
                                        Text {
                                            text: (modelData.finished ? qsTr("완료") : qsTr("시청 중")) + " \u2022 " + (modelData.updatedAt || "")
                                            color: modelData.finished ? "#86EFAC" : "#FACC15"
                                            font.pixelSize: 11
                                        }
                                    }
                                }
                            }
                            footer: Component {
                                Text {
                                    text: qsTr("시청 기록이 없습니다.")
                                    color: "#9FB3C8"
                                    horizontalAlignment: Text.AlignHCenter
                                    width: historyList.width
                                    visible: historyList.count === 0
                                }
                            }
                        }
                    }
                }
            }
        }
    }

    // Subscription overlay
    Rectangle {
        anchors.fill: parent
        visible: subscriptionOverlayVisible
        color: Qt.rgba(0, 0, 0, 0.65)
        z: 110

        MouseArea {
            anchors.fill: parent
            onClicked: {
                subscriptionOverlayVisible = false
            }
        }

        Rectangle {
            id: subscriptionPanel
            width: Math.min(parent.width - 80, 880)
            height: Math.min(parent.height - 80, 640)
            radius: 14
            color: "#0F172A"
            border.color: "#1E293B"
            anchors.centerIn: parent
            anchors.margins: 20
            clip: true

            Flickable {
                anchors.fill: parent
                contentWidth: width
                contentHeight: subOverlayColumn.implicitHeight + 24
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

                ColumnLayout {
                    id: subOverlayColumn
                    width: parent.width
                    anchors.horizontalCenter: parent.horizontalCenter
                    anchors.margins: 22
                    spacing: 12

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 10
                        Text { text: qsTr("구독 관리"); color: "white"; font.pixelSize: 18; font.bold: true; Layout.fillWidth: true }
                        Comp.StyledButton {
                            text: qsTr("닫기")
                            filled: false
                            Layout.preferredWidth: 90
                            onClicked: subscriptionOverlayVisible = false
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
                                color: index === selectedPlanIndex ? "#111C35" : "#0B1220"
                                border.color: index === selectedPlanIndex ? "#3B82F6" : "#1E293B"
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
                                        text: index === selectedPlanIndex ? qsTr("선택됨") : qsTr("선택")
                                        color: index === selectedPlanIndex ? "#A5B4FC" : "#64748B"
                                        font.pixelSize: 12
                                    }
                                }
                                MouseArea { anchors.fill: parent; onClicked: selectedPlanIndex = index }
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
                                color: modelData.key === selectedPaymentMethod ? "#1E293B" : "#0B1220"
                                border.color: modelData.key === selectedPaymentMethod ? "#3B82F6" : "#1E293B"
                                RowLayout {
                                    anchors.fill: parent
                                    anchors.margins: 12
                                    spacing: 8
                                    Rectangle {
                                        width: 12; height: 12; radius: 6
                                        color: modelData.key === selectedPaymentMethod ? "#3B82F6" : "#475569"
                                        border.color: "#1E293B"
                                    }
                                    Text { text: modelData.label; color: "white"; font.pixelSize: 13; Layout.fillWidth: true }
                                    Text { text: modelData.key === "card" ? qsTr("카드 결제") : qsTr("통신사 결제"); color: "#94A3B8"; font.pixelSize: 11 }
                                }
                                MouseArea { anchors.fill: parent; onClicked: selectedPaymentMethod = modelData.key }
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
                            onClicked: {
                                if (!plansModel || plansModel.length === 0) {
                                    overlayStatus.text = qsTr("현재 이용 가능한 요금제가 없습니다.")
                                    return
                                }
                                const plan = plansModel[selectedPlanIndex] || null
                                if (!plan) {
                                    overlayStatus.text = qsTr("먼저 요금제를 선택하세요.")
                                    return
                                }
                                paymentName = profileData.user && profileData.user.email ? profileData.user.email : userEmail
                                paymentPhone = ""
                                paymentNote = ""
                                paymentError = ""
                                paymentOverlayVisible = true
                            }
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
                                onClicked: {
                                    cancelStatus.text = ""
                                    overlayStatus.text = ""
                                    var backendResp = backend.unsubscribePlan(profilePage.userEmail)
                                    if (backendResp && backendResp.success) {
                                        refreshProfile()
                                        cancelStatus.text = qsTr("구독이 취소되었습니다: %1").arg(cancelReason)
                                    } else {
                                        demoCancelled = true
                    var copy = Object.assign({}, profileData)
                                        var sub = Object.assign({}, profileData.subscription || {})
                                        sub.active = false
                                        copy.subscription = sub
                                        profileData = copy
                                        cancelStatus.text = qsTr("구독이 즉시 취소되었습니다: %1").arg(cancelReason)
                                    }
                                }
                            }
                            Item { Layout.fillWidth: true }
                        }
                        Text { id: cancelStatus; color: "#FCA5A5"; font.pixelSize: 12; wrapMode: Text.WordWrap; Layout.fillWidth: true }
                    }
                }
            }
        }
    }

    // Payment overlay
    Rectangle {
        anchors.fill: parent
        visible: paymentOverlayVisible
        color: Qt.rgba(0, 0, 0, 0.65)
        z: 120

        MouseArea {
            anchors.fill: parent
            onClicked: {
                var px = paymentPanel.x
                var py = paymentPanel.y
                var pw = paymentPanel.width
                var ph = paymentPanel.height
                if (mouse.x < px || mouse.x > px + pw || mouse.y < py || mouse.y > py + ph) {
                    paymentOverlayVisible = false
                    paymentError = ""
                }
            }
        }

        Rectangle {
            id: paymentPanel
            width: Math.min(parent.width - 80, 620)
            height: Math.min(parent.height - 80, 560)
            radius: 14
            color: "#0F172A"
            border.color: "#1E293B"
            anchors.centerIn: parent
            anchors.margins: 20
            clip: true

            Flickable {
                anchors.fill: parent
                contentWidth: width
                contentHeight: overlayColumn.implicitHeight + 24
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

                ColumnLayout {
                    id: overlayColumn
                    width: parent.width
                    anchors.horizontalCenter: parent.horizontalCenter
                    anchors.margins: 22
                    spacing: 14

                    RowLayout {
                        Layout.fillWidth: true
                        Text { text: qsTr("결제 정보 입력"); color: "white"; font.pixelSize: 18; font.bold: true; Layout.fillWidth: true }
                        Comp.StyledButton {
                            text: qsTr("닫기")
                            filled: false
                            Layout.preferredWidth: 90
                            onClicked: { paymentOverlayVisible = false; paymentError = "" }
                        }
                    }

                    Rectangle { Layout.fillWidth: true; height: 1; color: "#1E293B"; opacity: 0.6 }

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 8
                        Text {
                            Layout.fillWidth: true
                            color: "#C7D1E5"
                            font.pixelSize: 13
                            text: {
                                const plan = (plansModel && plansModel.length > selectedPlanIndex) ? plansModel[selectedPlanIndex] : null
                                const planName = plan && plan.name ? plan.name : qsTr("요금제를 선택하세요")
                                const price = plan && plan.priceMonth ? plan.priceMonth : ""
                                const methodText = selectedPaymentMethod === "card" ? qsTr("카드") : qsTr("휴대폰 결제")
                                return qsTr("%1 ? %2 ? %3").arg(planName).arg(price).arg(methodText)
                            }
                        }
                        Text {
                            color: "#9FB3C8"
                            font.pixelSize: 12
                            wrapMode: Text.WordWrap
                            Layout.fillWidth: true
                            text: qsTr("이 결제는 미리보기용 시밀레이션이며 실제 청구나 구독 변경은 없습니다.")
                        }
                    }

                    GridLayout {
                        Layout.fillWidth: true
                        columns: 2
                        columnSpacing: 12
                        rowSpacing: 12

                        Text { text: qsTr("이름/명의자"); color: "white"; font.pixelSize: 13 }
                        TextField {
                            Layout.fillWidth: true
                            text: paymentName
                            placeholderText: qsTr("이름을 입력")
                            onTextChanged: paymentName = text
                        }

                        Text { text: qsTr("연락처"); color: "white"; font.pixelSize: 13 }
                        TextField {
                            Layout.fillWidth: true
                            text: paymentPhone
                            placeholderText: qsTr("010-0000-0000")
                            inputMethodHints: Qt.ImhFormattedNumbersOnly
                            onTextChanged: paymentPhone = text
                        }

                        Text { text: qsTr("추가 메모"); color: "white"; font.pixelSize: 13; Layout.alignment: Qt.AlignTop }
                        TextArea {
                            Layout.fillWidth: true
                            Layout.preferredHeight: 100
                            text: paymentNote
                            placeholderText: qsTr("납부 방법, 청구 요청 등(선택)")
                            wrapMode: TextArea.Wrap
                            onTextChanged: paymentNote = text
                        }
                    }

                    Text {
                        visible: paymentError !== ""
                        color: "#FCA5A5"
                        font.pixelSize: 12
                        text: paymentError
                        wrapMode: Text.WordWrap
                        Layout.fillWidth: true
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 10
                        Comp.StyledButton {
                            text: qsTr("결제 완료")
                            Layout.preferredWidth: 160
                            onClicked: {
                                paymentError = ""
                                if (!plansModel || plansModel.length === 0 || selectedPlanIndex >= plansModel.length) {
                                    paymentError = qsTr("먼저 요금제를 선택하세요.")
                                    return
                                }
                                const plan = plansModel[selectedPlanIndex]
                                const saveResp = backend.recordPayment(profilePage.userEmail, plan.id, selectedPaymentMethod, paymentName, paymentPhone, paymentNote)
                                if (!saveResp || !saveResp.success) {
                                    paymentError = (saveResp && saveResp.message) ? saveResp.message : qsTr("결제 정보를 저장할 수 없습니다.")
                                    return
                                }
                                const subResp = backend.subscribePlan(profilePage.userEmail, plan.id)
                                if (subResp && subResp.success) {
                                    demoCancelled = false
                                    refreshProfile()
                                    const methodText = selectedPaymentMethod === "card" ? qsTr("카드") : qsTr("휴대폰 결제")
                                    const autoText = autoRenew ? qsTr("자동 갱신 켜짐") : qsTr("자동 갱신 꺼짐")
                                    statusMessageText = qsTr("%1 - %2, %3 구독이 미리보기로 반영되었습니다. 실제 결제는 없습니다.")
                                                          .arg(plan.name || "").arg(methodText).arg(autoText)
                                    paymentOverlayVisible = false
                                } else {
                                    paymentError = (subResp && subResp.message) ? subResp.message : qsTr("구독 활성화에 실패했습니다.")
                                }
                            }
                        }
                        Comp.StyledButton {
                            text: qsTr("취소")
                            filled: false
                            Layout.preferredWidth: 100
                            onClicked: {
                                paymentOverlayVisible = false
                                paymentError = ""
                            }
                        }
                        Item { Layout.fillWidth: true }
                    }
                }
            }
        }
    }
}
