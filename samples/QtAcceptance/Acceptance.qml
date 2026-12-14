import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15
import Guance.Windows 1.0

Rectangle {
    id: root
    width: 620
    height: 520
    color: "#f5f7fb"
    property var scrollSamples: []

    ColumnLayout {
        visible: !acceptanceScrollProbe
        anchors.fill: parent
        anchors.margins: 24
        spacing: 12

        Label {
            text: "Guance Qt Quick manual acceptance"
            font.pixelSize: 22
            font.bold: true
            color: "#1f2937"
        }

        Label {
            text: "Run ID: " + acceptanceRunId
            color: "#4b5563"
        }

        GridLayout {
            Layout.fillWidth: true
            columns: 3

            Label { text: "Public input" }
            Label { text: "Masked input" }
            Label { text: "Hidden container" }

            TextField {
                Layout.fillWidth: true
                text: "Public QML note"
            }
            TextField {
                Layout.fillWidth: true
                text: acceptanceSecretMarker
                Replay.textPrivacy: Replay.MaskAllInputs
            }
            Item {
                implicitWidth: hiddenLabel.implicitWidth
                implicitHeight: hiddenLabel.implicitHeight
                Replay.hidden: true
                Label { id: hiddenLabel; text: "synthetic-qt-hidden-child" }
            }
        }

        Image {
            visible: acceptanceVisualProbe
            Layout.preferredWidth: 320
            Layout.preferredHeight: 120
            fillMode: Image.PreserveAspectFit
            source: "qrc:/qt_acceptance/assets/acceptance-image.svg"
        }

        Loader {
            Layout.fillWidth: true
            Layout.preferredHeight: 120
            active: !acceptanceScrollProbe && !acceptanceVisualProbe
            visible: active
            source: "qrc:/qt_acceptance/PhotoExamples.qml"
        }

        GridLayout {
            columns: 2
            columnSpacing: 10
            rowSpacing: 10

            Button {
                text: "Start explicit QML View"
                onClicked: GuanceRum.startView(acceptanceRunId + "-qml-explicit")
            }
            Button {
                text: "Record QML Action"
                onClicked: {
                    const id = GuanceRum.startAction(acceptanceRunId + "-qml-action", "click", true)
                    GuanceRum.stopAction(id)
                }
            }
            Button {
                text: "Record QML Log"
                onClicked: GuanceRum.addLog(
                    "QML acceptance log " + acceptanceRunId,
                    "info",
                    {acceptance_run_id: acceptanceRunId, acceptance_source: "qml"})
            }
            Button {
                text: "Record QML Error"
                onClicked: GuanceRum.addError(
                    "Synthetic QML acceptance error " + acceptanceRunId,
                    "AcceptanceQmlError",
                    "Acceptance.qml:manual")
            }
            Button {
                text: "Set fake user"
                onClicked: GuanceRum.setUser("acceptance-user-" + acceptanceRunId)
            }
            Button {
                text: "Clear fake user"
                onClicked: GuanceRum.clearUser()
            }
            Button {
                text: "Flush"
                onClicked: GuanceRum.flush()
            }
            Button {
                text: "Close explicit View"
                onClicked: GuanceRum.stopView()
            }
        }

        Label {
            Layout.fillWidth: true
            wrapMode: Text.WordWrap
            text: "Edit both inputs and capture a replay. The public input stays readable, "
                  + "the masked input shows asterisks, and the hidden container appears as a placeholder."
            color: "#374151"
        }

        Item { Layout.fillHeight: true }
    }

    Item {
        visible: acceptanceVisualProbe
        x: 400
        y: 170
        width: 96
        height: 48
        scale: 1.25
        transformOrigin: Item.TopLeft
        Rectangle {
            anchors.fill: parent
            color: Qt.rgba(18 / 255, 52 / 255, 86 / 255, 128 / 255)
        }
        Text {
            x: 4
            y: 4
            text: "Scale probe"
            font.pixelSize: 12
            color: Qt.rgba(161 / 255, 178 / 255, 195 / 255, 128 / 255)
        }
    }

    Flickable {
        id: scrollPage
        visible: acceptanceScrollProbe
        anchors.fill: parent
        anchors.margins: 24
        anchors.bottomMargin: 72
        clip: true
        contentWidth: width
        contentHeight: scrollRows.height
        boundsBehavior: Flickable.StopAtBounds
        onContentYChanged: {
            if (visible && root.scrollSamples.length < 4000) {
                root.scrollSamples.push({timestamp: Date.now(), y: contentY,
                    viewportHeight: height, contentHeight: contentHeight})
            }
        }
        Column {
            id: scrollRows
            width: scrollPage.width
            Repeater {
                model: 40
                Rectangle {
                    width: scrollPage.width
                    height: 80
                    color: index % 2 ? "#dbeafe" : "#dcfce7"
                    Text {
                        anchors.centerIn: parent
                        text: "Continuous scroll row " + (index + 1)
                        color: "#172033"
                        font.pixelSize: 18
                        Replay.textPrivacy: Replay.Allow
                    }
                }
            }
        }
        ScrollBar.vertical: ScrollBar {}
    }
    NumberAnimation {
        id: smoothScroll
        target: scrollPage
        property: "contentY"
        duration: acceptanceScrollDuration
        easing.type: Easing.InOutQuad
    }
    Row {
        visible: acceptanceScrollProbe
        anchors.bottom: parent.bottom
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottomMargin: 12
        spacing: 12
        Repeater {
            model: [1, -1]
            Button {
                text: modelData > 0 ? "Smooth scroll down" : "Smooth scroll up"
                onClicked: {
                    smoothScroll.stop()
                    smoothScroll.from = scrollPage.contentY
                    smoothScroll.to = Math.max(0, Math.min(scrollPage.contentHeight - scrollPage.height,
                        scrollPage.contentY + modelData * scrollPage.height * 2))
                    smoothScroll.start()
                }
            }
        }
        Button {
            text: "Pause scroll"
            onClicked: smoothScroll.pause()
        }
        Button {
            text: "Continue scroll"
            onClicked: smoothScroll.resume()
        }
    }
}
