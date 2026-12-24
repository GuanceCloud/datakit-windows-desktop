#include "guance_qt_widgets.hpp"

#include "guance_qt_internal.hpp"
#include "guance_qt_replay_style.hpp"
#include "guance_qt_replay_scene.hpp"
#include "guance_qt_widgets_replay.hpp"
#if defined(GUANCE_WINDOWS_QT_HAS_QUICK_WIDGETS)
#include <QQuickWidget>
#endif

#include <QAbstractButton>
#include <QAbstractSpinBox>
#include <QAbstractScrollArea>
#include <QApplication>
#include <QBuffer>
#include <QComboBox>
#include <QDateTime>
#include <QElapsedTimer>
#include <QEvent>
#include <QFontInfo>
#include <QGroupBox>
#include <QGuiApplication>
#include <QImage>
#include <QJsonArray>
#include <QJsonObject>
#include <QKeyEvent>
#include <QKeySequence>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMouseEvent>
#include <QPlainTextEdit>
#include <QPixmap>
#include <QResizeEvent>
#include <QScopedValueRollback>
#include <QShortcutEvent>
#include <QScrollBar>
#include <QTabBar>
#include <QTextEdit>
#include <QThread>
#include <QTimer>
#include <QTouchEvent>
#include <QWidget>
#include <QWindow>

#if defined(GUANCE_WINDOWS_QT_HAS_QML)
#include <QQuickWindow>
#endif

#include <algorithm>
#include <type_traits>

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#ifdef max
#undef max
#endif
#ifdef min
#undef min
#endif
#endif

