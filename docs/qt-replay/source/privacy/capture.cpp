#include "guance_qt_internal.hpp"
#include "guance_qt_replay_scene.hpp"
#include <QApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QLabel>
#include <QLineEdit>
#include <QPainter>
#include <QPushButton>
#include <QQmlComponent>
#include <QQmlContext>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickWindow>
#include <QTemporaryDir>
#include <QTest>

using namespace guance::qt;
using Text = ReplayTextPrivacy;
using Touch = ReplayTouchPrivacy;
using Image = ReplayImagePrivacy;

struct Policy {
    QString group, value;
    ReplayPrivacy settings = {Text::allow, Touch::show, Image::maskNone, false};
};

int main(int argc, char** argv) {
    QApplication app(argc, argv);
    const auto args = app.arguments();
    if (args.size() != 4) qFatal("Usage: privacy_capture widgets|qml output-directory local-intake-port");
    const bool widgets = args[1] == "widgets";
    QDir output(args[2]);
    if ((!widgets && args[1] != "qml") || !output.mkpath(".")) return 1;
    QTemporaryDir scratch;
    if (!scratch.isValid()) return 2;
    Config config;
    config.datakitUrl = QStringLiteral("http://127.0.0.1:") + QString::number(args[3].toUShort());
    config.rumAppId = "qt-privacy-fixture";
    config.cachePath = scratch.filePath("cache");
    config.sessionReplayEnabled = true;
    config.compressIntakeRequests = false;
    config.flushIntervalMs = 1000;
    auto& sdk = Sdk::instance();
    QString error;
    AutomaticInstrumentationOptions instrumentation;
    instrumentation.enableWidgets = widgets;
    instrumentation.enableQml = !widgets;
    instrumentation.enableWebEngine = instrumentation.enableNetwork = false;
    instrumentation.enableNativeCrashReporting = instrumentation.enableUiThreadBlock = false;
    if (!sdk.initialize(config, &error) || !sdk.enableAutomaticInstrumentation(instrumentation, &error))
        qFatal("%s", qPrintable(error));

    QImage tile(112, 112, QImage::Format_RGB32);
    tile.fill(QColor("#9edadf"));
    QPainter painter(&tile);
    painter.setPen(Qt::NoPen);
    painter.setBrush(QColor("#eab74c"));
    painter.drawEllipse(69, 12, 26, 26);
    painter.setBrush(QColor("#32766b"));
    painter.drawPolygon(QPolygon({QPoint(0, 104), QPoint(48, 38), QPoint(112, 110), QPoint(112, 112), QPoint(0, 112)}));
    painter.end();
    const QString tilePath = scratch.filePath("tile.png");
    if (!tile.save(tilePath)) return 3;

    QWidget window;
    window.resize(332, 158);
    QWidget panel(&window);
    panel.setGeometry(4, 4, 324, 150);
    QLabel title("Travel card", &panel);
    title.setGeometry(8, 4, 145, 24);
    QLineEdit input("Oslo-42", &panel), password("DemoPass07", &panel);
    input.setGeometry(8, 32, 136, 24);
    password.setGeometry(8, 60, 136, 24);
    password.setEchoMode(QLineEdit::Password);
    QPushButton button("Confirm", &panel);
    button.setGeometry(8, 92, 136, 32);
    QLabel smallImage(&panel), largeImage(&panel);
    smallImage.setGeometry(152, 8, 40, 40);
    largeImage.setGeometry(202, 8, 112, 112);
    smallImage.setPixmap(QPixmap::fromImage(tile.scaled(40, 40)));
    largeImage.setPixmap(QPixmap::fromImage(tile));

    QQmlEngine engine;
    QQuickWindow quick;
    quick.resize(window.size());
    QQmlComponent component(&engine);
    std::unique_ptr<QObject> owner;
    QObject* target = &panel;
    if (widgets) {
        window.show();
        button.setFocus();
    } else {
        engine.rootContext()->setContextProperty("tileUrl", QUrl::fromLocalFile(tilePath));
        component.setData(R"(
            import QtQuick 2.15
            Rectangle { x:4; y:4; width:324; height:150; color:"#f5f5f5"
                Text { x:8; y:6; text:"Travel card"; font.pixelSize:16 }
                Rectangle { x:8; y:32; width:136; height:24; border.color:"#929ca5"
                    TextInput { x:4; y:3; width:126; height:20; text:"Oslo-42" } }
                Rectangle { x:8; y:60; width:136; height:24; border.color:"#929ca5"
                    TextInput { x:4; y:3; width:126; height:20; text:"DemoPass07"; echoMode:TextInput.Password } }
                Rectangle { x:8; y:92; width:136; height:32; color:"#dde4ea"
                    Text { anchors.centerIn:parent; text:"Confirm" }
                    MouseArea { anchors.fill:parent } }
                Image { x:152; y:8; width:40; height:40; source:tileUrl }
                Image { x:202; y:8; width:112; height:112; source:tileUrl }
            })", QUrl("qrc:/privacy.qml"));
        owner.reset(component.create());
        auto* item = qobject_cast<QQuickItem*>(owner.get());
        if (!item) qFatal("%s", qPrintable(component.errorString()));
        item->setParentItem(quick.contentItem());
        target = item;
        quick.show();
    }
    QTest::qWait(300);
    sdk.startView(widgets ? "Widgets fixture" : "QML fixture");
    sdk.startSessionReplay();
    const QImage original = widgets ? window.grab().toImage() : quick.grabWindow();
    if (original.size() != window.size() || !original.save(output.filePath("original.png"))) return 4;

    const Policy cases[] = {
        {"default", "default", ReplayPrivacy{}},
        {"text", "allow"}, {"text", "maskSensitiveInputs", {Text::maskSensitiveInputs, Touch::show, Image::maskNone}},
        {"text", "maskAllInputs", {Text::maskAllInputs, Touch::show, Image::maskNone}},
        {"text", "maskAll", {Text::maskAll, Touch::show, Image::maskNone}},
        {"image", "maskNone"}, {"image", "maskLargeOnly", {Text::allow, Touch::show, Image::maskLargeOnly}},
        {"image", "maskAll", {Text::allow, Touch::show, Image::maskAll}},
        {"touch", "show"}, {"touch", "hide", {Text::allow, Touch::hide, Image::maskNone}},
        {"hidden", "true", {Text::allow, Touch::show, Image::maskNone, true}}, {"hidden", "false"}
    };
    QJsonArray captures;
    detail::ReplayNodeIds ids;
    for (const auto& test : cases) {
        if (test.group != "default") {
            sdk.setReplayTextPrivacy(target, test.settings.text);
            sdk.setReplayTouchPrivacy(target, test.settings.touch);
            sdk.setReplayImagePrivacy(target, test.settings.image);
            sdk.setReplayHidden(target, test.settings.hidden);
        }
        bool truncated = false;
        auto frames = widgets ? detail::collectWidgetsReplayScene(&window, {}, ids, &truncated)
                              : detail::collectQmlReplayScene(&quick, {}, ids, &truncated);
        if (frames.isEmpty() || truncated) qFatal("Incomplete %s scene", qPrintable(test.value));
        QJsonObject capture{{"group",test.group},{"value",test.value},{"wireframes",frames}};
        if (test.group == "touch" || test.group == "hidden" || test.group == "default") {
            QTest::qWait(40);
            capture["clickStart"] = double(QDateTime::currentMSecsSinceEpoch());
            if (widgets) QTest::mouseClick(&button, Qt::LeftButton, Qt::NoModifier, QPoint(68,16));
            else QTest::mouseClick(&quick, Qt::LeftButton, Qt::NoModifier, QPoint(80,112));
            QTest::qWait(40);
            capture["clickEnd"] = double(QDateTime::currentMSecsSinceEpoch());
        }
        captures.append(capture);
    }
    sdk.flush();
    QTest::qWait(1400);
    sdk.flush();
    sdk.shutdown();
    QFile file(output.filePath("capture.json"));
    QJsonObject result{{"qtVersion",qVersion()},{"family",args[1]},{"width",332},{"height",158},{"cases",captures}};
    const auto bytes = QJsonDocument(result).toJson(QJsonDocument::Compact);
    if (!file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size()) return 5;
    return 0;
}
