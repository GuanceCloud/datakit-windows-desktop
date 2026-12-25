#include "guance_qt.hpp"
#include "guance_qt_widgets.hpp"
#include "../src/guance_qt_internal.hpp"
#include "../src/guance_qt_replay_scene.hpp"

#include <QApplication>
#include <QAbstractItemView>
#include <QComboBox>
#include <QDialog>
#include <QHeaderView>
#include <QKeyEvent>
#include <QLabel>
#include <QPainter>
#include <QPlainTextEdit>
#include <QProxyStyle>
#include <QScrollArea>
#include <QScrollBar>
#include <QStandardItemModel>
#include <QStyledItemDelegate>
#include <QStyleFactory>
#include <QStyleOption>
#include <QTableView>
#include <QTabWidget>
#include <QTabBar>
#include <QVBoxLayout>
#include <cassert>
#include <cstdio>

#if defined(GUANCE_WINDOWS_QT_TEST_QML)
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickWindow>
#endif

using namespace guance::qt;

QJsonObject findFrameAt(const QJsonArray& frames, int id, int line) {
    for (const auto value : frames) if (value.toObject().value("id").toInt() == id) return value.toObject();
    std::fprintf(stderr, "Expected frame %d at test line %d; captured %d frames\n", id, line, int(frames.size()));
    assert(false && "Missing frame");
    return {};
}
#define findFrame(frames, id) findFrameAt(frames, id, __LINE__)

void testDiff() {
    const QJsonObject first{{"id", 1}, {"type", "shape"}, {"y", 0}, {"clip", QJsonObject{}}};
    auto moved = first;
    moved.insert("y", -20);
    bool full = false;
    auto record = QJsonDocument::fromJson(detail::replaySceneChange({}, {first}, 1, full)).object();
    assert(full && record.value("type").toInt() == 10);
    assert(detail::replaySceneChange({first}, {first}, 2, full).isEmpty());
    record = QJsonDocument::fromJson(detail::replaySceneChange({first}, {moved}, 3, full)).object();
    assert(!full && record.value("type").toInt() == 11);
    assert(record.value("data").toObject().value("updates").toArray().size() == 1);
    auto second = first; second.insert("id", 2);
    record = QJsonDocument::fromJson(detail::replaySceneChange({first}, {first, second}, 4, full)).object();
    assert(!full && record.value("data").toObject().value("adds").toArray().size() == 1);
    record = QJsonDocument::fromJson(detail::replaySceneChange({first, second}, {second}, 5, full)).object();
    assert(!full && record.value("data").toObject().value("removes").toArray().size() == 1);
    detail::replaySceneChange({first, second}, {second, first}, 6, full);
    assert(full); // Existing player z-index semantics require a new ordered baseline.
    detail::replaySceneChange({first}, {second, first}, 7, full);
    assert(full);
    QJsonObject clipped;
    detail::setReplayClip(clipped, QRectF(10, -20, 100, 80), QRectF(10, 0, 100, 40));
    assert(clipped.value("clip").toObject().value("top").toInt() == 20);
    assert(clipped.value("clip").toObject().value("bottom").toInt() == 20);
    detail::setReplayClip(clipped, QRectF(10, 0, 100, 40), QRectF(10, 0, 100, 40));
    assert(clipped.value("clip").toObject().value("top").toInt() == 0);
    auto image = first;
    image.insert("type", "image");
    image.insert("base64", QString(1000000, QLatin1Char('a')));
    const auto bounded = detail::boundReplayScene({image});
    assert(bounded.at(0).toObject().value("type") == "placeholder");
    assert(!bounded.at(0).toObject().contains("base64"));
    detail::ReplayNodeIds identities;
    auto* object = new QObject;
    const int oldId = identities.get(object);
    delete object;
    identities.prune();
    QObject replacement;
    assert(identities.get(&replacement) != oldId);
    detail::ReplayNodeIds nearWebViewRange(900000);
    nearWebViewRange.prune();
    assert(nearWebViewRange.epoch() == 1 && nearWebViewRange.get(&replacement) == 1);
}