namespace guance::qt {
namespace {

template <typename WindowId>
uintptr_t replayWindowId(WindowId value) {
    if constexpr (std::is_pointer_v<WindowId>) {
        return reinterpret_cast<uintptr_t>(value);
    }
    return static_cast<uintptr_t>(value);
}

QString widgetName(const QWidget* widget) {
    if (widget == nullptr) return QStringLiteral("QWidget");
    const QString custom = widget->property("guance.action.name").toString().trimmed();
    if (!custom.isEmpty()) return custom;
    if (!widget->accessibleName().trimmed().isEmpty()) return widget->accessibleName().trimmed();
    if (!widget->objectName().trimmed().isEmpty()) return widget->objectName().trimmed();
    if (const auto* button = qobject_cast<const QAbstractButton*>(widget)) {
        const QString text = button->text().remove(QLatin1Char('&')).trimmed();
        if (!text.isEmpty()) return text;
    }
    if (const auto* box = qobject_cast<const QGroupBox*>(widget)) {
        if (!box->title().trimmed().isEmpty()) return box->title().trimmed();
    }
    if (widget->isWindow() && !widget->windowTitle().trimmed().isEmpty()) return widget->windowTitle().trimmed();
    return QString::fromLatin1(widget->metaObject()->className());
}

QString viewName(const QWidget* widget) {
    if (widget == nullptr) return QStringLiteral("QWidget");
    const QString custom = widget->property("guance.view.name").toString().trimmed();
    if (!custom.isEmpty()) return custom;
    if (!widget->windowTitle().trimmed().isEmpty()) return widget->windowTitle().trimmed();
    if (!widget->objectName().trimmed().isEmpty()) return widget->objectName().trimmed();
    return QString::fromLatin1(widget->metaObject()->className());
}

using detail::isPopupWindow;
using detail::viewWindowFor;

bool isRawQtWindow(const QWindow* window) {
    if (window == nullptr) return false;
#if defined(GUANCE_WINDOWS_QT_HAS_QML)
    if (qobject_cast<const QQuickWindow*>(window) != nullptr) return false;
#endif
    const QString type = QString::fromLatin1(window->metaObject()->className());
    return !type.contains(QStringLiteral("QWidgetWindow"));
}

QString viewName(const QWindow* window) {
    if (window == nullptr) return QStringLiteral("QWindow");
    const QString custom = window->property("guance.view.name").toString().trimmed();
    if (!custom.isEmpty()) return custom;
    if (!window->title().trimmed().isEmpty()) return window->title().trimmed();
    if (!window->objectName().trimmed().isEmpty()) return window->objectName().trimmed();
    return QString::fromLatin1(window->metaObject()->className());
}

void registerReplayWindow(QWindow* window) {
#if defined(_WIN32)
    if (window != nullptr) {
        detail::syncNativeReplayPrivacy(window);
        guance_rum_register_replay_window(
            Sdk::instance().nativeHandle(),
            replayWindowId(window->winId()));
    }
#else
    Q_UNUSED(window)
#endif
}

void captureRawWindowSnapshot(QWindow* window) {
    if (window == nullptr || !window->isVisible() || !detail::isAutomaticViewWindow(window)) return;
    const ReplayPrivacy privacy = Sdk::instance().resolvedReplayPrivacy(window);
    QJsonObject frame;
    frame.insert(QStringLiteral("id"), 1);
    frame.insert(QStringLiteral("type"), QStringLiteral("placeholder"));
    frame.insert(QStringLiteral("x"), 0);
    frame.insert(QStringLiteral("y"), 0);
    frame.insert(QStringLiteral("width"), std::max(0, window->width()));
    frame.insert(QStringLiteral("height"), std::max(0, window->height()));
    frame.insert(
        QStringLiteral("label"),
        privacy.hidden ? QStringLiteral("Hidden") : viewName(window).left(256));
    const qint64 timestamp = QDateTime::currentMSecsSinceEpoch();
    detail::submitReplaySnapshot(
        QStringLiteral("qt_window"), QJsonArray{frame}, timestamp, {}, window);
}

bool isInputWidget(const QWidget* widget) {
    return qobject_cast<const QLineEdit*>(widget) != nullptr ||
           qobject_cast<const QTextEdit*>(widget) != nullptr ||
           qobject_cast<const QPlainTextEdit*>(widget) != nullptr ||
           qobject_cast<const QAbstractSpinBox*>(widget) != nullptr ||
           qobject_cast<const QComboBox*>(widget) != nullptr;
}

QString actionType(const QWidget* widget) {
    if (qobject_cast<const QComboBox*>(widget)) return QStringLiteral("selection");
    if (isInputWidget(widget)) return QStringLiteral("input");
    if (const auto* button = qobject_cast<const QAbstractButton*>(widget)) {
        if (button->isCheckable()) return QStringLiteral("toggle");
    }
    if (qobject_cast<const QMenu*>(widget)) return QStringLiteral("menu");
    return QStringLiteral("click");
}

QString visibleText(const QWidget* widget) {
    if (const auto* label = qobject_cast<const QLabel*>(widget)) {
        if (label->textFormat() == Qt::RichText || (label->textFormat() == Qt::AutoText && Qt::mightBeRichText(label->text()))) {
            QTextDocument document;
            document.setHtml(label->text());
            return document.toPlainText();
        }
        return label->text();
    }
    if (const auto* button = qobject_cast<const QAbstractButton*>(widget)) return button->text().remove(QLatin1Char('&'));
    if (const auto* box = qobject_cast<const QGroupBox*>(widget)) return box->title();
    if (const auto* line = qobject_cast<const QLineEdit*>(widget)) return line->text();
    if (const auto* text = qobject_cast<const QTextEdit*>(widget)) return text->toPlainText();
    if (const auto* text = qobject_cast<const QPlainTextEdit*>(widget)) return text->toPlainText();
    if (const auto* combo = qobject_cast<const QComboBox*>(widget)) return combo->currentText();
    return {};
}

QString applyTextPrivacy(const QWidget* widget, QString text, const ReplayPrivacy& privacy) {
    if (text.isEmpty()) return text;
    const bool input = isInputWidget(widget);
    const bool password = qobject_cast<const QLineEdit*>(widget) != nullptr &&
        qobject_cast<const QLineEdit*>(widget)->echoMode() != QLineEdit::Normal;
    if (privacy.text == ReplayTextPrivacy::maskAll ||
        (privacy.text == ReplayTextPrivacy::maskAllInputs && input) ||
        (privacy.text == ReplayTextPrivacy::maskSensitiveInputs && (input || password))) {
        return detail::maskedText(text);
    }
    return text;
}

bool appendWidget(
    QWidget* widget,
    const QPoint& origin,
    const QSize& viewSize,
    int depth,
    detail::ReplayNodeIds& ids,
    int& nodeCount,
    QElapsedTimer& elapsed,
    const ReplayOptions& options,
    QJsonArray& wireframes) {
    if (widget == nullptr || !widget->isVisible() ||
        depth > options.maxTreeDepth || nodeCount >= options.maxNodeCount || elapsed.elapsed() > 50) {
        return false;
    }
    ++nodeCount;
    const ReplayPrivacy privacy = Sdk::instance().resolvedReplayPrivacy(widget);
    const QPoint global = widget->mapToGlobal(QPoint(0, 0));
    QJsonObject frame;
    frame.insert(QStringLiteral("id"), ids.get(widget));
    frame.insert(QStringLiteral("x"), global.x() - origin.x());
    frame.insert(QStringLiteral("y"), global.y() - origin.y());
    frame.insert(QStringLiteral("width"), std::max(0, widget->width()));
    frame.insert(QStringLiteral("height"), std::max(0, widget->height()));
    const QRectF bounds(global.x() - origin.x(), global.y() - origin.y(), widget->width(), widget->height());
    QRectF viewport(QPointF(0, 0), viewSize);
    for (auto* parent = widget->isWindow() ? nullptr : widget->parentWidget(); parent != nullptr; parent = parent->parentWidget()) {
        const auto point = parent->mapToGlobal(QPoint(0, 0)) - origin;
        viewport = viewport.intersected(QRectF(point, parent->size()));
        if (parent->isWindow()) break;
    }
    detail::setReplayClip(frame, bounds, viewport);
    if (privacy.hidden) {
        frame.insert(QStringLiteral("type"), QStringLiteral("placeholder"));
        frame.insert(QStringLiteral("label"), QStringLiteral("Hidden"));
        wireframes.append(frame);
        return true;
    }

    const int webViewSlot = widget->property(detail::replayWebViewSlotProperty).toInt();
    if (webViewSlot > 0) {
        frame.insert(QStringLiteral("id"), webViewSlot);
        frame.insert(QStringLiteral("type"), QStringLiteral("webview"));
        frame.insert(QStringLiteral("slotId"), QString::number(webViewSlot));
        frame.insert(QStringLiteral("isVisible"), true);
        wireframes.append(frame);
        // Chromium's internal widgets must not cover the embedded DOM player.
        return true;
    }

    auto mapping = detail::WidgetMapping::children;
    detail::WidgetReplayMapper mapper(widget, frame, viewport, privacy, options, ids, nodeCount, elapsed, wireframes);
#if defined(GUANCE_WINDOWS_QT_HAS_QUICK_WIDGETS)
    if (widget->inherits("QQuickWidget")) {
        auto* quick = static_cast<QQuickWidget*>(widget)->quickWindow();
        frame.insert("type", "shape");
        wireframes.append(frame);
        detail::appendEmbeddedQuickWindow(quick, bounds, viewport, privacy, options, ids, depth, nodeCount, elapsed, wireframes);
    } else
#endif
    {
        mapping = mapper.collect();
    }
    if (mapping == detail::WidgetMapping::complete) return true;
    if (mapping == detail::WidgetMapping::none) {
        // Scroll-area editors paint their content on the viewport, not on the
        // outer frame. Emitting text on the parent lets the empty viewport cover it.
        QWidget* textOwner = widget;
        if (auto* area = qobject_cast<QAbstractScrollArea*>(widget->parentWidget());
            area != nullptr && area->viewport() == widget &&
            (qobject_cast<QTextEdit*>(area) || qobject_cast<QPlainTextEdit*>(area))) textOwner = area;
        QString text = visibleText(textOwner);
        if (qobject_cast<QTextEdit*>(widget) || qobject_cast<QPlainTextEdit*>(widget)) text.clear();
        text = applyTextPrivacy(textOwner, text, privacy).left(options.maxTextLength);
        const auto* imageLabel = qobject_cast<const QLabel*>(widget);
        bool emittedImage = false;
        QPixmap sourcePixmap;
        if (imageLabel != nullptr) {
    #if QT_VERSION >= QT_VERSION_CHECK(5, 15, 0)
            sourcePixmap = imageLabel->pixmap(Qt::ReturnByValue);
    #else
            if (imageLabel->pixmap() != nullptr) sourcePixmap = *imageLabel->pixmap();
    #endif
        }
        if (!sourcePixmap.isNull()) {
            const bool large = widget->width() * widget->height() >
                options.largeImagePrivacyThreshold * options.largeImagePrivacyThreshold;
            const bool allowImage = privacy.image == ReplayImagePrivacy::maskNone ||
                (privacy.image == ReplayImagePrivacy::maskLargeOnly && !large);
            if (allowImage) {
                QPixmap pixmap = sourcePixmap;
                if (pixmap.width() > options.maxImageDimension || pixmap.height() > options.maxImageDimension) {
                    pixmap = pixmap.scaled(
                        options.maxImageDimension,
                        options.maxImageDimension,
                        Qt::KeepAspectRatio,
                        Qt::SmoothTransformation);
                }
                QByteArray encoded;
                QBuffer buffer(&encoded);
                buffer.open(QIODevice::WriteOnly);
                pixmap.save(&buffer, "PNG");
                if (encoded.size() <= options.maxImageBytes) {
                    frame.insert(QStringLiteral("type"), QStringLiteral("image"));
                    frame.insert(QStringLiteral("mimeType"), QStringLiteral("png"));
                    frame.insert(QStringLiteral("base64"), QString::fromLatin1(encoded.toBase64()));
                    frame.insert(QStringLiteral("isEmpty"), false);
                    emittedImage = true;
                }
            }
            if (!emittedImage) {
                frame.insert(QStringLiteral("type"), QStringLiteral("placeholder"));
                frame.insert(QStringLiteral("label"), QStringLiteral("Image"));
                emittedImage = true;
            }
        }
        if (!emittedImage && !text.isEmpty()) {
            frame.insert(QStringLiteral("type"), QStringLiteral("text"));
            frame.insert(QStringLiteral("text"), text);
            const QFontInfo font(widget->font());
            frame.insert(QStringLiteral("textStyle"), QJsonObject{
                {QStringLiteral("family"), font.family()},
                {QStringLiteral("size"), std::max(1, font.pixelSize())},
                {QStringLiteral("color"), detail::replayColor(widget->palette().color(widget->foregroundRole()))}});
            Qt::Alignment alignment = Qt::AlignLeft | Qt::AlignTop;
            if (const auto* label = qobject_cast<QLabel*>(textOwner)) alignment = label->alignment();
            else if (qobject_cast<QAbstractButton*>(textOwner)) alignment = Qt::AlignCenter;
            else if (const auto* line = qobject_cast<QLineEdit*>(textOwner)) alignment = line->alignment() | Qt::AlignVCenter;
            const int padding = textOwner != widget || isInputWidget(widget) ? 3 : 0;
            frame.insert(QStringLiteral("textPosition"), QJsonObject{
                {QStringLiteral("alignment"), QJsonObject{
                    {QStringLiteral("horizontal"), alignment.testFlag(Qt::AlignHCenter) ? "center" :
                        alignment.testFlag(Qt::AlignRight) ? "right" : "left"},
                    {QStringLiteral("vertical"), alignment.testFlag(Qt::AlignVCenter) ? "center" :
                        alignment.testFlag(Qt::AlignBottom) ? "bottom" : "top"}}},
                {QStringLiteral("padding"), QJsonObject{{"top", padding}, {"left", padding},
                    {"right", padding}, {"bottom", padding}}}});
        } else if (!emittedImage) {
            frame.insert(QStringLiteral("type"), QStringLiteral("shape"));
            if (textOwner == widget) {
                const auto painting = mapper.unmappedPainting();
                if (!painting.isEmpty()) frame = painting;
            }
        }
        QJsonObject style;
        QColor background(Qt::transparent);
        if (widget->isWindow() || widget->autoFillBackground()) background = widget->palette().color(widget->backgroundRole());
        if (qobject_cast<QAbstractButton*>(widget)) background = widget->palette().color(QPalette::Button);
        if (isInputWidget(widget) || textOwner != widget) background = widget->palette().color(QPalette::Base);
        style.insert(QStringLiteral("backgroundColor"), detail::replayColor(background));
        style.insert(QStringLiteral("opacity"), widget->windowOpacity());
        style.insert(QStringLiteral("cornerRadius"), 0);
        frame.insert(QStringLiteral("shapeStyle"), style);
        if (const auto* framed = qobject_cast<QFrame*>(widget); framed && framed->frameShape() != QFrame::NoFrame) {
            frame.insert(QStringLiteral("border"), QJsonObject{{"width", std::min(2, framed->frameWidth())},
                {"color", detail::replayColor(widget->palette().color(QPalette::Mid))}});
        }
        wireframes.append(frame);

        if (auto* tabs = qobject_cast<QTabBar*>(widget)) {
            for (int index = 0; index < tabs->count() && nodeCount < options.maxNodeCount && elapsed.elapsed() <= 50; ++index) {
                if (!tabs->isTabVisible(index)) continue;
                const QRectF tabBounds = QRectF(tabs->tabRect(index)).translated(bounds.topLeft());
                const QString label = applyTextPrivacy(tabs, tabs->tabText(index).remove(QLatin1Char('&')), privacy).left(options.maxTextLength);
                QJsonObject tab{
                    {"id", ids.get(tabs, index + 1)}, {"type", "text"}, {"text", label},
                    {"x", tabBounds.x()}, {"y", tabBounds.y()}, {"width", tabBounds.width()}, {"height", tabBounds.height()},
                    {"textStyle", QJsonObject{{"family", QFontInfo(tabs->font()).family()},
                        {"size", std::max(1, QFontInfo(tabs->font()).pixelSize())},
                        {"color", detail::replayColor(tabs->palette().color(QPalette::WindowText))}}},
                    {"textPosition", QJsonObject{{"alignment", QJsonObject{{"horizontal", "center"}, {"vertical", "center"}}}}},
                    {"shapeStyle", QJsonObject{{"backgroundColor", detail::replayColor(tabs->palette().color(
                        index == tabs->currentIndex() ? QPalette::Base : QPalette::Button))}, {"opacity", 1}}}};
                detail::setReplayClip(tab, tabBounds, viewport.intersected(bounds));
                wireframes.append(tab);
                ++nodeCount;
            }
        }

    }
    const auto children = widget->findChildren<QWidget*>(QString(), Qt::FindDirectChildrenOnly);
    for (QWidget* child : children) {
        if (isPopupWindow(child)) continue;
        if (!appendWidget(child, origin, viewSize, depth + 1, ids, nodeCount, elapsed, options, wireframes) &&
            (nodeCount >= options.maxNodeCount || elapsed.elapsed() > 50)) {
            break;
        }
    }
    return true;
}

class WidgetsMonitor final : public QObject {
public:
    WidgetsMonitor() {
        snapshotTimer.setParent(this);
        QObject::connect(&snapshotTimer, &QTimer::timeout, this, [this]() { captureAll(); });
        changeTimer.setParent(this);
        changeTimer.setInterval(100);
        QObject::connect(&changeTimer, &QTimer::timeout, this, [this]() {
            if (!dirty) return;
            dirty = false;
            captureAll();
        });
    }

