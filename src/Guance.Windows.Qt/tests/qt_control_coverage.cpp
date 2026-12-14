#include "guance_qt.hpp"
#include "../src/guance_qt_internal.hpp"
#include "../src/guance_qt_replay_scene.hpp"
#include "qt_control_catalog.hpp"

#include <QtWidgets>
#include <QStandardItemModel>
#include <cassert>
#include <functional>
#include <memory>
#if defined(GUANCE_COVERAGE_PRINT)
#include <QPrinterInfo>
#endif

#if defined(GUANCE_WINDOWS_QT_TEST_QML)
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQmlContext>
#include <QQuickItem>
#include <QQuickWindow>
#endif

using namespace guance::qt;
using namespace guance::qt::coverage;

namespace {
void settle(QApplication& app, int milliseconds) {
    QElapsedTimer timer; timer.start();
    while(timer.elapsed()<milliseconds) { app.processEvents(QEventLoop::AllEvents, 20); QThread::msleep(5); }
}
bool selectedCase(const QString& family, const QString& name, int index, int originalCount) {
    const auto args=QCoreApplication::arguments();
    const int at=args.indexOf("--case");
    if(at>=0) return args.value(at+1)==family+"/"+name;
    // Video playback is outside replay coverage. Keep the historical case available by name.
    if (family == "widgets" && name == "QVideoWidget") return false;
    return !args.contains("--extended-only") || index>=originalCount;
}
bool hasText(const QJsonArray& scene, const QString& text) {
    for (const auto value : scene) if (value.toObject().value("text").toString().contains(text)) return true;
    return false;
}

void writeJson(const QString& path, const QJsonValue& value) {
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly)) qFatal("Cannot write coverage artifact");
    const QJsonDocument doc = value.isArray() ? QJsonDocument(value.toArray()) : QJsonDocument(value.toObject());
    file.write(doc.toJson(QJsonDocument::Indented));
}

QJsonObject inspect(const QString& id, const QString& family, const QJsonArray& scene, const QStringList& expected) {
    QJsonArray missing, elided;
    for (const auto& text : expected) {
        if (hasText(scene, text)) continue;
        bool visiblePrefix = false;
        for (const auto value : scene) {
            const QString rendered = value.toObject().value("text").toString();
            if (rendered.endsWith(QChar(0x2026)) && rendered.size() > 3 && text.startsWith(rendered.left(rendered.size() - 1))) visiblePrefix = true;
        }
        if (visiblePrefix) elided.append(text); else missing.append(text);
    }
    return {{"id", id}, {"family", family}, {"category", categoryFor(id)}, {"frames", scene.size()}, {"missingText", missing}, {"elidedText", elided}};
}

void uniqueIds(const QJsonArray& scene) {
    QSet<int> ids;
    for (const auto value : scene) {
        const int id = value.toObject().value("id").toInt();
        assert(id > 0 && !ids.contains(id));
        ids.insert(id);
    }
}

QJsonObject frameWithId(const QJsonArray& scene, int id) {
    for (const auto value : scene) if (value.toObject().value("id").toInt() == id) return value.toObject();
    assert(false && "Missing expected visible control part"); return {};
}

