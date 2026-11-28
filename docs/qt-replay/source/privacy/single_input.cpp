#include "guance_qt_internal.hpp"
#include "guance_qt_qml.hpp"
#include "guance_qt_replay_scene.hpp"
#include <QApplication>
#include <QDir>
#include <QFile>
#include <QLabel>
#include <QLineEdit>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickWindow>
#include <QTest>
#include <memory>

using namespace guance::qt;

template<class Receiver>
void replaceText(Receiver* receiver, const QByteArray& value) {
    QTest::keyClick(receiver, Qt::Key_A, Qt::ControlModifier);
    for (char key : value) QTest::keyClick(receiver, key);
}

int main(int argc, char** argv) {
    QApplication app(argc, argv);
    const auto args = app.arguments();
    if (args.size() != 3 || (args[1] != "widgets" && args[1] != "qml"))
        qFatal("Usage: single_input_capture widgets|qml output-directory");
    const bool widgets = args[1] == "widgets";
    const QDir output(args[2]);
    if (!output.mkpath(".")) return 1;

    QWidget form;
    form.resize(332, 158);
    QLabel publicLabel("Public input", &form), privateLabel("Masked input", &form);
    publicLabel.setGeometry(12, 8, 305, 20);
    privateLabel.setGeometry(12, 78, 305, 20);
    QLineEdit publicEdit("Oslo-42", &form), privateEdit("Ticket-381", &form);
    publicEdit.setGeometry(12, 30, 305, 32);
    privateEdit.setGeometry(12, 100, 305, 32);

    guance::qt::registerQmlTypes();
    QQmlEngine engine;
    QQmlComponent component(&engine);
    QQuickWindow quick;
    quick.resize(form.size());
    std::unique_ptr<QObject> page;
    QQuickItem* publicItem = nullptr;
    QQuickItem* privateItem = nullptr;
    auto& sdk = Sdk::instance();
    if (widgets) {
        sdk.setReplayTextPrivacy(&form, ReplayTextPrivacy::allow);
        sdk.setReplayTextPrivacy(&privateEdit, ReplayTextPrivacy::maskAllInputs);
        form.show();
    } else {
        component.setData(R"(
            import QtQuick 2.15
            import QtQuick.Controls 2.15
            import Guance.Windows 1.0
            Rectangle {
                width: 332; height: 158; color: "#f5f5f5"
                Replay.textPrivacy: Replay.Allow
                Label { x: 12; y: 8; text: "Public input" }
                TextField { objectName: "publicInput"; x: 12; y: 30; width: 305; height: 32; text: "Oslo-42" }
                Label { x: 12; y: 78; text: "Masked input" }
                TextField {
                    objectName: "maskedInput"; x: 12; y: 100; width: 305; height: 32
                    text: "Ticket-381"
                    Replay.textPrivacy: Replay.MaskAllInputs
                }
            })", QUrl("qrc:/single-input.qml"));
        page.reset(component.create());
        auto* root = qobject_cast<QQuickItem*>(page.get());
        if (!root) qFatal("%s", qPrintable(component.errorString()));
        root->setParentItem(quick.contentItem());
        publicItem = root->findChild<QQuickItem*>("publicInput", Qt::FindDirectChildrenOnly);
        privateItem = root->findChild<QQuickItem*>("maskedInput", Qt::FindDirectChildrenOnly);
        if (!publicItem || !privateItem) qFatal("Missing sibling input fields");
        quick.show();
    }

    QJsonArray cases;
    detail::ReplayNodeIds ids;
    for (const QString stage : {QStringLiteral("initial"), QStringLiteral("edited")}) {
        QTest::qWait(150);
        const bool edited = stage == "edited";
        if (edited && widgets) {
            publicEdit.setFocus();
            replaceText(&publicEdit, "2048");
            privateEdit.setFocus();
            replaceText(&privateEdit, "763");
        } else if (edited) {
            publicItem->forceActiveFocus();
            replaceText(&quick, "2048");
            privateItem->forceActiveFocus();
            replaceText(&quick, "763");
        }
        const auto plain = widgets ? publicEdit.text() : publicItem->property("text").toString();
        const auto secret = widgets ? privateEdit.text() : privateItem->property("text").toString();
        if (plain != (edited ? "2048" : "Oslo-42") || secret != (edited ? "763" : "Ticket-381"))
            qFatal("Unexpected live input values at %s", qPrintable(stage));
        QTest::qWait(100);
        const auto screenshot = widgets ? form.grab().toImage() : quick.grabWindow();
        if (screenshot.size() != form.size() || !screenshot.save(output.filePath("single-input-" + stage + ".png")))
            qFatal("Missing Qt original at %s", qPrintable(stage));
        bool truncated = false;
        const auto frames = widgets ? detail::collectWidgetsReplayScene(&form, {}, ids, &truncated)
                                    : detail::collectQmlReplayScene(&quick, {}, ids, &truncated);
        if (frames.isEmpty() || truncated) qFatal("Incomplete single-input capture");
        cases.append(QJsonObject{{"group","singleInput"},{"value",stage},{"wireframes",frames}});
    }
    const QJsonObject capture{{"qtVersion",qVersion()},{"family",args[1]},{"width",332},{"height",158},{"cases",cases}};
    const auto bytes = QJsonDocument(capture).toJson(QJsonDocument::Compact);
    QFile file(output.filePath("single-input.json"));
    return file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size() ? 0 : 2;
}
