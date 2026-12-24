#include "guance_qt_qml.hpp"

#include "guance_qt_internal.hpp"
#include "guance_qt_replay_style.hpp"
#include "guance_qt_replay_scene.hpp"

#include <QCoreApplication>
#include <QBuffer>
#include <QJSValue>
#include <QQmlProperty>
#include <QQmlListReference>
#include <QPainter>
#include <QColor>
#include <QDateTime>
#include <QDataStream>
#include <QElapsedTimer>
#include <QEvent>
#include <QFontInfo>
#include <QGuiApplication>
#include <QHash>
#include <QImage>
#include <QJSEngine>
#include <QJsonArray>
#include <QJsonObject>
#include <QKeyEvent>
#include <QKeySequence>
#include <QMouseEvent>
#include <QMetaProperty>
#include <QPalette>
#include <QQuickItem>
#include <QQuickWindow>
#include <QResizeEvent>
#include <QShortcutEvent>
#include <QThread>
#include <QTextDocument>
#include <QTimer>
#include <QTouchEvent>
#include <QTransform>
#include <QUrl>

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

QString itemText(QQuickItem* item, QString text, const ReplayPrivacy& privacy, int limit) {
    const bool input = isInputItem(item);
    const bool password = item->property("echoMode").toInt() != 0;
    if (item->property("textFormat").toInt() != 0 && Qt::mightBeRichText(text)) {
        QTextDocument document;
        document.setHtml(text);
        text = document.toPlainText();
    }
    if (password || privacy.text == ReplayTextPrivacy::maskAll ||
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

QPalette quickControlPalette(QObject* control) {
    QPalette palette = QGuiApplication::palette();
    if (!control) return palette;
    const auto value = control->property("palette");
    if (value.canConvert<QPalette>()) return value.value<QPalette>();
    if (auto* colors = value.value<QObject*>()) {
        const std::pair<QPalette::ColorRole, const char*> roles[] = {
            {QPalette::Base, "base"}, {QPalette::Button, "button"}, {QPalette::Highlight, "highlight"},
            {QPalette::HighlightedText, "highlightedText"}, {QPalette::WindowText, "windowText"},
            {QPalette::Text, "text"}, {QPalette::Mid, "mid"}, {QPalette::Midlight, "midlight"}};
        for (const auto& role : roles) {
            const QColor color = qvariant_cast<QColor>(colors->property(role.second));
            if (color.isValid()) palette.setColor(role.first, color);
        }
    }
    return palette;
}

QColor nativeControlColor(QQuickItem* item, bool input) {
    QObject* control = item->property("control").value<QObject*>();
    if (control == nullptr) control = item->parentItem();
    const auto palette = quickControlPalette(control);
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

bool appendQuickControl(QQuickItem* item, const QJsonObject& original, const QRectF& viewport,
    detail::ReplayNodeIds& ids, int& nodes, const ReplayOptions& options, QJsonArray& frames) {
    const QString type = QString::fromLatin1(item->metaObject()->className());
    QObject* control = item->property("control").value<QObject*>();
    if (!control) control = item->parentItem();
    bool dialRoot = false;
    for (auto* meta = item->metaObject(); meta; meta = meta->superClass())
        if (QString::fromLatin1(meta->className()) == QStringLiteral("QQuickDial")) dialRoot = true;
    if (dialRoot) control = item;
    QString controlType;
    if (control) for (auto* meta = control->metaObject(); meta; meta = meta->superClass()) controlType += QString::fromLatin1(meta->className()) + ' ';
    const bool native = type.contains("StyleItem");
    const bool indicator = control && control->property("indicator").value<QQuickItem*>() == item;
    const bool radio = controlType.contains("RadioButton") || controlType.contains("RadioDelegate");
    const bool check = controlType.contains("CheckBox") || controlType.contains("CheckDelegate");
    const bool toggle = controlType.contains("Switch");
    // Qt 5's Basic style paints progress inside one scene-graph item whose
    // geometry never changes; its public progress property carries the value.
    const bool progress = (native && type.contains("ProgressBar")) || type.contains("ProgressBarImpl") || type.contains("QQuickDefaultProgressBar");
    const bool busyDots = item->inherits("QQuickDefaultBusyIndicator");
    const bool slider = native && type.contains("Slider");
    const bool scrollbar = native && type.contains("ScrollBar");
    const bool dial = dialRoot || (native && type.contains("Dial")) || type.contains("QQuickDefaultDial");
    const bool spin = native && type.contains("SpinBox");
    const bool combo = native && type.contains("ComboBox");
    if (!((indicator || native) && (radio || check || toggle)) && !progress && !busyDots && !slider && !scrollbar && !dial && !spin && !combo) return false;
    const auto palette = quickControlPalette(control);
    QString controlPart;
    const int partProperty = item->metaObject()->indexOfProperty("subControl");
    if (partProperty >= 0) {
        // Native style enum values are not sequential across Qt releases.
        // Resolve names instead of assuming Groove=0, Handle=1, Up=1, etc.
        const auto values = item->metaObject()->property(partProperty).enumerator();
        controlPart = QString::fromLatin1(values.valueToKey(item->property("subControl").toInt()));
    }
    const QColor accent = palette.color(QPalette::Highlight);
    const QColor border = busyDots ? item->property("pen").value<QColor>() : palette.color(QPalette::Mid);
    QRectF bounds(original.value("x").toDouble(), original.value("y").toDouble(), original.value("width").toDouble(), original.value("height").toDouble());
    qreal opacity = item->isVisible() ? 1 : 0;
    for (auto* parent = item; parent; parent = parent->parentItem()) opacity *= parent->opacity();
    const auto shape = [&](int slot, const QRectF& rect, const QColor& background, int radius, int width) {
        if (rect.isEmpty() || (slot && nodes >= options.maxNodeCount)) return;
        QJsonObject frame{{"id", ids.get(item, slot)}, {"type", "shape"}, {"x", rect.x()}, {"y", rect.y()}, {"width", rect.width()}, {"height", rect.height()},
            {"shapeStyle", QJsonObject{{"backgroundColor", detail::replayColor(background)}, {"opacity", opacity}, {"cornerRadius", radius}}}};
        if (width) frame.insert("border", QJsonObject{{"width", width}, {"color", detail::replayColor(border)}});
        detail::setReplayClip(frame, rect, viewport); frames.append(frame); if (slot) ++nodes;
    };
    const auto symbol = [&](int slot, const QRectF& rect, const QString& value, const QColor& color) {
        if (nodes >= options.maxNodeCount) return;
        QJsonObject frame{{"id", ids.get(item, slot)}, {"type", "text"}, {"text", value}, {"x", rect.x()}, {"y", rect.y()}, {"width", rect.width()}, {"height", rect.height()},
            {"textStyle", QJsonObject{{"family", "Segoe UI Symbol"}, {"size", std::max(12, qRound(rect.height()))}, {"color", detail::replayColor(color)}}},
            {"textPosition", QJsonObject{{"alignment", QJsonObject{{"horizontal", "center"}, {"vertical", "center"}}}}},
            {"shapeStyle", QJsonObject{{"opacity", opacity}}}};
        detail::setReplayClip(frame, rect, viewport); frames.append(frame); ++nodes;
    };
    if ((indicator || native) && (radio || check || toggle)) {
        const bool checked = control->property("checked").toBool();
        shape(0, bounds, checked ? accent : palette.color(QPalette::Base), radio || toggle ? qRound(bounds.height() / 2) : 2, 1);
        if (toggle) {
            const qreal side = std::max(qreal(0), bounds.height() - 4);
            shape(1, QRectF(checked ? bounds.right() - side - 2 : bounds.left() + 2, bounds.top() + 2, side, side), palette.color(QPalette::WindowText), qRound(side / 2), 0);
        } else if (radio && checked) shape(1, bounds.adjusted(4, 4, -4, -4), palette.color(QPalette::HighlightedText), qRound(bounds.height() / 2), 0);
        else if (check && (checked || control->property("checkState").toInt() == Qt::PartiallyChecked))
            symbol(1, bounds, control->property("checkState").toInt() == Qt::PartiallyChecked ? QString(QChar(0x2212)) : QString(QChar(0x2713)), palette.color(QPalette::HighlightedText));
    } else if (busyDots) {
        // The Qt 5 default style draws the dots as scene graph nodes, with no
        // child QQuickItems. Represent a stable phase of the running indicator.
        if (!item->property("running").toBool()) return true;
        const qreal side = std::min(bounds.width(), bounds.height());
        const qreal diameter = side / 6;
        const qreal radius = (side - diameter) / 2;
        const QColor fill = item->property("fill").value<QColor>();
        constexpr int dots = 10;
        for (int i = 0; i < dots; ++i) {
            const qreal angle = i * (2 * 3.14159265358979323846 / dots);
            const QPointF center = bounds.center() + QPointF(radius * std::sin(angle), -radius * std::cos(angle));
            shape(i, QRectF(center.x() - diameter / 2, center.y() - diameter / 2, diameter, diameter),
                i == 0 ? fill : QColor(Qt::transparent), qRound(diameter / 2), 1);
        }
    } else if (progress) {
        shape(0, bounds, palette.color(QPalette::Base), 2, 1);
        QRectF fill = bounds.adjusted(2, 2, -2, -2);
        const qreal position = std::clamp(control->property("position").toDouble(), qreal(0), qreal(1));
        fill.setWidth(fill.width() * position);
        if (control->property("mirrored").toBool()) fill.moveRight(bounds.right() - 2);
        const QColor declaredColor = qvariant_cast<QColor>(item->property("color"));
        shape(1, fill, declaredColor.isValid() ? declaredColor : accent, 1, 0);
    } else if (dial) {
        const qreal side = std::min(bounds.width(), bounds.height());
        const QRectF circle(bounds.center().x() - side / 2, bounds.center().y() - side / 2, side, side);
        shape(0, circle, palette.color(QPalette::Button), qRound(side / 2), 1);
        const qreal angle = (225 - std::clamp(control->property("position").toDouble(), qreal(0), qreal(1)) * 270) * 3.14159265358979323846 / 180;
        shape(1, QRectF(circle.center().x() + std::cos(angle) * side * .32 - 3,
            circle.center().y() - std::sin(angle) * side * .32 - 3, 6, 6), accent, 3, 0);
    } else if (slider || scrollbar) {
        const bool handle = controlPart == QStringLiteral("Handle");
        if (!handle && !scrollbar) {
            const bool horizontal = control->property("orientation").toInt() == Qt::Horizontal;
            if (horizontal) { bounds.setY(bounds.center().y() - 2); bounds.setHeight(4); }
            else { bounds.setX(bounds.center().x() - 2); bounds.setWidth(4); }
        }
        shape(0, bounds, handle ? accent : palette.color(QPalette::Midlight), 2, 1);
    } else {
        shape(0, bounds, palette.color(QPalette::Base), 2, 1);
        if (spin && (controlPart == QStringLiteral("Up") || controlPart == QStringLiteral("Down")))
            symbol(1, bounds, controlPart == QStringLiteral("Up") ? QString(QChar(0x25b4)) : QString(QChar(0x25be)), palette.color(QPalette::Text));
        if (combo) symbol(1, QRectF(bounds.right() - 18, bounds.top(), 18, bounds.height()), QString(QChar(0x25be)), palette.color(QPalette::Text));
    }
    return true;
}

// Export the Canvas backing store only. A crop from the window would also
// include overlapping controls, including controls with stricter privacy.
void mapCanvasImage(QJsonObject& frame, QQuickItem* item, const ReplayPrivacy& privacy,
    const ReplayOptions& options, const QRectF& scene, const QRectF& viewport) {
    frame.insert("type", "placeholder");
    frame.insert("label", "Canvas");
    const QSizeF size = item->property("canvasSize").toSizeF();
    const QRectF backing(QPointF(), size);
    const bool large = size.width() * size.height() >
        options.largeImagePrivacyThreshold * options.largeImagePrivacyThreshold;
    // Text drawn into a bitmap cannot be individually masked.
    if (privacy.text != ReplayTextPrivacy::allow || privacy.image == ReplayImagePrivacy::maskAll ||
        (privacy.image == ReplayImagePrivacy::maskLargeOnly && large) || !viewport.contains(scene) ||
        size.isEmpty() || size.width() > options.maxImageDimension || size.height() > options.maxImageDimension ||
        item->property("canvasWindow").toRectF() != backing || options.maxImageBytes <= 0) return;

    QString url;
    if (!QMetaObject::invokeMethod(item, "toDataURL", Qt::DirectConnection,
            Q_RETURN_ARG(QString, url), Q_ARG(QString, QStringLiteral("image/png")))) return;
    const QString prefix = QStringLiteral("data:image/png;base64,");
    if (!url.startsWith(prefix)) return;
    const QString encoded = url.mid(prefix.size());
    if (encoded.isEmpty() || encoded.size() > 4 * ((qint64(options.maxImageBytes) + 2) / 3)) return;
    const auto png = QByteArray::fromBase64(encoded.toLatin1());
    if (png.size() > options.maxImageBytes || png.size() < 24 || !png.startsWith("\x89PNG\r\n\x1a\n")) return;
    // Check physical pixel dimensions too, for canvases backed by a high-DPI image.
    QDataStream header(png.mid(16, 8));
    quint32 width = 0, height = 0;
    header >> width >> height;
    if (!width || !height || width > quint32(options.maxImageDimension) || height > quint32(options.maxImageDimension)) return;
    frame.remove("label");
    frame.insert("type", "image");
    frame.insert("mimeType", "png");
    frame.insert("base64", encoded);
    frame.insert("isEmpty", false);
}

// A window readback is composited. Only use a crop when no other painted
// item can contribute content apart from an allowed rectangle behind it.
bool isolatedQuickSurface(QQuickItem* target, const QRectF& scene, const QRectF& viewport,
    const ReplayOptions& options, QElapsedTimer& elapsed) {
    if (!target->window() || scene.isEmpty() || !viewport.contains(scene)) return false;
    auto permitsPixels = [&](QQuickItem* item) {
        const auto p = detail::ReplayPrivacyResolver::resolve(item, options.privacy);
        const bool withinThreshold = item->width() * item->height() <=
            options.largeImagePrivacyThreshold * options.largeImagePrivacyThreshold;
        return !p.hidden && p.text == ReplayTextPrivacy::allow &&
            (p.image == ReplayImagePrivacy::maskNone || (withinThreshold && p.image == ReplayImagePrivacy::maskLargeOnly));
    };
    if (!permitsPixels(target)) return false;
    if (target->inherits("QQuickShaderEffect")) {
        // An effect can sample a different subtree. Accept plain image samplers
        // only, so a masked source item cannot reappear through a shader.
        const auto* meta = target->metaObject();
        while (meta && QByteArray(meta->className()) != "QQuickShaderEffect") {
            for (int i = meta->propertyOffset(); i < meta->propertyCount(); ++i) {
                const auto property = meta->property(i);
                const auto value = property.read(target);
                QObject* source = value.value<QObject*>();
                if (value.userType() == qMetaTypeId<QJSValue>()) source = value.value<QJSValue>().toQObject();
                if (source) {
                    auto* sampler = qobject_cast<QQuickItem*>(source);
                    if (!sampler || !sampler->inherits("QQuickImage") || !sampler->childItems().isEmpty() ||
                        QQmlProperty::read(sampler, "layer.enabled").toBool() || !permitsPixels(sampler)) return false;
                }
            }
            meta = meta->superClass();
        }
    }
    QList<QQuickItem*> pending{target->window()->contentItem()};
    int inspected = 0;
    while (!pending.isEmpty()) {
        auto* item = pending.takeLast();
        if (++inspected > options.maxNodeCount || elapsed.elapsed() > 50) return false;
        if (!item->isVisible() || item->opacity() == 0) continue;
        if (item != target && item->flags().testFlag(QQuickItem::ItemHasContents) &&
            item->mapRectToScene(item->boundingRect()).intersects(scene)) {
            if (!item->isAncestorOf(target) || !item->inherits("QQuickRectangle") || !permitsPixels(item)) return false;
        }
        pending.append(item->childItems());
    }
    return true;
}

// A styled header cell may use a gradient instead of its Rectangle.color.
// Paint just the color stops; its label stays a separate, maskable text frame.
QColor headerGradient(QQuickItem* cell, QJsonObject& frame, const ReplayPrivacy& privacy,
    const ReplayOptions& options, const QColor& fallback) {
    const auto value = cell->property("gradient");
    auto* gradient = value.userType() == qMetaTypeId<QJSValue>()
        ? value.value<QJSValue>().toQObject() : value.value<QObject*>();
    if (!gradient) return fallback;
    QQmlListReference stops(gradient, "stops");
    if (!stops.canCount() || !stops.canAt() || stops.count() == 0 || stops.count() > 64) return fallback;
    const bool horizontal = gradient->property("orientation").toInt() == Qt::Horizontal;
    const int length = std::min({qCeil(horizontal ? cell->width() : cell->height()), options.maxImageDimension, 256});
    QLinearGradient brush(0, 0, horizontal ? length : 0, horizontal ? 0 : length);
    for (int i = 0; i < stops.count(); ++i) {
        auto* stop = stops.at(i);
        if (!stop) return fallback;
        brush.setColorAt(stop->property("position").toReal(), stop->property("color").value<QColor>());
    }
    const bool large = cell->width() * cell->height() >
        options.largeImagePrivacyThreshold * options.largeImagePrivacyThreshold;
    const QColor first = brush.stops().first().second;
    if (length <= 0 || options.maxImageBytes <= 0 || privacy.image == ReplayImagePrivacy::maskAll ||
        (large && privacy.image == ReplayImagePrivacy::maskLargeOnly)) return first;
    QImage pixels(horizontal ? length : 1, horizontal ? 1 : length, QImage::Format_ARGB32_Premultiplied);
    pixels.fill(Qt::transparent);
    QPainter painter(&pixels);
    painter.fillRect(pixels.rect(), brush);
    painter.end();
    QByteArray png;
    QBuffer buffer(&png);
    if (!buffer.open(QIODevice::WriteOnly) || !pixels.save(&buffer, "PNG") || png.size() > options.maxImageBytes) return first;
    frame.insert("type", "image");
    frame.insert("mimeType", "png");
    frame.insert("base64", QString::fromLatin1(png.toBase64()));
    frame.insert("isEmpty", false);
    return Qt::transparent;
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
    const QRectF& parentViewport,
    QJsonArray& frames, bool embeddedScene = false) {
    if (item == nullptr) return false;
    const QString typeName = QString::fromLatin1(item->metaObject()->className());
    const bool nativeStyleItem = typeName.contains(QStringLiteral("StyleItem"));
    if ((!item->isVisible() && !nativeStyleItem) ||
        depth > options.maxTreeDepth || nodes >= options.maxNodeCount || elapsed.elapsed() > 50) {
        return false;
    }
    const QRectF scene = item->mapRectToScene(QRectF(0, 0, item->width(), item->height()));
    auto* content = item->parentItem();
    auto* header = content ? content->parentItem() : nullptr;
    const bool headerCell = header && header->inherits("QQuickHeaderViewBase") &&
        header->property("contentItem").value<QQuickItem*>() == content;
    QRectF viewport = parentViewport;
    if (headerCell) {
        viewport = viewport.intersected(header->mapRectToScene(header->boundingRect()));
        // TableView keeps offscreen delegates instantiated for reuse.
        if (!viewport.intersects(scene)) return true;
    }
    ++nodes;
    const ReplayPrivacy privacy = detail::ReplayPrivacyResolver::resolve(item, options.privacy);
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
    if (appendQuickControl(item, frame, viewport, ids, nodes, options, frames)) return true;
    auto children = item->childItems();
    std::stable_sort(children.begin(), children.end(), [](QQuickItem* left, QQuickItem* right) {
        return left->z() < right->z();
    });
    const QRectF childViewport = item->clip() ? viewport.intersected(scene) : viewport;
    // Qt paints negative-z children behind their parent's own content.
    for (auto* child : children) {
        if (child->z() >= 0) break;
        if (!appendItem(child, window, windowCapture, captureAttempted, depth + 1, ids,
                nodes, elapsed, options, childViewport, frames, embeddedScene) &&
            (nodes >= options.maxNodeCount || elapsed.elapsed() > 50)) break;
    }
    QString rawText = item->property("text").toString();
    // MonthGrid exposes the formatted month for optional labels. Its grid paints only day delegates.
    if (rawText.isEmpty() && !item->inherits("QQuickMonthGrid")) rawText = item->property("title").toString();
    // Controls and IconLabel expose the same text as their painted leaf item.
    const bool delegatedText = hasTextDescendant(item, rawText);
    const QString text = delegatedText ? QString() : itemText(item, rawText, privacy, options.maxTextLength);
    const bool spriteOrEffect = item->inherits("QQuickAnimatedSprite") || item->inherits("QQuickSpriteSequence") ||
        item->inherits("QQuickShaderEffect");
    QColor rowBackground;
    if (item->inherits("QQuickBorderImage")) {
        const auto source = item->property("source").toUrl();
        if (source.scheme() == QStringLiteral("image") && source.host() == QStringLiteral("__tablerow")) {
            // Controls 1 paints this background behind separate text delegates.
            // Cropping the composited window would bake those labels into the row.
            const auto state = source.path().mid(1).split(QLatin1Char('_'));
            const auto group = state.contains(QStringLiteral("active")) ? QPalette::Active : QPalette::Inactive;
            const auto role = state.contains(QStringLiteral("selected")) ? QPalette::Highlight :
                state.contains(QStringLiteral("alternate")) ? QPalette::AlternateBase : QPalette::Base;
            rowBackground = QGuiApplication::palette().color(group, role);
        }
    }
    if (rowBackground.isValid()) {
        frame.insert(QStringLiteral("type"), QStringLiteral("shape"));
    } else if (item->inherits("QQuickCanvasItem")) {
        mapCanvasImage(frame, item, privacy, options, scene, viewport);
    } else if (spriteOrEffect || typeName.contains(QStringLiteral("Image"), Qt::CaseInsensitive)) {
        const bool large = item->width() * item->height() >
            options.largeImagePrivacyThreshold * options.largeImagePrivacyThreshold;
        const bool allowImage = privacy.image == ReplayImagePrivacy::maskNone ||
            (privacy.image == ReplayImagePrivacy::maskLargeOnly && !large);
        bool emittedImage = false;
        if (allowImage && window != nullptr && options.maxImageDimension > 0 && options.maxImageBytes > 0 &&
            ((!spriteOrEffect && !embeddedScene) || isolatedQuickSurface(item, scene, viewport, options, elapsed))) {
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
    QColor background = nativeStyle ? nativeControlColor(item, nativeInput) : qvariant_cast<QColor>(item->property("color"));
    if (rowBackground.isValid()) background = rowBackground;
    if (headerCell && item->inherits("QQuickRectangle") && frame.value("type") == "shape")
        background = headerGradient(item, frame, privacy, options, background);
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
    else for (auto* object : item->children()) {
        // Reading Rectangle.border creates a default, invalid QQuickPen. Its
        // width is nevertheless 1, which would invent borders on every item.
        // Inspect only an existing pen created by the application's QML.
        if (QString::fromLatin1(object->metaObject()->className()) != QStringLiteral("QQuickPen")) continue;
        const qreal width = object->property("width").toDouble();
        if (width > 0) frame.insert(QStringLiteral("border"), QJsonObject{{"width", width},
            {"color", detail::replayColor(qvariant_cast<QColor>(object->property("color")))}});
        break;
    }
    frame.insert(QStringLiteral("shapeStyle"), style);
    frames.append(frame);
    if (item->inherits("QQuickWindowContainer")) {
        auto* embedded = qobject_cast<QQuickWindow*>(item->property("window").value<QObject*>());
        if (embedded && embedded != window && embedded->isVisible())
            detail::appendEmbeddedQuickWindow(embedded, scene, viewport, privacy, options, ids, depth, nodes, elapsed, frames);
    }
    for (QQuickItem* child : children) {
        if (child->z() < 0) continue;
        if (!appendItem(
                child, window, windowCapture, captureAttempted,
                depth + 1, ids, nodes, elapsed, options, childViewport, frames, embeddedScene) &&
            (nodes >= options.maxNodeCount || elapsed.elapsed() > 50)) break;
    }
    return true;
}

class QmlMonitor final : public QObject {
public:
    QmlMonitor() {
        timer.setParent(this);
        QObject::connect(&timer, &QTimer::timeout, this, [this]() { captureAll(); });
        changeTimer.setParent(this);
        changeTimer.setInterval(100);
        QObject::connect(&changeTimer, &QTimer::timeout, this, [this]() {
            if (!dirty) return;
            dirty = false;
            captureAll();
        });
    }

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
                detail::activateAutomaticView(quick, windowName(quick), options.enableAutomaticViews);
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
        for (const auto& window : connections) {
            QObject::disconnect(window.animation);
            QObject::disconnect(window.destroyed);
        }
        connections.clear();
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
                    detail::activateAutomaticView(window, windowName(window), options.enableAutomaticViews);
                    registerWindow(window);
                }
                break;
            case QEvent::WindowActivate:
                detail::activateAutomaticView(window, windowName(window), options.enableAutomaticViews);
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
        if (!connections.contains(window)) {
            auto& hooks = connections[window];
            hooks.animation = QObject::connect(window, &QQuickWindow::afterAnimating, this, [this, window]() {
                if (!collecting && detail::isAutomaticViewWindow(window)) dirty = true;
            });
            hooks.destroyed = QObject::connect(window, &QObject::destroyed, this, [this, window]() {
                connections.remove(window);
            });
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
    struct WindowConnections {
        QMetaObject::Connection animation;
        QMetaObject::Connection destroyed;
    };
    QHash<QQuickWindow*, WindowConnections> connections;
    bool dirty = false;
    bool collecting = false;
#if defined(GUANCE_QT_SUBSCRIPTION_TEST)
public:
    int subscriptionCount() const { return 2 * static_cast<int>(connections.size()); }
#endif
};

} // namespace

#if defined(GUANCE_QT_SUBSCRIPTION_TEST)
QObject* qmlMonitorForTest() { return &QmlMonitor::instance(); }
int qmlWindowConnectionsForTest() { return QmlMonitor::instance().subscriptionCount(); }
#endif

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
void appendEmbeddedQuickWindow(QQuickWindow* window, const QRectF& bounds, const QRectF& clip,
    const ReplayPrivacy& inherited, const ReplayOptions& options, ReplayNodeIds& ids,
    int depth, int& nodes, QElapsedTimer& elapsed, QJsonArray& frames) {
    if (!window || bounds.isEmpty() || depth >= options.maxTreeDepth || nodes >= options.maxNodeCount) return;
    const QRectF visible = bounds.intersected(clip);
    if (visible.isEmpty()) return;
    ReplayOptions nested = options;
    nested.privacy = ReplayPrivacyResolver::resolve(window, inherited);
    QJsonObject background{{"type", "shape"}, {"id", ids.get(window)}, {"x", bounds.x()}, {"y", bounds.y()},
        {"width", bounds.width()}, {"height", bounds.height()}, {"shapeStyle", QJsonObject{{"backgroundColor", replayColor(window->color())}}}};
    setReplayClip(background, bounds, visible);
    if (nested.privacy.hidden) {
        background.insert("type","placeholder");
        background.insert("label","Hidden");
    }
    frames.append(background);
    ++nodes;
    if (nested.privacy.hidden) return;
    QJsonArray local;
    QImage capture;
    bool attempted = false;
    appendItem(window->contentItem(), window, capture, attempted, depth + 1, ids, nodes, elapsed, nested,
        visible.translated(-bounds.topLeft()), local, true);
    for (const auto part : local) {
        auto frame = part.toObject();
        frame.insert("x", frame.value("x").toDouble() + bounds.x());
        frame.insert("y", frame.value("y").toDouble() + bounds.y());
        frames.append(frame);
    }
}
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