void verifyWidgets(QApplication& app) {
    QWidget window;
    window.resize(600, 500);
    auto* layout = new QVBoxLayout(&window);
    auto* check = new QCheckBox("PRIVATE-CHECK"); layout->addWidget(check);
    auto* password = new QLineEdit("PRIVATE-PASSWORD"); password->setEchoMode(QLineEdit::Password); layout->addWidget(password);
    auto* progress = new QProgressBar; progress->setValue(25); layout->addWidget(progress);
    auto* table = new QTableView; auto* data = model(table); table->setModel(data); layout->addWidget(table);
    data->setHeaderData(0, Qt::Horizontal, int(Qt::AlignRight | Qt::AlignVCenter), Qt::TextAlignmentRole);
    auto* menu = new QMenuBar; auto* action = menu->addAction("PRIVATE-MENU"); action->setCheckable(true); action->setChecked(true); layout->addWidget(menu);
    window.show(); app.processEvents();
    ReplayOptions options;
    detail::ReplayNodeIds ids;
    auto scene = detail::collectWidgetsReplayScene(&window, options, ids);
    uniqueIds(scene);
    assert(!QJsonDocument(scene).toJson().contains("PRIVATE-"));
    assert(!hasText(scene, "record-0"));
    Sdk::instance().setReplayTextPrivacy(&window, ReplayTextPrivacy::allow);
    scene = detail::collectWidgetsReplayScene(&window, options, ids);
    assert(hasText(scene, "PRIVATE-CHECK") && hasText(scene, "PRIVATE-MENU") && hasText(scene, "record-0"));
    for (const auto value : scene) {
        const auto frame = value.toObject();
        if (frame.value("text") == "Name") assert(frame.value("textPosition").toObject().value("alignment").toObject().value("horizontal") == "right");
    }
    assert(!hasText(scene, "PRIVATE-PASSWORD")); // Match the displayed password, never raw text().
    assert(hasText(scene, "25%"));
    const auto before = scene;
    check->setChecked(true); progress->setValue(75); app.processEvents();
    scene = detail::collectWidgetsReplayScene(&window, options, ids);
    assert(hasText(scene, QString(QChar(0x2713))) && hasText(scene, "75%"));
    bool full = false;
    assert(!detail::replaySceneChange(before, scene, 1000, full).isEmpty());
    const QPersistentModelIndex first(data->index(0, 0));
    const int firstId = ids.getModelIndex(table, first, 0);
    data->insertRow(0, {new QStandardItem("Inserted"), new QStandardItem("Ready")});
    app.processEvents();
    scene = detail::collectWidgetsReplayScene(&window, options, ids);
    assert(first.row() == 1 && ids.getModelIndex(table, first, 0) == firstId);
    assert(!frameWithId(scene, firstId).isEmpty());
    uniqueIds(scene);
    Sdk::instance().setReplayHidden(table, true);
    scene = detail::collectWidgetsReplayScene(&window, options, ids);
    assert(!hasText(scene, "record-") && !hasText(scene, "Inserted"));
    options.maxNodeCount = 5;
    bool truncated = false;
    scene = detail::collectWidgetsReplayScene(&window, options, ids, &truncated);
    assert(truncated && scene.size() <= 5);
    uniqueIds(scene);
    // A destroyed model index must not retain a cell ID for its replacement.
    detail::ReplayNodeIds modelIds;
    QStandardItemModel replacementModel(1, 1);
    const int old = modelIds.getModelIndex(&window, replacementModel.index(0, 0));
    replacementModel.removeRow(0); replacementModel.insertRow(0); modelIds.prune();
    assert(modelIds.getModelIndex(&window, replacementModel.index(0, 0)) != old);
    window.hide();
    QGraphicsScene graphics;
    auto* caption = graphics.addText("Private drawing");
    QGraphicsView view(&graphics);
    view.show();
    settle(app, 50);
    Sdk::instance().setReplayTextPrivacy(&view, ReplayTextPrivacy::allow);
    Sdk::instance().setReplayImagePrivacy(&view, ReplayImagePrivacy::maskNone);
    auto viewportFrame = [&] {
        const auto rendered = detail::collectWidgetsReplayScene(&view, ReplayOptions{}, ids);
        return frameWithId(rendered, ids.get(view.viewport()));
    };
    assert(viewportFrame().value("type") == "image");
    Sdk::instance().setReplayHidden(caption, true);
    assert(viewportFrame().value("type") == "placeholder");
    Sdk::instance().clearReplayPrivacy(caption);
    graphics.addWidget(new QLineEdit("Private input"));
    assert(!viewportFrame().contains("base64"));
}