    static WidgetsMonitor& instance() {
        static WidgetsMonitor value;
        return value;
    }

    bool install(const AutomaticInstrumentationOptions& value) {
        auto* app = qobject_cast<QApplication*>(QCoreApplication::instance());
        if (app == nullptr) return false;
        options = value;
        options.replay.snapshotIntervalMs = std::clamp(options.replay.snapshotIntervalMs, 1'000, 10'000);
        options.replay.maxNodeCount = std::clamp(options.replay.maxNodeCount, 1, 2'000);
        options.replay.maxTreeDepth = std::clamp(options.replay.maxTreeDepth, 0, 64);
        options.replay.maxTextLength = std::clamp(options.replay.maxTextLength, 0, 256);
        options.replay.maxAttributeValueLength = std::clamp(options.replay.maxAttributeValueLength, 0, 512);
        options.replay.maxImageBytes = std::clamp(options.replay.maxImageBytes, 0, 512 * 1024);
        options.replay.maxImageDimension = std::clamp(options.replay.maxImageDimension, 1, 1'024);
        if (!installed) {
            app->installEventFilter(this);
            installed = true;
        }
        snapshotTimer.start(std::max(1, options.replay.snapshotIntervalMs));
        changeTimer.start();
        for (QWidget* widget : app->topLevelWidgets()) {
            if (!widget->isVisible() || isPopupWindow(widget)) continue;
            registerWindow(widget);
            if (widget->isActiveWindow()) {
                detail::activateAutomaticView(widget, viewName(widget), options.enableAutomaticViews);
            }
        }
        for (QWindow* window : QGuiApplication::topLevelWindows()) {
            if (!isRawQtWindow(window) || !window->isVisible()) continue;
            registerReplayWindow(window);
            if (window->isActive()) {
                detail::activateAutomaticView(window, viewName(window), options.enableAutomaticViews);
            }
        }
        return true;
    }

    void uninstall() {
        if (!installed) return;
        if (auto* app = qobject_cast<QApplication*>(QCoreApplication::instance())) {
            for (QWidget* widget : app->topLevelWidgets()) {
                detail::deactivateAutomaticView(widget);
            }
            for (QWindow* window : QGuiApplication::topLevelWindows()) {
                if (isRawQtWindow(window)) detail::deactivateAutomaticView(window);
            }
            app->removeEventFilter(this);
        }
        snapshotTimer.stop();
        changeTimer.stop();
        dirty = false;
        ids = {};
        detail::clearReplayScene(QStringLiteral("qt_widgets"));
        installed = false;
    }

    void capture(QWidget* window) {
        if (capturing || !installed || window == nullptr || !window->isVisible() ||
            !detail::isAutomaticViewWindow(window)) return;
        QScopedValueRollback<bool> guard(capturing, true);
        bool truncated = false;
        const QJsonArray wireframes = detail::collectWidgetsReplayScene(window, options.replay, ids, &truncated);
        if (identityEpoch != ids.epoch()) {
            identityEpoch = ids.epoch();
            detail::clearReplayScene(QStringLiteral("qt_widgets"));
        }
        const qint64 timestamp = QDateTime::currentMSecsSinceEpoch();
        if (!wireframes.isEmpty()) {
            detail::submitReplayScene(
                QStringLiteral("qt_widgets"),
                wireframes,
                timestamp, window);
        }
        if (truncated) {
            emit Sdk::instance().diagnosticMessage(
                QStringLiteral("qt_replay"),
                QStringLiteral("Qt Widgets Replay snapshot was truncated by its capture budget."));
        }
    }

    bool eventFilter(QObject* watched, QEvent* event) override {
        if (event->type() == QEvent::Shortcut) {
            const auto* shortcut = static_cast<QShortcutEvent*>(event);
            (void)Sdk::instance().startAction(
                shortcut->key().toString(QKeySequence::PortableText),
                QStringLiteral("shortcut"));
            return false;
        }
        if (auto* window = qobject_cast<QWindow*>(watched); isRawQtWindow(window)) {
            switch (event->type()) {
            case QEvent::Show:
            case QEvent::Expose:
                if (window->isVisible()) {
                    detail::activateAutomaticView(window, viewName(window), options.enableAutomaticViews);
                    registerReplayWindow(window);
                }
                break;
            case QEvent::WindowActivate:
                detail::activateAutomaticView(window, viewName(window), options.enableAutomaticViews);
                break;
            case QEvent::Close:
                detail::deactivateAutomaticView(window);
                break;
            case QEvent::MouseButtonPress:
            case QEvent::MouseButtonRelease: {
                const auto* mouse = static_cast<QMouseEvent*>(event);
                const bool released = event->type() == QEvent::MouseButtonRelease;
                QString name = viewName(window);
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
                QPointF position = mouse->position();
#else
                QPointF position = mouse->localPos();
#endif
                const ReplayPrivacy privacy = Sdk::instance().resolvedReplayPrivacy(window);
                const bool hideTouch = privacy.hidden || privacy.touch == ReplayTouchPrivacy::hide;
                if (released) (void)Sdk::instance().startAction(
                    hideTouch ? QStringLiteral("hidden") : name, QStringLiteral("click"));
                if (mouse->button() != Qt::LeftButton || hideTouch) break;
                const qint64 timestamp = QDateTime::currentMSecsSinceEpoch();
                Sdk::instance().writeFrameworkReplayRecord(
                    QStringLiteral("qt_window"),
                    detail::replayIncrementalRecord(released ? QStringLiteral("pointer_up") : QStringLiteral("pointer_down"),
                                                    name, position, timestamp),
                    timestamp,
                    false);
                break;
            }
            case QEvent::TouchEnd: {
                const auto* touch = static_cast<QTouchEvent*>(event);
                QPointF position;
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
                if (!touch->points().isEmpty()) position = touch->points().constFirst().globalPosition();
#else
                if (!touch->touchPoints().isEmpty()) position = touch->touchPoints().constFirst().screenPos();
#endif
                position = window->mapFromGlobal(position.toPoint());
                QString name = viewName(window);
                const ReplayPrivacy privacy = Sdk::instance().resolvedReplayPrivacy(window);
                if (privacy.hidden || privacy.touch == ReplayTouchPrivacy::hide) {
                    name = QStringLiteral("hidden");
                    position = {};
                }
                (void)Sdk::instance().startAction(name, QStringLiteral("touch"));
                const qint64 timestamp = QDateTime::currentMSecsSinceEpoch();
                Sdk::instance().writeFrameworkReplayRecord(
                    QStringLiteral("qt_window"),
                    detail::replayIncrementalRecord(QStringLiteral("click"), name, position, timestamp),
                    timestamp,
                    false);
                break;
            }
            case QEvent::KeyRelease: {
                const auto* key = static_cast<QKeyEvent*>(event);
                if (!key->isAutoRepeat() &&
                    (key->key() == Qt::Key_Return || key->key() == Qt::Key_Enter ||
                     key->key() == Qt::Key_Space)) {
                    (void)Sdk::instance().startAction(viewName(window), QStringLiteral("key"));
                }
                break;
            }
            case QEvent::Resize: {
                const auto* resize = static_cast<QResizeEvent*>(event);
                const QString name = viewName(window);
                const qint64 timestamp = QDateTime::currentMSecsSinceEpoch();
                Sdk::instance().writeFrameworkReplayRecord(
                    QStringLiteral("qt_window"),
                    detail::replayIncrementalRecord(
                        QStringLiteral("resize"), name, {}, timestamp, resize->size()),
                    timestamp,
                    false,
                    QStringLiteral("resize:%1").arg(name));
                break;
            }
            default:
                break;
            }
            return false;
        }
        auto* widget = qobject_cast<QWidget*>(watched);
        if (widget == nullptr) return false;
        QWidget* viewWindow = viewWindowFor(widget);
        if (!capturing && detail::isAutomaticViewWindow(viewWindow)) dirty = true;
        switch (event->type()) {
        case QEvent::Show:
            if (widget == viewWindow) {
                detail::activateAutomaticView(widget, viewName(widget), options.enableAutomaticViews);
                registerWindow(widget);
            }
            break;
        case QEvent::WindowActivate:
            if (widget == viewWindow) detail::activateAutomaticView(widget, viewName(widget), options.enableAutomaticViews);
            break;
        case QEvent::Close:
            if (widget->isWindow()) detail::deactivateAutomaticView(widget);
            break;
        case QEvent::MouseButtonPress:
        case QEvent::MouseButtonRelease: {
            const auto* mouse = static_cast<QMouseEvent*>(event);
            const bool released = event->type() == QEvent::MouseButtonRelease;
            QString name = widgetName(widget);
            QString type = actionType(widget);
            if (auto* menu = qobject_cast<QMenu*>(widget)) {
                if (QAction* action = menu->actionAt(mouse->pos())) name = action->text().remove(QLatin1Char('&'));
                type = QStringLiteral("menu");
            }
            if (released) (void)Sdk::instance().startAction(name, type);
            ReplayPrivacy privacy = Sdk::instance().resolvedReplayPrivacy(widget);
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
            QPointF position = mouse->globalPosition();
#else
            QPointF position = mouse->globalPos();
#endif
            if (!viewWindow) break;
            position = viewWindow->mapFromGlobal(position.toPoint());
            if (mouse->button() != Qt::LeftButton || privacy.hidden ||
                privacy.touch == ReplayTouchPrivacy::hide) break;
            const qint64 timestamp = QDateTime::currentMSecsSinceEpoch();
            Sdk::instance().writeFrameworkReplayRecord(
                QStringLiteral("qt_widgets"),
                detail::replayIncrementalRecord(released ? QStringLiteral("pointer_up") : QStringLiteral("pointer_down"),
                                                name, position, timestamp),
                timestamp,
                false);
            break;
        }
        case QEvent::FocusIn:
            if (isInputWidget(widget)) {
                const QString name = widgetName(widget);
                (void)Sdk::instance().startAction(name, QStringLiteral("input"));
                const qint64 timestamp = QDateTime::currentMSecsSinceEpoch();
                Sdk::instance().writeFrameworkReplayRecord(
                    QStringLiteral("qt_widgets"),
                    detail::replayIncrementalRecord(QStringLiteral("input"), name, {}, timestamp),
                    timestamp,
                    false,
                    QStringLiteral("input:%1").arg(name));
            }
            break;
        case QEvent::KeyPress: {
            const auto* key = static_cast<QKeyEvent*>(event);
            if ((key->modifiers() & (Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier)) != 0) {
                const QString name = QKeySequence(static_cast<int>(key->modifiers()) | key->key()).toString(QKeySequence::PortableText);
                (void)Sdk::instance().startAction(name, QStringLiteral("key"));
            }
            break;
        }
        case QEvent::KeyRelease: {
            const auto* key = static_cast<QKeyEvent*>(event);
            if (!key->isAutoRepeat() &&
                (key->key() == Qt::Key_Return || key->key() == Qt::Key_Enter ||
                 key->key() == Qt::Key_Space) &&
                (qobject_cast<QAbstractButton*>(widget) != nullptr ||
                 qobject_cast<QComboBox*>(widget) != nullptr)) {
                (void)Sdk::instance().startAction(widgetName(widget), QStringLiteral("key"));
            }
            break;
        }
        case QEvent::TouchEnd: {
            const auto* touch = static_cast<QTouchEvent*>(event);
            QPointF position;
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
            if (!touch->points().isEmpty()) position = touch->points().constFirst().globalPosition();
#else
            if (!touch->touchPoints().isEmpty()) position = touch->touchPoints().constFirst().screenPos();
#endif
            QString name = widgetName(widget);
            const ReplayPrivacy privacy = Sdk::instance().resolvedReplayPrivacy(widget);
            if (privacy.hidden || privacy.touch == ReplayTouchPrivacy::hide) {
                name = QStringLiteral("hidden");
                position = {};
            } else if (viewWindow) {
                position = viewWindow->mapFromGlobal(position.toPoint());
            }
            (void)Sdk::instance().startAction(name, QStringLiteral("touch"));
            if (!viewWindow) break;
            const qint64 timestamp = QDateTime::currentMSecsSinceEpoch();
            Sdk::instance().writeFrameworkReplayRecord(
                QStringLiteral("qt_widgets"),
                detail::replayIncrementalRecord(QStringLiteral("click"), name, position, timestamp),
                timestamp,
                false);
            break;
        }
        case QEvent::Resize:
            if (widget == viewWindow && detail::isAutomaticViewWindow(widget)) {
                const auto* resize = static_cast<QResizeEvent*>(event);
                const QString name = viewName(widget);
                const qint64 timestamp = QDateTime::currentMSecsSinceEpoch();
                Sdk::instance().writeFrameworkReplayRecord(
                    QStringLiteral("qt_widgets"),
                    detail::replayIncrementalRecord(
                        QStringLiteral("resize"), name, {}, timestamp, resize->size()),
                    timestamp,
                    false,
                    QStringLiteral("resize:%1").arg(name));
            }
            break;
        default:
            break;
        }
        return false;
    }

    bool installed = false;

private:
    void registerWindow(QWidget* widget) {
        if (widget == nullptr) return;
#if defined(_WIN32)
        detail::syncNativeReplayPrivacy(widget);
        guance_rum_register_replay_window(
            Sdk::instance().nativeHandle(),
            replayWindowId(widget->winId()));
#endif
    }

    void captureAll() {
        auto* app = qobject_cast<QApplication*>(QCoreApplication::instance());
        if (app == nullptr) return;
        for (QWidget* widget : app->topLevelWidgets()) {
            if (widget->isVisible()) capture(widget);
        }
        for (QWindow* window : QGuiApplication::topLevelWindows()) {
            if (isRawQtWindow(window) && window->isVisible()) {
                captureRawWindowSnapshot(window);
            }
        }
    }

    AutomaticInstrumentationOptions options;
    QTimer snapshotTimer;
    QTimer changeTimer;
    detail::ReplayNodeIds ids;
    unsigned int identityEpoch = 0;
    bool capturing = false;
    bool dirty = false;
};

} // namespace

#if defined(GUANCE_QT_SUBSCRIPTION_TEST)
QObject* widgetsMonitorForTest() { return &WidgetsMonitor::instance(); }
#endif

bool WidgetsInstrumentation::install(const AutomaticInstrumentationOptions& options) {
    if (QCoreApplication::instance() == nullptr ||
        QThread::currentThread() != QCoreApplication::instance()->thread()) return false;
    return WidgetsMonitor::instance().install(options);
}
void WidgetsInstrumentation::uninstall() { WidgetsMonitor::instance().uninstall(); }
bool WidgetsInstrumentation::isInstalled() { return WidgetsMonitor::instance().installed; }
void WidgetsInstrumentation::captureSnapshot(QWidget* window) { WidgetsMonitor::instance().capture(window); }

namespace detail {
QJsonArray collectWidgetsReplayScene(QWidget* window, const ReplayOptions& options, ReplayNodeIds& ids, bool* truncated) {
    QJsonArray frames;
    if (truncated != nullptr) *truncated = false;
    if (window == nullptr) return frames;
    ids.prune();
    QElapsedTimer elapsed;
    elapsed.start();
    int nodes = 0;
    const QPoint origin = window->mapToGlobal(QPoint(0, 0));
    appendWidget(window, origin, window->size(), 0, ids, nodes, elapsed, options, frames);
    // Qt popups paint above the owner and can extend beyond the opening control.
    auto* popup = QApplication::activePopupWidget();
    if (popup && popup != window && viewWindowFor(popup) == window) {
        QList<QWidget*> overlays;
        while (popup && isPopupWindow(popup)) {
            overlays.prepend(popup);
            auto* parent = popup->parentWidget();
            popup = parent ? parent->window() : nullptr;
        }
        for (auto* overlay : overlays) {
            appendWidget(overlay, origin, window->size(), 0, ids, nodes, elapsed, options, frames);
        }
    }
    if (truncated != nullptr) *truncated = elapsed.elapsed() > 50 || nodes >= options.maxNodeCount;
    return frames;
}

void setWidgetsInstrumentationEnabled(bool enabled, const AutomaticInstrumentationOptions& options) {
    if (enabled) WidgetsInstrumentation::install(options);
    else WidgetsInstrumentation::uninstall();
}
void captureWidgetsReplaySnapshot() {
    auto* app = qobject_cast<QApplication*>(QCoreApplication::instance());
    if (app == nullptr) return;
    for (QWidget* widget : app->topLevelWidgets()) {
        if (widget->isVisible()) WidgetsInstrumentation::captureSnapshot(widget);
    }
    for (QWindow* window : QGuiApplication::topLevelWindows()) {
        if (isRawQtWindow(window) && window->isVisible()) captureRawWindowSnapshot(window);
    }
}
} // namespace detail

} // namespace guance::qt
