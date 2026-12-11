import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import MatrixClient

// Opening files in an Ubuntu Touch click. Confinement hides the user's
// folders from the app, so files come from another app through Content Hub:
// this lists the apps that can provide the requested type, starts the
// transfer and hands the delivered files back to app.files.
//
// Lomiri.Content exists only on Ubuntu Touch, so it is never imported by a
// compiled file: the session object is built from source at runtime, and a
// failure sends the request to the in-app chooser instead.
AppDialog {
    id: root
    objectName: "contentHubPicker"
    parent: Overlay.overlay
    z: 1000
    width: Math.min(440, parent ? parent.width - AppTheme.spacing24 * 2 : 440)
    closePolicy: Popup.CloseOnEscape
    title: waiting ? qsTr("Waiting for %1").arg(sourceName)
                   : heading.length > 0 ? heading : qsTr("Choose a file from")

    readonly property var chooser: (typeof app !== "undefined" && app && app.files)
                                   ? app.files : null

    property int requestId: -1
    property string heading: ""
    property bool many: false
    property var session: null
    property var peers: []
    property bool searching: false
    property bool waiting: false
    property string sourceName: ""
    property var queue: []
    readonly property bool active: requestId >= 0

    // ContentType enum names, never user text: they are spliced into source.
    readonly property var typeNames: ({
        "pictures": "ContentType.Pictures",
        "videos": "ContentType.Videos",
        "music": "ContentType.Music",
        "documents": "ContentType.Documents",
        "all": "ContentType.All"
    })

    Connections {
        target: root.chooser
        function onContentHubRequested(id, request) {
            var copy = request
            copy.id = id
            if (root.active) {
                var q = root.queue.slice()
                q.push(copy)
                root.queue = q
                return
            }
            root.begin(copy)
        }
    }

    function sessionSource(contentType) {
        var type = typeNames[contentType] || typeNames["all"]
        return "import QtQuick\n"
            + "import Lomiri.Content\n"
            + "Item {\n"
            + "  id: s\n"
            + "  property var peerList: []\n"
            + "  signal charged(var urls)\n"
            + "  signal aborted()\n"
            + "  property var transfer: null\n"
            + "  ContentPeerModel {\n"
            + "    id: peerModel\n"
            + "    handler: ContentHandler.Source\n"
            + "    contentType: " + type + "\n"
            + "    onFindPeersCompleted: {\n"
            + "      var list = []\n"
            + "      for (var i = 0; i < peerModel.peers.length; ++i) list.push(peerModel.peers[i])\n"
            + "      s.peerList = list\n"
            + "    }\n"
            + "  }\n"
            + "  function request(peer, many) {\n"
            + "    peer.selectionType = many ? ContentTransfer.Multiple : ContentTransfer.Single\n"
            + "    s.transfer = peer.request()\n"
            + "    return s.transfer !== null\n"
            + "  }\n"
            + "  function finish() {\n"
            + "    if (s.transfer) s.transfer.finalize()\n"
            + "    s.transfer = null\n"
            + "  }\n"
            + "  Connections {\n"
            + "    target: s.transfer\n"
            + "    function onStateChanged() {\n"
            + "      if (s.transfer.state === ContentTransfer.Charged) {\n"
            + "        var urls = []\n"
            + "        for (var i = 0; i < s.transfer.items.length; ++i) urls.push(s.transfer.items[i].url)\n"
            + "        s.charged(urls)\n"
            + "      } else if (s.transfer.state === ContentTransfer.Aborted) {\n"
            + "        s.aborted()\n"
            + "      }\n"
            + "    }\n"
            + "  }\n"
            + "}\n"
    }

    function begin(request) {
        requestId = request.id
        heading = request.title || ""
        many = request.mode === "openMany"
        peers = []
        waiting = false
        sourceName = ""
        searching = true
        try {
            session = Qt.createQmlObject(sessionSource(request.contentType),
                                         root, "ContentHubSession")
        } catch (e) {
            console.warn("Content Hub is not available:", e)
            session = null
        }
        if (!session) {
            var id = requestId
            requestId = -1
            if (root.chooser)
                root.chooser.contentHubUnavailable(id)
            next()
            return
        }
        // ContentPeerModel finds its peers synchronously while it is built.
        peers = session.peerList
        searching = false
        session.charged.connect(function(urls) { root.finish(true, urls) })
        session.aborted.connect(function() { root.finish(false, []) })
        open()
    }

    function choose(peer) {
        if (!session || waiting)
            return
        sourceName = peer.name || peer.appId
        waiting = true
        if (!session.request(peer, many))
            finish(false, [])
    }

    function finish(ok, urls) {
        if (!active)
            return
        var id = requestId
        requestId = -1
        if (root.chooser)
            root.chooser.answerContentHub(id, ok, urls)
        if (session) {
            session.finish()
            session.destroy()
            session = null
        }
        waiting = false
        close()
        next()
    }

    function next() {
        if (queue.length === 0)
            return
        var q = queue.slice()
        var request = q.shift()
        queue = q
        Qt.callLater(function() { root.begin(request) })
    }

    onRejected: finish(false, [])
    onClosed: if (active) finish(false, [])

    ColumnLayout {
        width: root.availableWidth
        spacing: AppTheme.spacing12

        Label {
            Layout.fillWidth: true
            visible: root.waiting || root.searching || root.peers.length === 0
            textFormat: Text.PlainText
            wrapMode: Text.WordWrap
            font.pixelSize: AppTheme.textBody
            color: AppTheme.stormTextMuted
            text: root.waiting
                  ? qsTr("Pick the file in %1. It comes back here when you are done.")
                    .arg(root.sourceName)
                  : root.searching
                    ? qsTr("Looking for apps that can share files…")
                    : qsTr("No installed app can share this kind of file.")
        }

        ListView {
            id: peerList
            objectName: "contentHubPeerList"
            Layout.fillWidth: true
            Layout.preferredHeight: Math.min(contentHeight, 360)
            visible: !root.waiting && root.peers.length > 0
            clip: true
            model: root.peers
            delegate: ItemDelegate {
                required property var modelData
                width: ListView.view.width
                height: FormFactor.touch(52)
                onClicked: root.choose(modelData)
                contentItem: RowLayout {
                    spacing: AppTheme.spacing12
                    Image {
                        Layout.preferredWidth: 36
                        Layout.preferredHeight: 36
                        sourceSize.width: 72
                        sourceSize.height: 72
                        fillMode: Image.PreserveAspectFit
                        source: "image://lomiri-content-hub/" + modelData.appId
                    }
                    Label {
                        Layout.fillWidth: true
                        textFormat: Text.PlainText
                        elide: Label.ElideRight
                        font.pixelSize: AppTheme.textBody
                        color: AppTheme.stormText
                        text: modelData.name || modelData.appId
                    }
                }
            }
        }

        RowLayout {
            Layout.fillWidth: true
            Item { Layout.fillWidth: true }
            AppButton {
                objectName: "contentHubCancel"
                kind: "ghost"
                text: qsTr("Cancel")
                onClicked: root.finish(false, [])
            }
        }
    }
}