void captureWidgets(QApplication& app, const QString& output, QJsonArray& results) {
    int caseIndex=0;
    for (const auto& test : widgetCases()) {
        if(!selectedCase("widgets", test.name, caseIndex++, 44)) continue;
        // Windows print/page-setup dialogs are native OS surfaces, not embeddable QWidget content.
        // Record the unavailable evidence explicitly instead of opening a modal printer UI.
        if(test.name=="QPrintDialog" || test.name=="QPageSetupDialog") {
            results.append(QJsonObject{{"id",test.name},{"family","widgets"},{"category",categoryFor(test.name)},
                {"error","Native Windows dialog: QWidget grab cannot provide paired evidence; requires native-window capture."}});
            continue;
        }
        QWidget window;
        window.setWindowTitle("Qt control coverage");
        window.resize(380, 220);
        auto* layout = new QVBoxLayout(&window);
        auto* control = test.create();
        qInfo().noquote()<<"Capturing widgets/"+test.name;
        // A QMenu is normally a popup; embedding it keeps this fixture bounded.
        control->setParent(&window, Qt::Widget);
        control->setObjectName(test.name);
        layout->addWidget(control);
        window.show();
        control->show();
        settle(app, test.name=="QWebEngineView" || test.name=="QVideoWidget" ? 1800 : 160);
        const bool maskText = app.arguments().contains("--mask-text");
        const bool maskImages = app.arguments().contains("--mask-images");
        Sdk::instance().setReplayTextPrivacy(&window, maskText ? ReplayTextPrivacy::maskAll : ReplayTextPrivacy::allow);
        Sdk::instance().setReplayImagePrivacy(&window, maskImages ? ReplayImagePrivacy::maskAll : ReplayImagePrivacy::maskNone);
        detail::ReplayNodeIds ids;
        ReplayOptions options;
        bool truncated = false;
        const auto scene = detail::collectWidgetsReplayScene(&window, options, ids, &truncated);
        const bool rasterText = test.name == "QGraphicsView" || test.name == "QSplashScreen" || test.name == "QOpenGLWidget";
        auto result = inspect(test.name, "widgets", scene, rasterText ? QStringList{} : test.expected);
        if (rasterText) {
            auto* view = qobject_cast<QGraphicsView*>(control);
            const auto frame = frameWithId(scene, ids.get(view ? view->viewport() : control));
            assert(frame.value("type") == (maskImages || maskText ? "placeholder" : "image"));
            result.insert("pixelTextToReview", QJsonArray::fromStringList(test.expected));
        }
        result.insert("runtimeClass", control->metaObject()->className());
        result.insert("imagePrivacy", maskImages ? "mask all images" : "allow synthetic fixture images");
        result.insert("textPrivacy", maskText ? "mask all text" : "allow synthetic fixture text");
#if defined(GUANCE_COVERAGE_PRINT)
        if (test.name == "QPrintPreviewWidget" || test.name == "QPrintPreviewDialog") {
            auto* view = control->findChild<QGraphicsView*>();
            assert(view);
            const auto frame = frameWithId(scene, ids.get(view->viewport()));
            result.insert("fixtureDiagnostics", QJsonObject{{"previewFrameId", frame.value("id")},
                {"previewFrameType", frame.value("type")}});
            if (maskImages || maskText) {
                assert(frame.value("type") == "placeholder" && !frame.contains("base64"));
            } else {
                const auto png = QByteArray::fromBase64(frame.value("base64").toString().toLatin1());
                const auto page = QImage::fromData(png, "PNG");
                assert(!page.isNull());
                bool hasBlueRectangle = false;
                for (int y = 0; y < page.height() && !hasBlueRectangle; ++y)
                    for (int x = 0; x < page.width(); ++x)
                        if (page.pixelColor(x,y) == QColor("#246ac6")) { hasBlueRectangle = true; break; }
                assert(hasBlueRectangle);
            }
        }
#endif
#if defined(GUANCE_COVERAGE_VIDEO)
        if(auto* player=control->findChild<QMediaPlayer*>()) result.insert("fixtureDiagnostics", QJsonObject{
            {"mediaStatus",int(player->mediaStatus())},{"error",player->errorString()},
            {"positionMs",double(player->position())},
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
            {"state",int(player->playbackState())},{"videoAvailable",player->hasVideo()}
#else
            {"state",int(player->state())},{"videoAvailable",player->isVideoAvailable()}
#endif
        });
#endif
        result.insert("truncated", truncated);
        if (!output.isEmpty()) {
            const QString stem = "widgets-" + test.name;
            QPixmap original;
            if (test.name == "QVideoWidget") {
                // The video swap chain may be absent from the window DC. Capture the
                // composited client area and visually verify the synthetic frame.
                window.raise();
                window.activateWindow();
                settle(app, 100);
                original = grabVideoClient(&window);
            } else {
                original = window.grab();
            }
            original.save(output + "/" + stem + ".png");
            writeJson(output + "/" + stem + ".json", QJsonObject{{"width", window.width()}, {"height", window.height()}, {"wireframes", scene}});
            result.insert("stem", stem);
        }
        results.append(result);
        window.hide();
        app.processEvents();
    }
}

