import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15

RowLayout {
    spacing: 12

    Repeater {
        model: 2

        ColumnLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.preferredWidth: 1
            spacing: 4

            Label {
                readonly property string origin: index === 0 ? "Local file" : "Remote URL"
                text: {
                    switch (photo.status) {
                    case Image.Ready: return origin + " · Ready"
                    case Image.Loading: return origin + " · Loading"
                    case Image.Error: return origin + " · Failed"
                    default: return origin + " · No source"
                    }
                }
            }

            Image {
                id: photo
                objectName: index === 0 ? "localPhoto" : "remotePhoto"
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.preferredWidth: 1
                Layout.preferredHeight: 1
                fillMode: Image.PreserveAspectFit
                cache: false
                source: index === 0 ? acceptanceLocalPhoto : acceptanceRemotePhoto
            }
        }
    }
}