void testComboPopup(QApplication& app) {
    assert(WidgetsInstrumentation::install());
    QWidget window;
    window.resize(640, 480);
    QComboBox combo(&window);
    combo.setEditable(true);
    combo.addItems({"First", "Second"});
    combo.setGeometry(90, 80, 160, 28);
    window.show();
    app.processEvents();
    assert(detail::isAutomaticViewWindow(&window));
    combo.showPopup();
    app.processEvents();
    auto* popup = combo.view()->window();
    assert(popup->isVisible() && popup != &window);
    assert(detail::isAutomaticViewWindow(&window));
    detail::ReplayNodeIds ids;
    const auto open = detail::collectWidgetsReplayScene(&window, {}, ids);
    const auto root = findFrame(open, ids.get(&window));
    assert(root.value("width").toInt() == 640 && root.value("height").toInt() == 480);
    const auto overlay = findFrame(open, ids.get(popup));
    const auto offset = window.mapFromGlobal(popup->mapToGlobal(QPoint()));
    assert(overlay.value("x").toInt() == offset.x() && overlay.value("y").toInt() == offset.y());
    assert(overlay.value("clip").toObject().value("top").toInt() == 0);

    combo.view()->setCurrentIndex(combo.model()->index(1, 0));
    QKeyEvent select(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier);
    QApplication::sendEvent(combo.view(), &select);
    app.processEvents();
    assert(combo.currentIndex() == 1 && !popup->isVisible());
    assert(detail::isAutomaticViewWindow(&window));
    const auto closed = detail::collectWidgetsReplayScene(&window, {}, ids);
    for (const auto frame : closed) assert(frame.toObject().value("id").toInt() != ids.get(popup));

    QDialog dialog(&window);
    dialog.show();
    app.processEvents();
    assert(detail::isAutomaticViewWindow(&dialog));
    WidgetsInstrumentation::uninstall();
}

void testWidgets(QApplication& app) {
    QWidget window;
    window.resize(500, 500);
    auto* layout = new QVBoxLayout(&window);
    auto* tabs = new QTabWidget(&window);
    tabs->addTab(new QWidget, "first-tab");
    tabs->addTab(new QWidget, "second-tab");
    layout->addWidget(tabs);
    auto* scroll = new QScrollArea(&window);
    auto* content = new QWidget;
    auto* rows = new QVBoxLayout(content);
    for (int i = 0; i < 20; ++i) {
        auto* row = new QLabel(QStringLiteral("row-%1").arg(i), content);
        row->setFixedHeight(50);
        rows->addWidget(row);
    }
    scroll->setWidget(content);
    scroll->setWidgetResizable(true);
    layout->addWidget(scroll, 1);
    auto* editor = new QPlainTextEdit(&window);
    editor->setPlainText("status-text");
    editor->setMaximumHeight(60);
    layout->addWidget(editor);
    window.show();
    app.processEvents();
    Sdk::instance().setReplayTextPrivacy(&window, ReplayTextPrivacy::allow);
    ReplayOptions options;
    detail::ReplayNodeIds ids;
    const auto before = detail::collectWidgetsReplayScene(&window, options, ids);
    int tabLabels = 0;
    for (const auto value : before) {
        const auto text = value.toObject().value("text").toString();
        if (text == "first-tab" || text == "second-tab") ++tabLabels;
    }
    assert(tabLabels == 2);
    assert(findFrame(before, ids.get(editor)).value("type") == "shape");
    assert(findFrame(before, ids.get(editor->viewport())).value("text") == "status-text");
    const int contentId = ids.get(content);
    const int initialY = findFrame(before, contentId).value("y").toInt();
    QJsonArray previous = before;
    for (const int position : {100, 200, 75, 0}) {
        scroll->verticalScrollBar()->setValue(position);
        app.processEvents();
        const auto current = detail::collectWidgetsReplayScene(&window, options, ids);
        const auto frame = findFrame(current, contentId);
        assert(frame.value("y").toInt() == initialY - position);
        assert(frame.value("clip").toObject().value("top").toInt() >= position);
        bool full = false;
        const auto delta = detail::replaySceneChange(previous, current, position + 1000, full);
        assert(!full && !delta.isEmpty());
        previous = current;
    }
    Sdk::instance().setReplayHidden(content, true);
    auto hidden = detail::collectWidgetsReplayScene(&window, options, ids);
    assert(findFrame(hidden, contentId).value("type") == "placeholder");
    for (const auto value : hidden) assert(!value.toObject().value("text").toString().startsWith("row-"));
    options.maxNodeCount = 3;
    bool truncated = false;
    const auto limited = detail::collectWidgetsReplayScene(&window, options, ids, &truncated);
    assert(truncated && limited.size() <= 3);
}