#if defined(GUANCE_COVERAGE_PRINT)
// Native dialogs must run as real modal windows. A request file lets the visual
// reviewer freeze a scene while the unchanged OS dialog is still on screen.
int captureNativeDialog(const QString& name, const QString& output) {
    if (output.isEmpty() || (name != "QPrintDialog" && name != "QPageSetupDialog")) return 2;
    const auto printerInfo = QPrinterInfo::printerInfo("Microsoft Print to PDF");
    if (printerInfo.isNull()) {
        writeJson(output + "/native-error.json", QJsonObject{{"error", "Microsoft Print to PDF unavailable; fixture not opened"}});
        return 3;
    }
    QPrinter printer(printerInfo, QPrinter::ScreenResolution);
    QWidget owner;
    owner.setWindowTitle("Native dialog coverage - " + name + " - Qt " + QT_VERSION_STR);
    auto* layout = new QVBoxLayout(&owner);
    layout->addWidget(new QLabel("Visual coverage fixture. Cancel the native dialog. No print job is created."));
    owner.show();
    std::unique_ptr<QDialog> dialog;
    if (name == "QPrintDialog") dialog.reset(new QPrintDialog(&printer, &owner));
    else dialog.reset(new QPageSetupDialog(&printer, &owner));
    Sdk::instance().setReplayTextPrivacy(dialog.get(), ReplayTextPrivacy::allow);
    Sdk::instance().setReplayImagePrivacy(dialog.get(), ReplayImagePrivacy::maskNone);
    detail::ReplayNodeIds ids;
    ReplayOptions options;
    const QString stem = "widgets-" + name;
    QTimer snapshot;
    snapshot.setInterval(250);
    int ticks = 0;
    QObject::connect(&snapshot, &QTimer::timeout, [&] {
        ++ticks;
        if (!QFile::exists(output + "/capture.request")) return;
        bool truncated = false;
        const auto scene = detail::collectWidgetsReplayScene(dialog.get(), options, ids, &truncated);
        const auto now = QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs);
        writeJson(output + "/" + stem + ".json", QJsonObject{{"width", dialog->width()}, {"height", dialog->height()}, {"wireframes", scene}});
        auto result = inspect(name, "widgets", scene, {});
        result.insert("stem", stem);
        result.insert("runtimeClass", dialog->metaObject()->className());
        result.insert("captureMethod", "Independent Windows native modal screenshot + Qt QWidget collector while modal is open");
        result.insert("fixtureDiagnostics", QJsonObject{{"capturedAtUtc", now}, {"timerTicks", ticks},
            {"qWidgetVisible", dialog->isVisible()}, {"qWidgetChildren", dialog->findChildren<QWidget*>().size()},
            {"printer", printer.printerName()}, {"outputFormat", int(printer.outputFormat())}, {"truncated", truncated}});
        writeJson(output + "/manifest.json", QJsonObject{{"qtVersion", QT_VERSION_STR}, {"platform", QGuiApplication::platformName()}, {"cases", QJsonArray{result}}});
        QFile::remove(output + "/capture.request");
        qInfo().noquote() << "Native snapshot" << name << now << "frames" << scene.size();
    });
    snapshot.start();
    qInfo().noquote() << "Opening native" << name << "Qt" << QT_VERSION_STR;
    const int result = dialog->exec();
    snapshot.stop();
    // No QPainter, QPrinter::newPage, or print submission exists in this mode.
    writeJson(output + "/native-finished.json", QJsonObject{{"dialogResult", result}, {"timerTicks", ticks}, {"printSubmitted", false}});
    return 0;
}
#endif

