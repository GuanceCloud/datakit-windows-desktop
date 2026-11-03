#include "guance_qt_qml.hpp"

#include "guance_qt_internal.hpp"
#include "guance_qt_replay_style.hpp"
#include "guance_qt_replay_scene.hpp"

#include <QCoreApplication>
#include <QBuffer>
#include <QColor>
#include <QDateTime>
#include <QElapsedTimer>
#include <QEvent>
#include <QFontInfo>
#include <QGuiApplication>
#include <QImage>
#include <QJSEngine>
#include <QJsonArray>
#include <QJsonObject>
#include <QKeyEvent>
#include <QKeySequence>
#include <QMouseEvent>
#include <QPalette>
#include <QQuickItem>
#include <QQuickWindow>
#include <QResizeEvent>
#include <QShortcutEvent>
#include <QThread>
#include <QTimer>
#include <QTouchEvent>
#include <QTransform>

#include <algorithm>
#include <cmath>
#include <type_traits>

namespace guance::qt {
namespace {

template <typename WindowId>
uintptr_t replayWindowId(WindowId value) {
    if constexpr (std::is_pointer_v<WindowId>) {
        return reinterpret_cast<uintptr_t>(value);
    }
    return static_cast<uintptr_t>(value);
}

ReplayTextPrivacy toTextPrivacy(ReplayAttached::TextPrivacy value) {
    switch (value) {
    case ReplayAttached::Allow: return ReplayTextPrivacy::allow;
    case ReplayAttached::MaskSensitiveInputs: return ReplayTextPrivacy::maskSensitiveInputs;
    case ReplayAttached::MaskAllInputs: return ReplayTextPrivacy::maskAllInputs;
    case ReplayAttached::MaskAll:
    default: return ReplayTextPrivacy::maskAll;
    }
}

ReplayTouchPrivacy toTouchPrivacy(ReplayAttached::TouchPrivacy value) {
    return value == ReplayAttached::HideTouches ? ReplayTouchPrivacy::hide : ReplayTouchPrivacy::show;
}

ReplayImagePrivacy toImagePrivacy(ReplayAttached::ImagePrivacy value) {
    switch (value) {
    case ReplayAttached::AllowImages: return ReplayImagePrivacy::maskNone;
    case ReplayAttached::MaskLargeImages: return ReplayImagePrivacy::maskLargeOnly;
    case ReplayAttached::MaskImages:
    default: return ReplayImagePrivacy::maskAll;
    }
}

bool isInputType(const QString& type) {
    return type.contains(QStringLiteral("TextInput"), Qt::CaseInsensitive) ||
           type.contains(QStringLiteral("TextEdit"), Qt::CaseInsensitive) ||
           type.contains(QStringLiteral("TextField"), Qt::CaseInsensitive) ||
           type.contains(QStringLiteral("TextArea"), Qt::CaseInsensitive) ||
           type.contains(QStringLiteral("SpinBox"), Qt::CaseInsensitive) ||
           type.contains(QStringLiteral("ComboBox"), Qt::CaseInsensitive);
}

bool isInputItem(const QQuickItem* item) {
    // Controls can render their value through a child item or a QML-derived class.
    for (auto* current = item; current != nullptr; current = current->parentItem()) {
        for (auto* meta = current->metaObject(); meta != nullptr; meta = meta->superClass()) {
            if (isInputType(QString::fromLatin1(meta->className()))) return true;
        }
    }
    return false;
}

QString itemName(const QQuickItem* item) {
    if (item == nullptr) return QStringLiteral("QQuickItem");
    const QString custom = item->property("guance.action.name").toString().trimmed();
    if (!custom.isEmpty()) return custom;
    const QString accessible = item->property("accessibleName").toString().trimmed();
    if (!accessible.isEmpty()) return accessible;
    if (!item->objectName().trimmed().isEmpty()) return item->objectName().trimmed();
    const QString type = QString::fromLatin1(item->metaObject()->className());
    if (!isInputItem(item)) {
        for (const char* property : {"text", "title", "label"}) {
            const QString value = item->property(property).toString().trimmed();
            if (!value.isEmpty()) return value.left(256);
        }
    }
    return type;
}

QString windowName(const QQuickWindow* window) {
    if (window == nullptr) return QStringLiteral("QQuickWindow");
    const QString custom = window->property("guance.view.name").toString().trimmed();
    if (!custom.isEmpty()) return custom;
    if (!window->title().trimmed().isEmpty()) return window->title().trimmed();
    if (!window->objectName().trimmed().isEmpty()) return window->objectName().trimmed();
    return QString::fromLatin1(window->metaObject()->className());
}

QQuickItem* hitTest(QQuickItem* root, const QPointF& scenePoint) {
    if (root == nullptr || !root->isVisible() || !root->isEnabled()) return nullptr;
    const auto children = root->childItems();
    for (auto it = children.crbegin(); it != children.crend(); ++it) {
        QQuickItem* child = *it;
        const QPointF local = child->mapFromScene(scenePoint);
        if (child->contains(local)) {
            if (QQuickItem* nested = hitTest(child, scenePoint)) return nested;
            return child;
        }
    }
    return root;
}

QString itemText(QQuickItem* item, const ReplayPrivacy& privacy, int limit) {
    if (item == nullptr) return {};
    QString text = item->property("text").toString();
    if (text.isEmpty()) text = item->property("title").toString();
    const bool input = isInputItem(item);
    const bool password = item->property("echoMode").toInt() != 0;
    if (privacy.text == ReplayTextPrivacy::maskAll ||
        (privacy.text == ReplayTextPrivacy::maskAllInputs && input) ||
        (privacy.text == ReplayTextPrivacy::maskSensitiveInputs && (input || password))) {
        text = detail::maskedText(text);
    }
    return text.left(limit);
}

bool hasTextDescendant(QQuickItem* item, const QString& text, int depth = 0) {
    if (text.isEmpty() || depth >= 8) return false;
    for (auto* child : item->childItems()) {
        if (!child->isVisible() || child->opacity() <= 0) continue;
        if (child->property("text").toString() == text || hasTextDescendant(child, text, depth + 1)) return true;
    }
    return false;
}

QColor nativeControlColor(QQuickItem* item, bool input) {
    QObject* control = item->property("control").value<QObject*>();
    if (control == nullptr) control = item->parentItem();
    const auto palette = QGuiApplication::palette();
    QColor result = palette.color(input ? QPalette::Base : QPalette::Button);
    if (control != nullptr) {
        const auto value = control->property("palette");
        if (auto* colors = value.value<QObject*>()) {
            const QColor color = qvariant_cast<QColor>(colors->property(input ? "base" : "button"));
            if (color.isValid()) result = color;
        }
        if (!input && (control->property("down").toBool() || control->property("checked").toBool())) result = result.darker(110);
    }
    return result;
}

bool appendItem(
    QQuickItem* item,
    QQuickWindow* window,
    QImage& windowCapture,
    bool& captureAttempted,
    int depth,
    detail::ReplayNodeIds& ids,
    int& nodes,
    QElapsedTimer& elapsed,
    const ReplayOptions& options,
    const QRectF& viewport,
    QJsonArray& frames) {
    if (item == nullptr) return false;
    const QString typeName = QString::fromLatin1(item->metaObject()->className());
    const bool nativeStyleItem = typeName.contains(QStringLiteral("StyleItem"));
    if ((!item->isVisible() && !nativeStyleItem) ||
        depth > options.maxTreeDepth || nodes >= options.maxNodeCount || elapsed.elapsed() > 50) {
        return false;
    }
    ++nodes;
    const ReplayPrivacy privacy = Sdk::instance().resolvedReplayPrivacy(item);
    const QRectF scene = item->mapRectToScene(QRectF(0, 0, item->width(), item->height()));
    QJsonObject frame;
    frame.insert(QStringLiteral("id"), ids.get(item));
    frame.insert(QStringLiteral("x"), qRound(scene.x()));
    frame.insert(QStringLiteral("y"), qRound(scene.y()));
    frame.insert(QStringLiteral("width"), qRound(scene.width()));
    frame.insert(QStringLiteral("height"), qRound(scene.height()));
    detail::setReplayClip(frame, scene, viewport);
    if (privacy.hidden) {
        frame.insert(QStringLiteral("type"), QStringLiteral("placeholder"));
        frame.insert(QStringLiteral("label"), QStringLiteral("Hidden"));
        qreal opacity = item->isVisible() ? 1 : 0;
        for (auto* current = item; current != nullptr; current = current->parentItem()) opacity *= current->opacity();
        frame.insert(QStringLiteral("shapeStyle"), QJsonObject{{"opacity", opacity}});
        frames.append(frame);
        return true;
    }
    auto children = item->childItems();
    std::stable_sort(children.begin(), children.end(), [](QQuickItem* left, QQuickItem* right) {
        return left->z() < right->z();
    });
    const QRectF childViewport = item->clip() ? viewport.intersected(scene) : viewport;
    // Qt paints negative-z children behind their parent's own content.
    for (auto* child : children) {
        if (child->z() >= 0) break;
        if (!appendItem(child, window, windowCapture, captureAttempted, depth + 1, ids,
                nodes, elapsed, options, childViewport, frames) &&
            (nodes >= options.maxNodeCount || elapsed.elapsed() > 50)) break;
    }
    QString rawText = item->property("text").toString();
    if (rawText.isEmpty()) rawText = item->property("title").toString();
    // Controls and IconLabel expose the same text as their painted leaf item.
    const bool delegatedText = hasTextDescendant(item, rawText);
    const QString text = delegatedText ? QString() : itemText(item, privacy, options.maxTextLength);
    if (typeName.contains(QStringLiteral("Image"), Qt::CaseInsensitive)) {
        const bool large = item->width() * item->height() >
            options.largeImagePrivacyThreshold * options.largeImagePrivacyThreshold;
        const bool allowImage = privacy.image == ReplayImagePrivacy::maskNone ||
            (privacy.image == ReplayImagePrivacy::maskLargeOnly && !large);
        bool emittedImage = false;
        if (allowImage && window != nullptr) {
            if (!captureAttempted) {
                captureAttempted = true;
                windowCapture = window->grabWindow();
            }
            if (!windowCapture.isNull()) {
                const qreal ratio = windowCapture.devicePixelRatio();
                const QRect pixels(
                    qRound(scene.x() * ratio),
                    qRound(scene.y() * ratio),
                    std::max(1, qRound(scene.width() * ratio)),
                    std::max(1, qRound(scene.height() * ratio)));
                QImage image = windowCapture.copy(pixels.intersected(windowCapture.rect()));
                if (!image.isNull()) {
                    if (image.width() > options.maxImageDimension ||
                        image.height() > options.maxImageDimension) {
                        image = image.scaled(
                            options.maxImageDimension,
                            options.maxImageDimension,
                            Qt::KeepAspectRatio,
                            Qt::SmoothTransformation);
                    }
                    QByteArray encoded;
                    QBuffer buffer(&encoded);
                    buffer.open(QIODevice::WriteOnly);
                    image.save(&buffer, "PNG");
                    if (encoded.size() <= options.maxImageBytes) {
                        frame.insert(QStringLiteral("type"), QStringLiteral("image"));
                        frame.insert(QStringLiteral("mimeType"), QStringLiteral("png"));
                        frame.insert(QStringLiteral("base64"), QString::fromLatin1(encoded.toBase64()));
                        frame.insert(QStringLiteral("isEmpty"), false);
                        emittedImage = true;
                    }
                }
            }
        }
        if (!emittedImage) {
            frame.insert(QStringLiteral("type"), QStringLiteral("placeholder"));
            frame.insert(QStringLiteral("label"), QStringLiteral("Image"));
        }
    } else if (!text.isEmpty()) {
        frame.insert(QStringLiteral("type"), QStringLiteral("text"));
        frame.insert(QStringLiteral("text"), text);
        const QFontInfo font(qvariant_cast<QFont>(item->property("font")));
        const QColor color = qvariant_cast<QColor>(item->property("color"));
        bool validTransform = false;
        const auto transform = item->itemTransform(window->contentItem(), &validTransform);
        const qreal fontScale = validTransform ? std::sqrt(std::abs(transform.determinant())) : 1;
        frame.insert(QStringLiteral("textStyle"), QJsonObject{
            {QStringLiteral("family"), font.family()},
            {QStringLiteral("size"), std::max(1, qRound(font.pixelSize() * fontScale))},
            {QStringLiteral("color"), color.isValid() ? detail::replayColor(color) : QStringLiteral("#000000")}});
        const int horizontal = item->property("horizontalAlignment").toInt();
        const int vertical = item->property("verticalAlignment").toInt();
        frame.insert(QStringLiteral("textPosition"), QJsonObject{
            {"alignment", QJsonObject{{"horizontal", horizontal & Qt::AlignHCenter ? "center" :
                horizontal & Qt::AlignRight ? "right" : "left"},
                {"vertical", vertical & Qt::AlignVCenter ? "center" : vertical & Qt::AlignBottom ? "bottom" : "top"}}},
            {"padding", QJsonObject{{"left", item->property("leftPadding").toDouble()},
                {"right", item->property("rightPadding").toDouble()},
                {"top", item->property("topPadding").toDouble()}, {"bottom", item->property("bottomPadding").toDouble()}}}});
    } else {
        frame.insert(QStringLiteral("type"), QStringLiteral("shape"));
    }
    QJsonObject style;
    const bool nativeStyle = typeName.contains(QStringLiteral("StyleItem"));
    const bool nativeInput = nativeStyle && (typeName.contains(QStringLiteral("TextField")) ||
        typeName.contains(QStringLiteral("Edit")) || typeName.contains(QStringLiteral("ComboBox")) ||
        typeName.contains(QStringLiteral("SpinBox")));
    const QColor background = nativeStyle ? nativeControlColor(item, nativeInput) : qvariant_cast<QColor>(item->property("color"));
    style.insert(
        QStringLiteral("backgroundColor"),
        delegatedText || frame.value(QStringLiteral("type")).toString() == QStringLiteral("text")
            ? QStringLiteral("transparent")
            : detail::replayColor(background));
    qreal opacity = item->isVisible() ? 1 : 0;
    for (auto* current = item; current != nullptr; current = current->parentItem()) opacity *= current->opacity();
    style.insert(QStringLiteral("opacity"), opacity);
    style.insert(QStringLiteral("cornerRadius"), nativeStyle ? 2 : qRound(item->property("radius").toDouble()));
    if (nativeStyle) frame.insert(QStringLiteral("border"), QJsonObject{
        {"width", 1}, {"color", detail::replayColor(QGuiApplication::palette().color(QPalette::Mid))}});
    frame.insert(QStringLiteral("shapeStyle"), style);
    frames.append(frame);
    for (QQuickItem* child : children) {
        if (child->z() < 0) continue;
        if (!appendItem(
                child, window, windowCapture, captureAttempted,
                depth + 1, ids, nodes, elapsed, options, childViewport, frames) &&
            (nodes >= options.maxNodeCount || elapsed.elapsed() > 50)) break;
    }
    return true;
}

class QmlMonitor final : public QObject {
public:
    static QmlMonitor& instance() {
        static QmlMonitor value;
        return value;
    }

