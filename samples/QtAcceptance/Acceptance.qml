import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15
import Guance.Windows 1.0

Rectangle {
    id: root
    width: 620
    height: 520
    color: "#f5f7fb"

    ColumnLayout {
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

        TextField {
            id: privateInput
            Layout.fillWidth: true
            text: acceptanceSecretMarker
            placeholderText: "Synthetic Replay privacy marker"
            Replay.textPrivacy: Replay.MaskAllInputs
        }

        Image {
            Layout.preferredWidth: 320
            Layout.preferredHeight: 120
            fillMode: Image.PreserveAspectFit
            source: "qrc:/qt_acceptance/assets/acceptance-image.svg"
            Replay.imagePrivacy: Replay.MaskImages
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
            text: "Resize this window, focus and edit the synthetic marker, and click the controls. "
                  + "Replay must mask the TextField and image while retaining touch locations."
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
}