#if defined(GUANCE_WINDOWS_QT_TEST_QML)
void verifyQml(QApplication& app) {
    QQmlEngine engine;
    QQmlComponent component(&engine);
    component.setData(R"(
        import QtQuick 2.15
        import QtQuick.Controls 2.15
        Rectangle {
            width: 500; height: 300; color: "white"
            CheckBox { objectName: "check"; text: "Option"; checked: true }
            ProgressBar { objectName: "progress"; y: 40; width: 250; value: 0.25 }
            Rectangle { y: 80; width: 100; height: 30; color: "white"; border.width: 2; border.color: "blue" }
            Text { y: 120; text: "<b>Rich label</b>"; textFormat: Text.RichText }
            TextField { y: 160; text: "PRIVATE-QML-PASSWORD"; echoMode: TextInput.Password }
            Slider { objectName: "slider"; y: 220; width: 250; value: 0.25 }
            ListView { x: 300; width: 180; height: 75; model: ["Public delegate"]; delegate: Text { text: modelData; height: 25 } }
            Canvas { objectName: "canvas"; x: 300; y: 90; width: 40; height: 40
                onPaint: { var c = getContext("2d"); c.fillStyle = "blue"; c.fillRect(0, 0, width, height) }
            }
            Rectangle { x: 300; y: 90; width: 40; height: 40; color: "red" }
        }
    )", QUrl("qrc:/verify-control-coverage.qml"));
    assert(component.isReady());
    std::unique_ptr<QQuickItem> root(qobject_cast<QQuickItem*>(component.create()));
    assert(root);
    QQuickWindow window;
    window.resize(500, 300); root->setParentItem(window.contentItem());
    Sdk::instance().setReplayTextPrivacy(root.get(), ReplayTextPrivacy::allow);
    window.show(); app.processEvents(); window.grabWindow();
    detail::ReplayNodeIds ids;
    ReplayOptions options;
    auto before = detail::collectQmlReplayScene(&window, options, ids);
    auto* canvas = root->findChild<QQuickItem*>("canvas");
    assert(canvas);
    const int canvasId = ids.get(canvas);
    assert(!frameWithId(before, canvasId).contains("base64"));
    Sdk::instance().setReplayImagePrivacy(canvas, ReplayImagePrivacy::maskNone);
    settle(app, 200);
    auto canvasFrame = [&] { return frameWithId(detail::collectQmlReplayScene(&window, options, ids), canvasId); };
    const auto image = QImage::fromData(QByteArray::fromBase64(canvasFrame().value("base64").toString().toLatin1()), "PNG");
    assert(!image.isNull() && image.pixelColor(image.width()/2, image.height()/2) == QColor(Qt::blue));
    Sdk::instance().setReplayTextPrivacy(canvas, ReplayTextPrivacy::maskAll);
    assert(!canvasFrame().contains("base64"));
    Sdk::instance().clearReplayPrivacy(canvas);
    uniqueIds(before);
    assert(!frameWithId(before, ids.get(root.get())).contains("border"));
    assert(!hasText(before, "PRIVATE-QML-PASSWORD"));
    assert(hasText(before, QString(QChar(0x2713))));
    assert(hasText(before, "Rich label") && !hasText(before, "<b>"));
    assert(hasText(before, "Public delegate"));
    bool blueBorder = false;
    for (const auto value : before) {
        const auto border = value.toObject().value("border").toObject();
        blueBorder |= border.value("width").toDouble() == 2 && border.value("color") == "#0000ff";
    }
    assert(blueBorder);
    auto* slider = root->findChild<QQuickItem*>("slider"); assert(slider);
    auto* handle = slider->property("handle").value<QQuickItem*>(); assert(handle);
    const auto handleFrame = frameWithId(before, ids.get(handle));
    assert(handleFrame.value("width").toDouble() == qRound(handle->width()));
    assert(handleFrame.value("height").toDouble() == qRound(handle->height()));
    auto* progress = root->findChild<QQuickItem*>("progress"); assert(progress);
    progress->setProperty("value", 0.75); app.processEvents(); window.grabWindow();
    const auto after = detail::collectQmlReplayScene(&window, options, ids);
    uniqueIds(after);
    bool full = false;
    const auto change = detail::replaySceneChange(before, after, 1000, full);
    assert(!change.isEmpty());
    Sdk::instance().setReplayTextPrivacy(root.get(), ReplayTextPrivacy::maskAll);
    assert(!hasText(detail::collectQmlReplayScene(&window, options, ids), "Public delegate"));
    QObject owner;
    QQuickItem delegate;
    delegate.setParent(&owner);
    delegate.setParentItem(root.get());
    Sdk::instance().setReplayTextPrivacy(root.get(), ReplayTextPrivacy::allow);
    Sdk::instance().setReplayTextPrivacy(&owner, ReplayTextPrivacy::maskAll);
    assert(Sdk::instance().resolvedReplayPrivacy(&delegate).text == ReplayTextPrivacy::maskAll);
    Sdk::instance().clearReplayPrivacy(&owner);
    assert(Sdk::instance().resolvedReplayPrivacy(&delegate).text == ReplayTextPrivacy::allow);
    Sdk::instance().setReplayTextPrivacy(root.get(), ReplayTextPrivacy::maskAll);
    Sdk::instance().setReplayTextPrivacy(&delegate, ReplayTextPrivacy::allow);
    assert(Sdk::instance().resolvedReplayPrivacy(&delegate).text == ReplayTextPrivacy::allow);
    window.hide();
}