    bool install(const AutomaticInstrumentationOptions& value) {
        auto* app = qobject_cast<QGuiApplication*>(QCoreApplication::instance());
        if (app == nullptr) return false;
        options = value;
        options.replay.snapshotIntervalMs = std::clamp(options.replay.snapshotIntervalMs, 1'000, 10'000);
        options.replay.maxNodeCount = std::clamp(options.replay.maxNodeCount, 1, 2'000);
        options.replay.maxTreeDepth = std::clamp(options.replay.maxTreeDepth, 0, 64);
        options.replay.maxTextLength = std::clamp(options.replay.maxTextLength, 0, 256);
        options.replay.maxAttributeValueLength = std::clamp(options.replay.maxAttributeValueLength, 0, 512);
        options.replay.maxImageBytes = std::clamp(options.replay.maxImageBytes, 0, 512 * 1024);
        options.replay.maxImageDimension = std::clamp(options.replay.maxImageDimension, 1, 1'024);
        registerQmlTypes();
        if (!installed) {
            app->installEventFilter(this);
            timer.setParent(this);
            QObject::connect(&timer, &QTimer::timeout, this, [this]() { captureAll(); });
            changeTimer.setParent(this);
            changeTimer.setInterval(100);
            QObject::connect(&changeTimer, &QTimer::timeout, this, [this]() {
                if (!dirty) return;
                dirty = false;
                captureAll();
            });
            installed = true;
        }
        timer.start(std::max(1, options.replay.snapshotIntervalMs));
        changeTimer.start();
        for (QWindow* window : app->topLevelWindows()) {
            auto* quick = qobject_cast<QQuickWindow*>(window);
            if (quick == nullptr || !quick->isVisible()) continue;
            registerWindow(quick);
            capture(quick);
            if (quick->isActive()) {
                detail::activateAutomaticView(quick, windowName(quick));
            }
        }
        return true;
    }

    void uninstall() {
        if (!installed) return;
        if (auto* app = qobject_cast<QGuiApplication*>(QCoreApplication::instance())) {
            for (QWindow* window : app->topLevelWindows()) {
                if (auto* quick = qobject_cast<QQuickWindow*>(window)) {
                    detail::deactivateAutomaticView(quick);
                }
            }
            app->removeEventFilter(this);
        }
        timer.stop();
        changeTimer.stop();
        for (const auto& connection : connections) QObject::disconnect(connection);
        connections.clear();
        windows.clear();
        ids = {};
        dirty = false;
        detail::clearReplayScene(QStringLiteral("qt_qml"));
        installed = false;
    }

    void capture(QQuickWindow* window) {
        if (!installed || window == nullptr || !window->isVisible() ||
            !detail::isAutomaticViewWindow(window)) return;
        // A synchronous capture immediately after resize can precede the
        // content item's resize/anchor updates. Wait for the GUI event to finish.
        if (window->contentItem()->size() != QSizeF(window->size())) {
            const QPointer<QQuickWindow> pendingWindow(window);
            QTimer::singleShot(0, this, [this, pendingWindow]() {
                if (pendingWindow != nullptr) capture(pendingWindow);
            });
            return;
        }
        bool truncated = false;
        collecting = true;
        const QJsonArray frames = detail::collectQmlReplayScene(window, options.replay, ids, &truncated);
        if (identityEpoch != ids.epoch()) {
            identityEpoch = ids.epoch();
            detail::clearReplayScene(QStringLiteral("qt_qml"));
        }
        collecting = false;
        const qint64 timestamp = QDateTime::currentMSecsSinceEpoch();
        if (!frames.isEmpty()) {
            detail::submitReplayScene(
                QStringLiteral("qt_qml"),
                frames,
                timestamp, window);
        }
        if (truncated) {
            emit Sdk::instance().diagnosticMessage(
                QStringLiteral("qt_replay"),
                QStringLiteral("Qt Quick Replay snapshot was truncated by its capture budget."));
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
        auto* window = qobject_cast<QQuickWindow*>(watched);
        if (window != nullptr) {
            switch (event->type()) {
            case QEvent::Show:
            case QEvent::Expose:
                if (window->isVisible()) {
                    detail::activateAutomaticView(window, windowName(window));
                    registerWindow(window);
                }
                break;
            case QEvent::WindowActivate:
                detail::activateAutomaticView(window, windowName(window));
                break;
            case QEvent::Close:
                detail::deactivateAutomaticView(window);
                break;
            case QEvent::MouseButtonPress:
            case QEvent::MouseButtonRelease: {
                const auto* mouse = static_cast<QMouseEvent*>(event);
                const bool released = event->type() == QEvent::MouseButtonRelease;
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
                const QPointF scene = mouse->position();
#else
                const QPointF scene = mouse->localPos();
#endif
                QQuickItem* target = hitTest(window->contentItem(), scene);
                QString name = itemName(target);
                ReplayPrivacy privacy = Sdk::instance().resolvedReplayPrivacy(target);
                const bool hideTouch = privacy.hidden || privacy.touch == ReplayTouchPrivacy::hide;
                if (released) (void)Sdk::instance().startAction(
                    hideTouch ? QStringLiteral("hidden") : name, QStringLiteral("click"));
                if (mouse->button() != Qt::LeftButton || hideTouch) break;
                const qint64 timestamp = QDateTime::currentMSecsSinceEpoch();
                Sdk::instance().writeFrameworkReplayRecord(
                    QStringLiteral("qt_qml"),
                    detail::replayIncrementalRecord(released ? QStringLiteral("pointer_up") : QStringLiteral("pointer_down"),
                                                    name, scene, timestamp),
                    timestamp,
                    false);
                break;
            }
            case QEvent::KeyRelease: {
                const auto* key = static_cast<QKeyEvent*>(event);
                if (!key->isAutoRepeat() &&
                    (key->key() == Qt::Key_Return || key->key() == Qt::Key_Enter ||
                     key->key() == Qt::Key_Space)) {
                    (void)Sdk::instance().startAction(
                        itemName(window->activeFocusItem()),
                        QStringLiteral("key"));
                }
                break;
            }
            case QEvent::TouchEnd: {
                const auto* touch = static_cast<QTouchEvent*>(event);
                QPointF scene;
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
                if (!touch->points().isEmpty()) {
                    scene = touch->points().constFirst().position();
                }
#else
                if (!touch->touchPoints().isEmpty()) {
                    scene = touch->touchPoints().constFirst().pos();
                }
#endif
                QQuickItem* target = hitTest(window->contentItem(), scene);
                QString name = itemName(target);
                const ReplayPrivacy privacy = Sdk::instance().resolvedReplayPrivacy(target);
                if (privacy.hidden || privacy.touch == ReplayTouchPrivacy::hide) {
                    name = QStringLiteral("hidden");
                    scene = {};
                }
                (void)Sdk::instance().startAction(name, QStringLiteral("touch"));
                const qint64 timestamp = QDateTime::currentMSecsSinceEpoch();
                Sdk::instance().writeFrameworkReplayRecord(
                    QStringLiteral("qt_qml"),
                    detail::replayIncrementalRecord(QStringLiteral("click"), name, scene, timestamp),
                    timestamp,
                    false);
                break;
            }
            case QEvent::Resize: {
                const auto* resize = static_cast<QResizeEvent*>(event);
                const QString name = windowName(window);
                const qint64 timestamp = QDateTime::currentMSecsSinceEpoch();
                Sdk::instance().writeFrameworkReplayRecord(
                    QStringLiteral("qt_qml"),
                    detail::replayIncrementalRecord(QStringLiteral("resize"), name, {}, timestamp, resize->size()),
                    timestamp,
                    false,
                    QStringLiteral("resize:%1").arg(name));
                break;
            }
            default:
                break;
            }
        } else if (auto* item = qobject_cast<QQuickItem*>(watched)) {
            if (event->type() == QEvent::FocusIn && isInputItem(item)) {
                const QString name = itemName(item);
                (void)Sdk::instance().startAction(name, QStringLiteral("input"));
                const qint64 timestamp = QDateTime::currentMSecsSinceEpoch();
                Sdk::instance().writeFrameworkReplayRecord(
                    QStringLiteral("qt_qml"),
                    detail::replayIncrementalRecord(QStringLiteral("input"), name, {}, timestamp),
                    timestamp,
                    false,
                    QStringLiteral("input:%1").arg(name));
            }
        }
        return false;
    }

    bool installed = false;

private:
    void registerWindow(QQuickWindow* window) {
        if (!windows.contains(window)) {
            windows.insert(window);
            connections.append(QObject::connect(window, &QQuickWindow::afterAnimating, this, [this, window]() {
                if (!collecting && detail::isAutomaticViewWindow(window)) dirty = true;
            }));
            connections.append(QObject::connect(window, &QObject::destroyed, this, [this, window]() {
                windows.remove(window);
            }));
        }
#if defined(_WIN32)
        detail::syncNativeReplayPrivacy(window);
        guance_rum_register_replay_window(
            Sdk::instance().nativeHandle(),
            replayWindowId(window->winId()));
#else
        Q_UNUSED(window)
#endif
    }

    void captureAll() {
        auto* app = qobject_cast<QGuiApplication*>(QCoreApplication::instance());
        if (app == nullptr) return;
        for (QWindow* window : app->topLevelWindows()) {
            if (auto* quick = qobject_cast<QQuickWindow*>(window); quick != nullptr && quick->isVisible()) capture(quick);
        }
    }

    AutomaticInstrumentationOptions options;
    QTimer timer;
    QTimer changeTimer;
    detail::ReplayNodeIds ids;
    unsigned int identityEpoch = 0;
    QSet<QQuickWindow*> windows;
    QVector<QMetaObject::Connection> connections;
    bool dirty = false;
    bool collecting = false;
};

} // namespace

ReplayAttached::ReplayAttached(QObject* target) : QObject(target), target_(target) {}
ReplayAttached::TextPrivacy ReplayAttached::textPrivacy() const { return text_; }
ReplayAttached::TouchPrivacy ReplayAttached::touchPrivacy() const { return touch_; }
ReplayAttached::ImagePrivacy ReplayAttached::imagePrivacy() const { return image_; }
bool ReplayAttached::hidden() const { return hidden_; }
void ReplayAttached::setTextPrivacy(TextPrivacy value) {
    text_ = value;
    Sdk::instance().setReplayTextPrivacy(target_, toTextPrivacy(value));
}
void ReplayAttached::setTouchPrivacy(TouchPrivacy value) {
    touch_ = value;
    Sdk::instance().setReplayTouchPrivacy(target_, toTouchPrivacy(value));
}
void ReplayAttached::setImagePrivacy(ImagePrivacy value) {
    image_ = value;
    Sdk::instance().setReplayImagePrivacy(target_, toImagePrivacy(value));
}
void ReplayAttached::setHidden(bool value) {
    hidden_ = value;
    Sdk::instance().setReplayHidden(target_, value);
}

ReplayAttached* Replay::qmlAttachedProperties(QObject* object) { return new ReplayAttached(object); }

Rum::Rum(QObject* parent) : QObject(parent) {}
void Rum::startView(const QString& name) { Sdk::instance().startView(name); }
void Rum::stopView() { Sdk::instance().stopView(); }
QString Rum::startAction(const QString& name, const QString& type, bool wait) { return Sdk::instance().beginAction(name, type, wait); }
void Rum::stopAction(const QString& id) { Sdk::instance().stopAction(id); }
void Rum::addError(const QString& message, const QString& type, const QString& stack) { Sdk::instance().addError(stack, message, type, QStringLiteral("qml")); }
bool Rum::addLog(const QString& content, const QString& status, const QVariantMap& properties) { return Sdk::instance().addLog(content, status, properties); }
void Rum::setUser(const QString& id, const QString& name, const QString& email) { Sdk::instance().setUser(id, name, email); }
void Rum::clearUser() { Sdk::instance().clearUser(); }
void Rum::addGlobalContext(const QString& key, const QVariant& value) { Sdk::instance().addGlobalContext(key, value); }
void Rum::flush() { Sdk::instance().flush(); }

void registerQmlTypes(const char* uri, int majorVersion, int minorVersion) {
    static bool registered = false;
    if (registered) return;
    qmlRegisterSingletonType<Rum>(
        uri,
        majorVersion,
        minorVersion,
        "GuanceRum",
        [](QQmlEngine*, QJSEngine*) -> QObject* { return new Rum; });
    qmlRegisterUncreatableType<Replay>(
        uri,
        majorVersion,
        minorVersion,
        "Replay",
        QStringLiteral("Replay is an attached property type."));
    registered = true;
}

bool QmlInstrumentation::install(const AutomaticInstrumentationOptions& options) {
    if (QCoreApplication::instance() == nullptr ||
        QThread::currentThread() != QCoreApplication::instance()->thread()) return false;
    return QmlMonitor::instance().install(options);
}
void QmlInstrumentation::uninstall() { QmlMonitor::instance().uninstall(); }
bool QmlInstrumentation::isInstalled() { return QmlMonitor::instance().installed; }
void QmlInstrumentation::captureSnapshot(QQuickWindow* window) { QmlMonitor::instance().capture(window); }

namespace detail {
QJsonArray collectQmlReplayScene(QQuickWindow* window, const ReplayOptions& options, ReplayNodeIds& ids, bool* truncated) {
    QJsonArray frames;
    if (truncated != nullptr) *truncated = false;
    if (window == nullptr) return frames;
    ids.prune();
    QElapsedTimer elapsed;
    elapsed.start();
    QImage capture;
    bool attempted = false;
    int nodes = 0;
    appendItem(window->contentItem(), window, capture, attempted, 0, ids, nodes, elapsed, options,
        QRectF(QPointF(0, 0), window->size()), frames);
    if (truncated != nullptr) *truncated = elapsed.elapsed() > 50 || nodes >= options.maxNodeCount;
    return frames;
}

void setQmlInstrumentationEnabled(bool enabled, const AutomaticInstrumentationOptions& options) {
    if (enabled) QmlInstrumentation::install(options);
    else QmlInstrumentation::uninstall();
}
void captureQmlReplaySnapshot() {
    auto* app = qobject_cast<QGuiApplication*>(QCoreApplication::instance());
    if (app == nullptr) return;
    for (QWindow* window : app->topLevelWindows()) {
        if (auto* quick = qobject_cast<QQuickWindow*>(window);
            quick != nullptr && quick->isVisible()) {
            QmlInstrumentation::captureSnapshot(quick);
        }
    }
}
} // namespace detail

} // namespace guance::qt