void testTableReplay(QApplication& app) {
    // Emulate both native selection policies without depending on the desktop theme.
    class TableStyle final : public QProxyStyle {
    public:
        TableStyle() : QProxyStyle(QStyleFactory::create("Fusion")) {}
        bool preserveForeground = true;
        void drawControl(ControlElement element, const QStyleOption* option, QPainter* painter,
                         const QWidget* widget = nullptr) const override {
            if (element == CE_HeaderSection) {
                painter->fillRect(option->rect, QColor("#405060"));
                return;
            }
            if (element == CE_ItemViewItem && option->state.testFlag(State_Selected) && preserveForeground) {
                auto item = *qstyleoption_cast<const QStyleOptionViewItem*>(option);
                item.palette.setBrush(QPalette::HighlightedText, item.palette.brush(QPalette::Text));
                QProxyStyle::drawControl(element, &item, painter, widget);
                return;
            }
            QProxyStyle::drawControl(element, option, painter, widget);
        }
    } style;
    class Tags final : public QStyledItemDelegate {
    public:
        void paint(QPainter* p, const QStyleOptionViewItem& option, const QModelIndex&) const override {
            p->save();
            p->setClipRect(option.rect);
            p->translate(option.rect.topLeft());
            p->fillRect(QRect(2, 2, 96, 22), Qt::yellow);
            p->setPen(Qt::red);
            p->drawText(QPointF(5.5, 18), QStringLiteral("first"));
            p->setPen(Qt::blue);
            p->drawText(QPointF(55.5, 18), QStringLiteral("next"));
            p->drawText(QPointF(200, 18), QStringLiteral("clipped"));
            p->restore();
        }
    } tags;
    QStandardItemModel model(1, 2);
    const auto selected = model.index(0, 0), decorated = model.index(0, 1);
    model.setData(selected, "value");
    model.setData(selected, QBrush(QColor("#bf3636")), Qt::ForegroundRole);
    model.setData(decorated, "model");
    QTableView table;
    table.setStyle(&style);
    QPalette palette = table.palette();
    palette.setColor(QPalette::Active, QPalette::Highlight, Qt::blue);
    palette.setColor(QPalette::Inactive, QPalette::Highlight, QColor("#d5d6d7"));
    palette.setColor(QPalette::HighlightedText, QColor("#182028"));
    table.setPalette(palette);
    table.setModel(&model);
    table.setFocusPolicy(Qt::NoFocus);
    table.setCurrentIndex(selected);
    table.setItemDelegateForColumn(1, &tags);
    table.setColumnWidth(1, 120);
    table.setRowHeight(0, 32);
    table.resize(350, 130);
    auto* header = table.horizontalHeader();
    header->setStyle(&style);
    header->setSortIndicator(0, Qt::AscendingOrder);
    header->setSortIndicatorShown(true);
    table.show();
    app.processEvents();
    auto& sdk = Sdk::instance();
    sdk.setReplayTextPrivacy(&table, ReplayTextPrivacy::allow);
    sdk.setReplayImagePrivacy(&table, ReplayImagePrivacy::maskNone);
    detail::ReplayNodeIds ids;
    ReplayOptions options;
    auto collect = [&] { return detail::collectWidgetsReplayScene(&table, options, ids); };
    const auto scene = collect();
    const auto cell = findFrame(scene, ids.getModelIndex(&table, selected, 0));
    assert(cell["shapeStyle"].toObject()["backgroundColor"] == "#d5d6d7");
    const auto section = findFrame(scene, ids.get(header->viewport(), 1));
    assert(section["shapeStyle"].toObject()["backgroundColor"] == "#405060");
    const auto labelId = ids.getModelIndex(&table, selected, 4);
    assert(findFrame(scene, labelId)["textStyle"].toObject()["color"] == "#bf3636");
    model.setData(selected, QBrush(QColor("#13835b")), Qt::ForegroundRole);
    assert(findFrame(collect(), labelId)["textStyle"].toObject()["color"] == "#13835b");
    style.preserveForeground = false;
    assert(findFrame(collect(), labelId)["textStyle"].toObject()["color"] == "#182028");
    const auto box = findFrame(scene, ids.getModelIndex(&table, decorated, 6));
    const auto first = findFrame(scene, ids.getModelIndex(&table, decorated, 7));
    const auto next = findFrame(scene, ids.getModelIndex(&table, decorated, 8));
    assert(box["shapeStyle"].toObject()["backgroundColor"] == "#ffff00");
    assert(first["text"] == "first" && next["text"] == "next");
    assert(first["textStyle"].toObject()["color"] != next["textStyle"].toObject()["color"]);
    assert(first["x"].toInt() > box["x"].toInt() && next["x"].toInt() > first["x"].toInt());
    assert(!QJsonDocument(scene).toJson().contains("clipped"));
    const auto arrowId = ids.get(header->viewport(), -1);
    const auto ascending = findFrame(scene, arrowId);
    assert(ascending["type"] == "image" && !ascending["base64"].toString().isEmpty());
    header->setSortIndicator(1, Qt::DescendingOrder);
    const auto descending = findFrame(collect(), arrowId);
    assert(descending["x"].toInt() > ascending["x"].toInt() && descending["base64"] != ascending["base64"]);
    header->setSortIndicatorShown(false);
    for (const auto frame : collect()) assert(frame.toObject()["id"].toInt() != arrowId);
    sdk.setReplayTextPrivacy(&table, ReplayTextPrivacy::maskAll);
    const auto masked = QJsonDocument(collect()).toJson();
    assert(!masked.contains("first") && !masked.contains("next") && !masked.contains("model"));
    sdk.setReplayTextPrivacy(&table, ReplayTextPrivacy::allow);
    sdk.setReplayImagePrivacy(&table, ReplayImagePrivacy::maskAll);
    const auto fallback = QJsonDocument(collect()).toJson();
    assert(!fallback.contains("first") && fallback.contains("model"));
}