void captureQml(QApplication& app, const QString& output, QJsonArray& results) {
    const auto& cases = qmlCases();
    QQmlEngine engine;
    auto* tableModel=model(&engine);
    auto* treeModel=model(&engine); treeModel->item(0)->appendRow(new QStandardItem("Tree child"));
    auto* selectionModel=new QItemSelectionModel(tableModel,&engine);
    engine.rootContext()->setContextProperty("fixtureTableModel",tableModel);
    engine.rootContext()->setContextProperty("fixtureTreeModel",treeModel);
    engine.rootContext()->setContextProperty("fixtureSelectionModel",selectionModel);
    int caseIndex=0;
    for (const auto& test : cases) {
        if(!selectedCase("qml",test.first,caseIndex++,45))continue;
        qInfo().noquote()<<"Capturing qml/"+test.first;
        QQmlComponent component(&engine);
        const QByteArray source = qmlFixtureDocument(test.first,test.second).toUtf8();
        component.setData(source, QUrl("qrc:/control-coverage.qml"));
        std::unique_ptr<QObject> root(component.create());
        if (!root) {
            results.append(QJsonObject{{"id", test.first}, {"family", "qml"}, {"error", component.errorString()}});
            continue;
        }
        std::unique_ptr<QQuickWindow> hostWindow;
        auto* targetWindow=qobject_cast<QQuickWindow*>(root.get());
        if(!targetWindow) { hostWindow=std::make_unique<QQuickWindow>(); targetWindow=hostWindow.get(); targetWindow->resize(380,220); qobject_cast<QQuickItem*>(root.get())->setParentItem(targetWindow->contentItem()); }
        auto& window=*targetWindow;
        window.setTitle("Qt Quick control coverage");
        const bool maskText = app.arguments().contains("--mask-text");
        Sdk::instance().setReplayTextPrivacy(root.get(), maskText ? ReplayTextPrivacy::maskAll : ReplayTextPrivacy::allow);
        const bool maskImages = app.arguments().contains("--mask-images");
        Sdk::instance().setReplayImagePrivacy(root.get(), maskImages ? ReplayImagePrivacy::maskAll : ReplayImagePrivacy::maskNone);
        window.show();
        if (QStringList{"Menu", "Popup", "Dialog", "ToolTip", "Drawer"}.contains(test.first)) for (auto* object : root->findChildren<QObject*>()) {
            if (object->metaObject()->indexOfProperty("opened") < 0) continue;
            // Keep popup fixtures inside the captured Quick window. Native
            // OS popup windows require separate lifecycle/coordinate coverage.
            if (object->metaObject()->indexOfProperty("popupType") >= 0) object->setProperty("popupType", 0);
            QMetaObject::invokeMethod(object, "open");
        }
        for (int i = 0; i < 3; ++i) { app.processEvents(); window.update(); }
        settle(app, 200);
        if (test.first == "BusyIndicator" && app.arguments().contains("--stop-busy-indicator")) {
            auto* busy = root->findChild<QQuickItem*>("fixtureBusyIndicator");
            if (!busy || !busy->setProperty("running", false)) qFatal("Cannot stop BusyIndicator fixture");
            settle(app, 400);
        }
        if(test.first=="SelectionRectangle") {
            const auto mouse=[&](QEvent::Type type,QPointF pos,Qt::MouseButton button,Qt::MouseButtons buttons) {
                QMouseEvent event(type,pos,window.mapToGlobal(pos.toPoint()),button,buttons,Qt::NoModifier);
                QCoreApplication::sendEvent(&window,&event); settle(app,100);
            };
            mouse(QEvent::MouseButtonPress,QPointF(45,45),Qt::LeftButton,Qt::LeftButton);
            mouse(QEvent::MouseMove,QPointF(75,75),Qt::NoButton,Qt::LeftButton);
            mouse(QEvent::MouseMove,QPointF(240,135),Qt::NoButton,Qt::LeftButton);
            mouse(QEvent::MouseButtonRelease,QPointF(240,135),Qt::LeftButton,Qt::NoButton);
        }
        // grabWindow synchronizes scene graph rendering before collecting geometry.
        const QImage original = test.first=="WindowContainer" ? window.screen()->grabWindow(window.winId()).toImage() : window.grabWindow();
        detail::ReplayNodeIds ids;
        ReplayOptions options;
        const auto scene = detail::collectQmlReplayScene(&window, options, ids);
#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
        if (test.first == "TreeView") {
            const QStringList rows{"record-0", "Tree child", "record-1", "record-2", "record-3"};
            QStringList labels;
            for (const auto& value : scene) {
                const auto frame = value.toObject();
                const auto label = frame.value("text").toString();
                if (rows.contains(label)) labels.append(label);
                // A full-row image in this text-only fixture would paint the row labels twice
                // and could expose their original pixels even with text masking enabled.
                if (frame.value("type") == "image" && frame.value("width").toDouble() >= 230)
                    qFatal("Legacy TreeView captured a composited row image");
            }
            if (labels != (maskText ? QStringList{} : rows))
                qFatal("Unexpected legacy TreeView row labels");
        }
#endif
        if ((test.first == "HorizontalHeaderView" || test.first == "VerticalHeaderView") && !maskText) {
            QStringList labels;
            for (const auto& value : scene) {
                const auto frame = value.toObject();
                if (frame.value("type") == "text") labels.append(frame.value("text").toString());
            }
            labels.sort();
            assert(labels == (QStringList{"record-0","record-1","record-2","record-3"}));
        }
        if (test.first == "MonthGrid" && !maskText) {
            QStringList visibleDates;
            for (const auto& value : scene) {
                const auto frame = value.toObject();
                if (frame.value("type") == "text" && frame.value("shapeStyle").toObject().value("opacity").toDouble(1) > 0)
                    visibleDates.append(frame.value("text").toString());
            }
            QStringList expected;
            for (int day = 1; day <= 30; ++day) expected.append(QString::number(day));
            assert(visibleDates == expected);
        }
        auto result = inspect(test.first, "qml", scene, {});
        result.insert("runtimeClass", root->metaObject()->className());
        result.insert("textPrivacy", maskText ? "mask all text" : "allow synthetic fixture text");
        result.insert("imagePrivacy", maskImages ? "mask all images" : "allow synthetic fixture images");
        if (!output.isEmpty()) {
            const QString stem = "qml-" + test.first;
            original.save(output + "/" + stem + ".png");
            writeJson(output + "/" + stem + ".json", QJsonObject{{"width", window.width()}, {"height", window.height()}, {"wireframes", scene}});
            result.insert("stem", stem);
        }
        results.append(result);
        window.hide();
        // Detach before the temporary host window destroys its contentItem.
        if(hostWindow) qobject_cast<QQuickItem*>(root.get())->setParentItem(nullptr);
    }
}
#endif
} // namespace

