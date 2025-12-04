import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15
import QtQuick.Window 2.15
import QtMultimedia
import "qml/components"
import "qml/pages"

Window {
    id: root
    property bool authenticated: false
    property string activeRole: ""
    property string activeAuthMode: "login"
    property string activePage: "home"
    property string activeUserIdentifier: ""
    property bool showFullPlayer: false
    property string fullPlayerUrl: ""
    property bool showSubPrompt: false
    property string pendingPlayUrl: ""
    property bool isAdminUser: false
    property var searchResults: []
    property string searchQuery: ""

    width: 1280
    height: 768
    visible: true
    color: "#0D1117"
    title: qsTr("네뷸라 스트리밍")
    Component.onCompleted: console.log("HI FROM QML")


    NavigationBar {
        id: navigationBar
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        visible: root.authenticated
        z: 1
        currentPage: root.activePage
        showAdmin: root.isAdminUser
        onGoHome: {
            root.activePage = "home"
        }
        onOpenSeries: {
            root.activePage = "series"
        }
        onOpenMovies: {
            root.activePage = "movies"
        }
        onOpenMyList: {
            root.activePage = "mylist"
        }
        onOpenProfile: {
            root.activePage = "profile"
        }
        onOpenAdmin: {
            if (root.isAdminUser) {
                root.activePage = "admin"
            }
        }
        onSearchRequested: function(q) {
            root.performSearch(q)
        }
        onOpenChat: {
            root.activePage = "chat"
        }
    }

    HomePage {
        id: homePage
        anchors.top: navigationBar.bottom
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        visible: root.authenticated && root.activePage === "home"
        heroItem: backend.heroItem
        categoriesModel: backend.categories
        userEmail: root.activeUserIdentifier
        playHandler: function(url, title) { root.handlePlay(url || "", title) }
    }

    SeriesPage {
        id: seriesPage
        anchors.top: navigationBar.bottom
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        visible: root.authenticated && root.activePage === "series"
        categoriesModel: backend.categories
        userEmail: root.activeUserIdentifier
        playHandler: function(url, title) { root.handlePlay(url || "", title) }
    }

    MoviesPage {
        id: moviesPage
        anchors.top: navigationBar.bottom
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        visible: root.authenticated && root.activePage === "movies"
        categoriesModel: backend.categories
        userEmail: root.activeUserIdentifier
        playHandler: function(url, title) { root.handlePlay(url || "", title) }
    }

    MyListPage {
        id: myListPage
        anchors.top: navigationBar.bottom
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        visible: root.authenticated && root.activePage === "mylist"
        userEmail: root.activeUserIdentifier
    }

    AdminPage {
        id: adminPage
        anchors.top: navigationBar.bottom
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        visible: root.authenticated && root.activePage === "admin" && root.isAdminUser
    }

    ProfilePage {
        id: profilePage
        anchors.top: navigationBar.bottom
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        visible: root.authenticated && root.activePage === "profile"
        userEmail: root.activeUserIdentifier
    }

    ChatPage {
        id: chatPage
        anchors.top: navigationBar.bottom
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        visible: root.authenticated && root.activePage === "chat"
        categoriesModel: backend.categories
        playHandler: function(url, title) { root.handlePlay(url || "", title) }
    }
    SearchPage {
        id: searchPage
        anchors.top: navigationBar.bottom
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        visible: root.authenticated && root.activePage === "search"
        resultsModel: root.searchResults
        queryText: root.searchQuery
        playHandler: function(url, title) { root.handlePlay(url || "", title) }
    }

    LoginPage {
        id: loginPage
        anchors.fill: parent
        visible: !root.authenticated
        z: 2
        onLoginSucceeded: function(mode, role, identifier) {
            root.activeAuthMode = mode
            root.activeRole = role
            root.authenticated = true
            root.activeUserIdentifier = identifier
            root.isAdminUser = (role === "admin")
            if (role !== "admin") {
                root.activePage = "home"
            } else {
                root.activePage = "home"
            }
        }
    }

    function startFullPlayer(url) {
        if (!url || url.length === 0) return
        fullPlayerUrl = url
        fullVideo.source = url
        showFullPlayer = true
        fullVideo.play()
    }

    function handlePlay(url, title) {
        // fallback test video if URL is missing
        if (!url || url.length === 0) {
            url = "file:///C:/Users/eegii/Desktop/6semestr/cpp/4/FinalProject/FinalProject/data/videos/movie1.mp4"
        }
        if (!url || url.length === 0) return
        if (!root.authenticated) {
            startFullPlayer(url)
            return
        }
        const profile = backend.userProfile(root.activeUserIdentifier) || {}
        if (profile.subscription && profile.subscription.active) {
            backend.logPlayback(root.activeUserIdentifier, title || "", 0, false)
            startFullPlayer(url)
        } else {
            pendingPlayUrl = url
            showSubPrompt = true
        }
    }

    Rectangle {
        anchors.fill: parent
        visible: showFullPlayer
        color: Qt.rgba(0, 0, 0, 0.85)
        z: 20

        MouseArea {
            anchors.fill: parent
            onClicked: {
                fullVideo.stop()
                showFullPlayer = false
            }
        }

        ColumnLayout {
            anchors.fill: parent
            anchors.margins: 32
            spacing: 12

            RowLayout {
                Layout.fillWidth: true
                Text {
                    text: qsTr("재생 중")
                    color: "white"
                    font.pixelSize: 18
                    font.bold: true
                    Layout.fillWidth: true
                }
                StyledButton {
                    text: qsTr("닫기")
                    onClicked: {
                        fullVideo.stop()
                        showFullPlayer = false
                    }
                }
            }

            Video {
                id: fullVideo
                Layout.fillWidth: true
                Layout.fillHeight: true
                fillMode: VideoOutput.PreserveAspectFit
                autoPlay: false
                source: fullPlayerUrl
            }
        }
    }

    // Subscription prompt overlay
    Rectangle {
        anchors.fill: parent
        visible: showSubPrompt
        color: Qt.rgba(0, 0, 0, 0.75)
        z: 25

        MouseArea { anchors.fill: parent }

        Rectangle {
            width: Math.min(parent.width - 200, 480)
            height: 220
            radius: 14
            color: "#0F172A"
            border.color: "#1E293B"
            anchors.centerIn: parent
            ColumnLayout {
                anchors.fill: parent
                anchors.margins: 20
                spacing: 12
                Text { text: qsTr("구독이 필요합니다"); color: "white"; font.pixelSize: 20; font.bold: true }
                Text {
                    text: qsTr("이 콘텐츠를 재생하려면 활성화된 요금제가 필요합니다. 구독에서 요금제를 선택하세요.")
                    color: "#9FB3C8"
                    font.pixelSize: 13
                    wrapMode: Text.WordWrap
                    Layout.fillWidth: true
                }
                RowLayout {
                    Layout.fillWidth: true
                    spacing: 10
                    StyledButton {
                        text: qsTr("구독으로 이동")
                        Layout.fillWidth: true
                        onClicked: {
                            root.activePage = "profile"
                            showSubPrompt = false
                        }
                    }
                    StyledButton {
                        text: qsTr("취소")
                        Layout.preferredWidth: 100
                        filled: false
                        onClicked: {
                            showSubPrompt = false
                            pendingPlayUrl = ""
                        }
                    }
                }
            }
        }
    }

    function performSearch(q) {
        const query = (q || "").trim()
        if (!query) {
            return
        }
        searchQuery = query
        const lower = query.toLowerCase()
        const cats = backend.categories || []
        const results = []
        for (let i = 0; i < cats.length; i++) {
            const cat = cats[i] || {}
            const items = cat.items || []
            for (let j = 0; j < items.length; j++) {
                const it = items[j] || {}
                const title = (it.title || "").toLowerCase()
                const desc = (it.description || "").toLowerCase()
                if (title.indexOf(lower) !== -1 || desc.indexOf(lower) !== -1) {
                    results.push(it)
                }
            }
        }
        searchResults = results
        activePage = "search"
    }
}