// A detailed image can take longer to compress than the entire GUI capture
// budget. Rejection by the encoded byte limit must not hide later controls.
void testReplayImageBudget(QApplication& app) {
    QWidget window;
    window.resize(320, 140);
    QLabel image(&window), tail(&window);
    image.setGeometry(0, 0, 100, 100);
    tail.setGeometry(110, 0, 200, 30);
    tail.setText("after-image");
    QImage pixels(1024, 1024, QImage::Format_RGB32);
    quint32 seed = 42;
    for (int y = 0; y < pixels.height(); ++y) {
        auto* row = reinterpret_cast<QRgb*>(pixels.scanLine(y));
        for (int x = 0; x < pixels.width(); ++x) {
            seed = seed * 1664525u + 1013904223u;
            row[x] = 0xff000000u | (seed >> 8);
        }
    }
    image.setPixmap(QPixmap::fromImage(pixels));
    auto& sdk = Sdk::instance();
    sdk.setReplayTextPrivacy(&window, ReplayTextPrivacy::allow);
    sdk.setReplayImagePrivacy(&window, ReplayImagePrivacy::maskNone);
    window.show();
    app.processEvents();
    detail::ReplayNodeIds ids;
    ReplayOptions options;
    options.maxImageBytes = 32768;
    bool truncated = false;
    const auto frames = detail::collectWidgetsReplayScene(&window, options, ids, &truncated);
    std::fprintf(stderr, "image budget: truncated=%d, frames=%d\n", int(truncated), int(frames.size()));
    assert(!truncated && "PNG encoding consumed the GUI traversal budget");
    const auto first = findFrame(frames, ids.get(&image));
    assert(first["type"] == "placeholder" && !first.contains("base64"));
    assert(findFrame(frames, ids.get(&tail))["text"] == "after-image");
}