int main(int argc, char** argv) {
    QApplication app(argc, argv);
    QString output;
    const auto arguments = app.arguments();
    if(arguments.contains("--shader-inventory")) {
        QJsonArray entries; QDirIterator it(":",QStringList{"*.qsb"},QDir::Files,QDirIterator::Subdirectories);
        while(it.hasNext())entries.append(it.next());
        writeJson(arguments.value(arguments.indexOf("--shader-inventory")+1),entries); return 0;
    }
    if (arguments.contains("--verify")) {
        verifyWidgets(app);
#if defined(GUANCE_WINDOWS_QT_TEST_QML)
        verifyQml(app);
#endif
    }
    const int outputIndex = arguments.indexOf("--output");
    if (outputIndex >= 0) { output = arguments.value(outputIndex + 1); assert(!output.isEmpty()); QDir().mkpath(output); }
#if defined(GUANCE_COVERAGE_PRINT)
    if (arguments.contains("--native-dialog"))
        return captureNativeDialog(arguments.value(arguments.indexOf("--native-dialog") + 1), output);
#endif
    QJsonArray results;
    captureWidgets(app, output, results);
#if defined(GUANCE_WINDOWS_QT_TEST_QML)
    captureQml(app, output, results);
#endif
    if (!output.isEmpty()) writeJson(output + "/manifest.json", QJsonObject{{"qtVersion", QT_VERSION_STR}, {"platform", QGuiApplication::platformName()}, {"cases", results}});
    int missing = 0, unavailable = 0;
    for (const auto value : results) {
        const auto item = value.toObject();
        missing += item.value("missingText").toArray().size();
        if (item.contains("error")) { ++unavailable; qWarning().noquote() << item.value("id").toString() << item.value("error").toString(); }
    }
    qInfo() << "Qt control coverage:" << results.size() << "cases," << missing << "missing text markers," << unavailable << "unavailable cases";
    return 0;
}
