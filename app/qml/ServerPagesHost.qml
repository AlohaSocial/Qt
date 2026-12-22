// SPDX-License-Identifier: GPL-3.0-or-later
pragma ComponentBehavior: Bound
import QtQuick

// The windows for Nextcloud Social's own features, each made the first time
// it is asked for. `session.pages.open(name, about)` brings one up from any
// menu, from Settings or from Ctrl+K, without Main.qml knowing it.
Item {
    id: root
    visible: false
    signal settingsPageRequested(string page)
    signal forwardRequested()
    signal weekChanged()

    property var made: ({})
    readonly property var kinds: ({
        "bluesky": blueskyPage, "statistics": statisticsPage, "year": yearPage, "delivery": deliveryPage,
        "interests": interestsPage, "memories": memoriesPage, "tag-people": tagPeoplePage,
        "starter-packs": starterPacksPage, "featured-tags": featuredTagsPage,
        "moving": movingPage, "delete-account": deleteAccountPage
    })

    /// What Ctrl+K offers: [{page, title}].
    readonly property var entries: !session.pages.available ? [] : [
        { page: "bluesky", title: qsTr("Bluesky") },
        { page: "interests", title: qsTr("For you settings") },
        { page: "statistics", title: qsTr("Statistics") },
        { page: "year", title: qsTr("Your year") },
        { page: "memories", title: qsTr("On this day") },
        { page: "starter-packs", title: qsTr("Starter packs") },
        { page: "featured-tags", title: qsTr("Featured hashtags") },
        { page: "moving", title: qsTr("Moving your account") },
        { page: "delete-account", title: qsTr("Delete account") }
    ]

    function open(page, about) {
        if (page === "settings") {
            root.settingsPageRequested(about.page || "accounts")
            return
        }
        const kind = root.kinds[page]
        if (!kind) return
        if (!root.made[page]) root.made[page] = kind.createObject(root)
        const window = root.made[page]
        if (window.about !== undefined) window.about = about
        window.present()
    }
    function showProfile(id) { root.forwardRequested(); session.openProfile(id) }
    function showTag(name) { root.forwardRequested(); session.openHashtag(name) }
    function showPost(id) { root.forwardRequested(); session.openThread(id) }

    Connections {
        target: session.pages
        function onOpenRequested(page, about) { root.open(page, about) }
    }

    Component { id: blueskyPage; BlueskyWindow { onOpenProfile: (id) => root.showProfile(id) } }
    Component { id: statisticsPage; StatisticsWindow { onOpenPost: (id) => root.showPost(id) } }
    Component { id: yearPage; YearWindow { onOpenPost: (id) => root.showPost(id) } }
    Component { id: deliveryPage; DeliveryWindow {} }
    Component { id: memoriesPage; MemoriesWindow { onOpenPost: (id) => root.showPost(id); onWeekChanged: root.weekChanged() } }
    Component { id: tagPeoplePage; TagPeopleWindow {} }
    Component { id: starterPacksPage; StarterPacksWindow { onOpenProfile: (id) => root.showProfile(id) } }
    Component { id: featuredTagsPage; FeaturedTagsWindow {} }
    Component { id: movingPage; MovingWindow {} }
    Component { id: deleteAccountPage; DeleteAccountWindow {} }
    Component { id: interestsPage; InterestsWindow { onOpenTag: (name) => root.showTag(name) } }
}