void testCustomPainting(QApplication& app) {
    class Chart final : public QWidget {
    public:
        using QWidget::QWidget;
        QColor bar = Qt::blue;
        void paintEvent(QPaintEvent*) override {
            QPainter p(this);
            p.fillRect(rect(), Qt::white);
            p.fillRect(0, 30, width(), 12, bar);
        }
    };
    QWidget window;
    window.resize(120, 100);
    QWidget viewport(&window);
    viewport.setGeometry(10, 10, 80, 60);
    Chart chart(&viewport);
    chart.setGeometry(0, -20, 80, 100);
    QLabel privateChild(&chart);
    privateChild.setGeometry(0, 30, 80, 12);
    privateChild.setStyleSheet("background:red");
    privateChild.setText("private child");
    auto& sdk = Sdk::instance();
    sdk.setReplayHidden(&privateChild);
    sdk.setReplayTextPrivacy(&window, ReplayTextPrivacy::allow);
    sdk.setReplayImagePrivacy(&window, ReplayImagePrivacy::maskNone);
    window.show();
    app.processEvents();
    detail::ReplayNodeIds ids;
    ReplayOptions options;
    auto collect = [&] {
        bool truncated = false;
        const auto frames = detail::collectWidgetsReplayScene(&window, options, ids, &truncated);
        assert(!truncated && "Custom painting did not produce a complete capture");
        return frames;
    };
    const int chartId = ids.get(&chart);
    const auto before = collect();
    auto frame = findFrame(before, chartId);
    assert(frame["type"] == "image" && frame["x"] == 10 && frame["y"] == 10);
    assert(frame["width"] == 80 && frame["height"] == 60);
    auto pixel = [](const QJsonObject& image) {
        return QImage::fromData(QByteArray::fromBase64(image["base64"].toString().toLatin1()), "PNG").pixelColor(5, 12);
    };
    assert(pixel(frame) == QColor(Qt::blue));
    assert(findFrame(before, ids.get(&privateChild))["type"] == "placeholder");
    assert(findFrame(before, ids.get(&viewport))["type"] == "shape");
    chart.bar = Qt::green;
    chart.update();
    const auto after = collect();
    assert(pixel(findFrame(after, chartId)) == QColor(Qt::green));
    bool full = true;
    assert(!detail::replaySceneChange(before, after, 1000, full).isEmpty() && !full);
    auto hasNoImage = [&] { return !findFrame(collect(), chartId).contains("base64"); };
    sdk.setReplayTextPrivacy(&chart, ReplayTextPrivacy::maskAllInputs);
    assert(hasNoImage());
    sdk.clearReplayPrivacy(&chart);
    sdk.setReplayImagePrivacy(&chart, ReplayImagePrivacy::maskAll);
    assert(hasNoImage());
    sdk.setReplayImagePrivacy(&chart, ReplayImagePrivacy::maskLargeOnly);
    options.largeImagePrivacyThreshold = 10;
    assert(hasNoImage());
    sdk.clearReplayPrivacy(&chart);
    options.maxImageBytes = 2;
    assert(hasNoImage());
    sdk.setReplayHidden(&chart);
    assert(findFrame(collect(), chartId)["type"] == "placeholder");
}

#if defined(GUANCE_WINDOWS_QT_TEST_QML)
void testQml(QApplication& app) {
    QQmlEngine engine;
    QQmlComponent component(&engine);
    component.setData(R"(
        import QtQuick 2.15
        import QtQuick.Controls 2.15
        Rectangle {
            width: 400; height: 300; color: "white"
            TextField { objectName: "field"; width: 250; text: "field-text" }
            Button { objectName: "button"; y: 50; text: "button-text" }
            Item {
                x: 10; y: 120; width: 180; height: 100; clip: true
                Column {
                    objectName: "rows"; width: 180
                    Repeater {
                        model: 8
                        Rectangle {
                            width: 180; height: 40; color: "lightblue"
                            Text { text: "row-" + index; anchors.centerIn: parent }
                        }
                    }
                }
            }
        }
    )", QUrl("qrc:/replay-scene-smoke.qml"));
    assert(component.isReady());
    auto* root = qobject_cast<QQuickItem*>(component.create());
    assert(root != nullptr);
    QQuickWindow window;
    window.resize(400, 300);
    root->setParentItem(window.contentItem());
    Sdk::instance().setReplayTextPrivacy(root, ReplayTextPrivacy::allow);
    window.show();
    app.processEvents();
    auto* field = root->findChild<QQuickItem*>("field");
    auto* button = root->findChild<QQuickItem*>("button");
    auto* rows = root->findChild<QQuickItem*>("rows");
    assert(field && rows);
    auto* background = field->property("background").value<QQuickItem*>();
    assert(background && background->z() < 0);
    ReplayOptions options;
    detail::ReplayNodeIds ids;
    auto before = detail::collectQmlReplayScene(&window, options, ids);
    int backgroundIndex = -1, fieldIndex = -1, buttonTexts = 0;
    for (int i = 0; i < before.size(); ++i) {
        const auto frame = before.at(i).toObject();
        if (frame.value("id").toInt() == ids.get(background)) {
            backgroundIndex = i;
            const auto color = frame.value("shapeStyle").toObject().value("backgroundColor").toString();
            assert(!color.isEmpty() && color != "transparent" && color != "#00000000");
        }
        if (frame.value("id").toInt() == ids.get(field)) fieldIndex = i;
        if (frame.value("text") == "button-text") ++buttonTexts;
    }
    assert(backgroundIndex >= 0 && fieldIndex > backgroundIndex);
    assert(findFrame(before, ids.get(field)).value("text") == "field-text");
    assert(buttonTexts == 1);
    auto* labelContainer = button->property("contentItem").value<QQuickItem*>();
    assert(labelContainer != nullptr);
    assert(findFrame(before, ids.get(labelContainer)).value("shapeStyle").toObject().value("backgroundColor") == "transparent");
    for (const int y : {-40, -100, -20, 0}) {
        rows->setY(y);
        app.processEvents();
        const auto current = detail::collectQmlReplayScene(&window, options, ids);
        const auto frame = findFrame(current, ids.get(rows));
        assert(frame.value("y").toInt() == 120 + y);
        assert(frame.value("clip").toObject().value("top").toInt() == -y);
        bool full = false;
        assert(!detail::replaySceneChange(before, current, 1000 - y, full).isEmpty() && !full);
        before = current;
    }
    Sdk::instance().setReplayTextPrivacy(field, ReplayTextPrivacy::maskAllInputs);
    const auto masked = detail::collectQmlReplayScene(&window, options, ids);
    assert(findFrame(masked, ids.get(field)).value("text").toString().startsWith('*'));
    delete root;
}
#endif

int main(int argc, char** argv) {
    QApplication app(argc, argv);
    testDiff();
    testComboPopup(app);
    testWidgets(app);
    testTableReplay(app);
    testReplayImageBudget(app);
    testCustomPainting(app);
#if defined(GUANCE_WINDOWS_QT_TEST_QML)
    testQml(app);
#endif
    return 0;
}
