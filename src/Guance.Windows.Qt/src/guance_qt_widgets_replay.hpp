#pragma once

#include "guance_qt_internal.hpp"
#include "guance_qt_delegate_replay.hpp"
#include "guance_qt_replay_scene.hpp"
#include "guance_qt_replay_style.hpp"
#include <QAbstractButton>
#include <QAbstractItemView>
#include <QAbstractSlider>
#include <QAbstractSpinBox>
#include <QBuffer>
#include <QCheckBox>
#include <QComboBox>
#include <QDial>
#include <QElapsedTimer>
#include <QFontInfo>
#include <QGraphicsProxyWidget>
#include <QGraphicsView>
#include <QGroupBox>
#include <QHeaderView>
#include <QIcon>
#include <QItemSelectionModel>
#include <QLCDNumber>
#include <QLineEdit>
#include <QMenu>
#include <QMenuBar>
#include <QPainter>
#include <QProgressBar>
#include <QRadioButton>
#include <QScrollBar>
#include <QStatusBar>
#include <QStyledItemDelegate>
#include <QStyleOption>
#include <QTableView>
#include <QTreeView>
#include <cmath>

namespace guance::qt::detail {

enum class WidgetMapping { none, children, complete };

// Prefer control semantics. Raster surfaces contain only the widget's own
// visible painting and share the same clipping, privacy and capture budget.
class WidgetReplayMapper {
public:
    WidgetReplayMapper(QWidget* widget, const QJsonObject& base, const QRectF& viewport,
        const ReplayPrivacy& privacy, const ReplayOptions& options, ReplayNodeIds& ids,
        int& nodes, QElapsedTimer& elapsed, QJsonArray& frames)
        : widget(widget), base(base), viewport(viewport), privacy(privacy), options(options),
          ids(ids), nodes(nodes), elapsed(elapsed), frames(frames) {}

    WidgetMapping collect() {
        if (auto* view = qobject_cast<QGraphicsView*>(widget->parentWidget()); view && view->viewport() == widget) {
            appendSurface(view->parentWidget() && view->parentWidget()->inherits("QPrintPreviewWidget")
                ? QStringLiteral("Print preview") : QStringLiteral("Graphics view"), view);
            return WidgetMapping::children;
        }
        if (widget->inherits("QSvgWidget") || widget->inherits("QSplashScreen") ||
            widget->inherits("QOpenGLWidget") || widget->inherits("QRhiWidget") ||
            widget->inherits("QSizeGrip") || widget->inherits("QRubberBand") || widget->inherits("QFocusFrame") ||
            widget->inherits("QColorPicker") || widget->inherits("QColorLuminancePicker") ||
            widget->inherits("QColorShowLabel") || widget->inherits("QWellArray") ||
            widget->inherits("QtPrivate::QColorPicker") || widget->inherits("QtPrivate::QColorLuminancePicker") ||
            widget->inherits("QtPrivate::QColorShowLabel") || widget->inherits("QtPrivate::QWellArray")) {
            appendSurface(QStringLiteral("Graphic"));
            return WidgetMapping::children;
        }
        if (auto* view = qobject_cast<QAbstractItemView*>(widget->parentWidget());
            view != nullptr && view->viewport() == widget) {
            shape(0, widget->rect(), widget->palette().color(QPalette::Base));
            if (auto* header = qobject_cast<QHeaderView*>(view)) headers(header);
            else items(view);
            return WidgetMapping::children;
        }
        if (auto* menu = qobject_cast<QMenu*>(widget)) {
            shape(0, widget->rect(), color(QPalette::Window), 1);
            for (auto* action : menu->actions()) actionFrame(action, menu->actionGeometry(action), menu->activeAction() == action);
            return WidgetMapping::children;
        }
        if (auto* bar = qobject_cast<QMenuBar*>(widget)) {
            shape(0, widget->rect(), color(QPalette::Window));
            for (auto* action : bar->actions()) actionFrame(action, bar->actionGeometry(action), bar->activeAction() == action);
            return WidgetMapping::children;
        }
        if (auto* status = qobject_cast<QStatusBar*>(widget)) {
            shape(0, widget->rect(), color(QPalette::Window));
            text(1, widget->contentsRect(), status->currentMessage());
            return WidgetMapping::children;
        }
        if (auto* progress = qobject_cast<QProgressBar*>(widget)) {
            shape(0, widget->rect(), color(QPalette::Base), 1);
            const auto inner = widget->rect().adjusted(2, 2, -2, -2);
            const qreal ratio = fraction(progress->value(), progress->minimum(), progress->maximum());
            const bool horizontal = progress->orientation() == Qt::Horizontal;
            const bool reverse = progress->invertedAppearance() ^ (horizontal && widget->layoutDirection() == Qt::RightToLeft);
            QRectF fill = inner;
            if (horizontal) { fill.setWidth(inner.width() * ratio); if (reverse) fill.moveRight(inner.right()); }
            else { fill.setHeight(inner.height() * ratio); if (!reverse) fill.moveBottom(inner.bottom()); }
            shape(1, fill, color(QPalette::Highlight));
            if (progress->minimum() == 0 && progress->maximum() == 0) symbol(3, widget->rect(), QStringLiteral("..."));
            if (progress->isTextVisible()) text(2, widget->rect(), progress->text(), Qt::AlignCenter);
            return WidgetMapping::complete;
        }
        if (auto* slider = qobject_cast<QAbstractSlider*>(widget)) {
            sliderFrame(slider);
            return WidgetMapping::complete;
        }
        if (auto* lcd = qobject_cast<QLCDNumber*>(widget)) {
            shape(0, widget->rect(), color(QPalette::Window), lcd->frameWidth());
            const QString value = lcd->mode() == QLCDNumber::Dec ? QString::number(lcd->value(), 'g', lcd->digitCount())
                : QString::number(lcd->intValue(), lcd->mode() == QLCDNumber::Hex ? 16 : lcd->mode() == QLCDNumber::Oct ? 8 : 2);
            QFont displayFont = widget->font();
            displayFont.setFamily(QStringLiteral("Consolas"));
            displayFont.setPixelSize(std::max(1, qFloor(std::min(widget->contentsRect().height() * .8,
                widget->contentsRect().width() * 1.6 / std::max(1, lcd->digitCount())))));
            text(1, widget->contentsRect(), value, Qt::AlignRight | Qt::AlignVCenter, false, 0, {}, displayFont);
            return WidgetMapping::complete;
        }
        if (auto* button = qobject_cast<QAbstractButton*>(widget)) {
            const bool check = qobject_cast<QCheckBox*>(button) != nullptr;
            const bool radio = qobject_cast<QRadioButton*>(button) != nullptr;
            if (check || radio) {
                QStyleOptionButton option;
                option.initFrom(button);
                const auto indicator = widget->style()->subElementRect(check ? QStyle::SE_CheckBoxIndicator : QStyle::SE_RadioButtonIndicator, &option, widget);
                const auto content = widget->style()->subElementRect(check ? QStyle::SE_CheckBoxContents : QStyle::SE_RadioButtonContents, &option, widget);
                shape(0, widget->rect(), Qt::transparent);
                const auto state = check ? qobject_cast<QCheckBox*>(button)->checkState() : button->isChecked() ? Qt::Checked : Qt::Unchecked;
                indicatorFrame(1, indicator, state, radio);
                text(4, content, plain(button->text()), Qt::AlignLeft | Qt::AlignVCenter);
            } else {
                shape(0, widget->rect(), color(button->isDown() || button->isChecked() ? QPalette::Highlight : QPalette::Button), 1, 2);
                QRect content = widget->rect().adjusted(4, 2, -4, -2);
                if (!button->icon().isNull()) {
                    const int width = std::min(button->iconSize().width(), content.width());
                    const QRect iconRect(content.left(), content.center().y() - button->iconSize().height() / 2, width, button->iconSize().height());
                    icon(1, iconRect, button->icon());
                    content.setLeft(iconRect.right() + 5);
                }
                const bool toolbox = QString::fromLatin1(button->metaObject()->className()).contains(QStringLiteral("ToolBoxButton"));
                text(2, content, plain(button->text()), toolbox ? Qt::AlignLeft | Qt::AlignVCenter : Qt::AlignCenter);
            }
            return WidgetMapping::children;
        }
        if (auto* combo = qobject_cast<QComboBox*>(widget)) {
            shape(0, widget->rect(), color(QPalette::Base), 1);
            QStyleOptionComboBox option;
            option.initFrom(combo); option.editable = combo->isEditable();
            const QRect arrow = widget->style()->subControlRect(QStyle::CC_ComboBox, &option, QStyle::SC_ComboBoxArrow, widget);
            symbol(1, arrow, QString(QChar(0x25be)));
            if (!combo->isEditable()) {
                QRect content = widget->style()->subControlRect(QStyle::CC_ComboBox, &option, QStyle::SC_ComboBoxEditField, widget);
                if (!combo->itemIcon(combo->currentIndex()).isNull()) {
                    const QRect iconRect(content.left(), content.top(), content.height(), content.height());
                    icon(2, iconRect, combo->itemIcon(combo->currentIndex())); content.setLeft(iconRect.right() + 4);
                }
                text(3, content, combo->currentText(), Qt::AlignLeft | Qt::AlignVCenter, true);
            }
            return WidgetMapping::children;
        }
        if (auto* line = qobject_cast<QLineEdit*>(widget)) {
            shape(0, widget->rect(), color(QPalette::Base), line->hasFrame() ? 1 : 0);
            text(1, widget->contentsRect().adjusted(3, 0, -3, 0), line->displayText(), line->alignment() | Qt::AlignVCenter, true);
            return WidgetMapping::children;
        }
        if (auto* spin = qobject_cast<QAbstractSpinBox*>(widget)) {
            shape(0, widget->rect(), color(QPalette::Base), spin->hasFrame() ? 1 : 0);
            if (spin->buttonSymbols() != QAbstractSpinBox::NoButtons) {
                QStyleOptionSpinBox option; option.initFrom(spin); option.buttonSymbols = spin->buttonSymbols(); option.frame = spin->hasFrame();
                const auto up = widget->style()->subControlRect(QStyle::CC_SpinBox, &option, QStyle::SC_SpinBoxUp, widget);
                const auto down = widget->style()->subControlRect(QStyle::CC_SpinBox, &option, QStyle::SC_SpinBoxDown, widget);
                shape(1, up, color(QPalette::Button), 1); shape(2, down, color(QPalette::Button), 1);
                symbol(3, up, spin->buttonSymbols() == QAbstractSpinBox::PlusMinus ? "+" : QString(QChar(0x25b4)));
                symbol(4, down, spin->buttonSymbols() == QAbstractSpinBox::PlusMinus ? "-" : QString(QChar(0x25be)));
            }
            return WidgetMapping::children;
        }
        if (auto* group = qobject_cast<QGroupBox*>(widget)) {
            shape(0, widget->rect(), Qt::transparent, 1);
            const int height = QFontMetrics(group->font()).height() + 4;
            const int left = group->isCheckable() ? 26 : 8;
            if (group->isCheckable()) indicatorFrame(2, QRect(7, 1, 13, 13), group->isChecked() ? Qt::Checked : Qt::Unchecked, false);
            text(1, QRect(left, 0, std::max(0, group->width() - left - 8), height), plain(group->title()), group->alignment() | Qt::AlignTop);
            return WidgetMapping::children;
        }
        return WidgetMapping::none;
    }

    // Called only for a fallback shape. A custom paintEvent can have no Qt
    // metaobject or child nodes, so look for actual drawing, not class names.
    QJsonObject unmappedPainting() const {
        if (privacy.text != ReplayTextPrivacy::allow || privacy.image == ReplayImagePrivacy::maskAll ||
            widget->isWindow() || widget->layout() || qobject_cast<QFrame*>(widget) ||
            widget->inherits("QTabBar") || widget->inherits("QSplitterHandle") ||
            widget->testAttribute(Qt::WA_PaintOnScreen) || !available()) return {};
        if (const auto* scroll = qobject_cast<QAbstractScrollArea*>(widget->parentWidget());
            scroll && scroll->viewport() == widget) return {};
        // Editors and foreign renderers own their privacy and content mappings,
        // including any private implementation widgets beneath them.
        for (auto* owner = widget; owner; owner = owner->parentWidget()) {
            if (owner->inherits("QWebEngineView") || owner->inherits("QQuickWidget") ||
                owner->inherits("QWindowContainer") || qobject_cast<QLineEdit*>(owner) ||
                qobject_cast<QAbstractSpinBox*>(owner) || qobject_cast<QComboBox*>(owner) ||
                owner->inherits("QTextEdit") || owner->inherits("QPlainTextEdit") ||
                qobject_cast<QAbstractItemView*>(owner)) return {};
            if (owner->isWindow()) break;
        }
        return paintedSurface({}, nullptr);
    }

private:
    QWidget* widget;
    QJsonObject base;
    QRectF viewport;
    ReplayPrivacy privacy;
    const ReplayOptions& options;
    ReplayNodeIds& ids;
    int& nodes;
    QElapsedTimer& elapsed;
    QJsonArray& frames;
    bool rootEmitted = false;

    bool available() const { return nodes < options.maxNodeCount && elapsed.elapsed() <= 50; }
    QColor color(QPalette::ColorRole role) const { return widget->palette().color(widget->isEnabled() ? QPalette::Active : QPalette::Disabled, role); }
    static qreal fraction(int value, int minimum, int maximum) {
        return maximum > minimum ? std::clamp((static_cast<qreal>(value) - minimum) / (static_cast<qreal>(maximum) - minimum), qreal(0), qreal(1)) : 0;
    }
    static QString plain(QString value) { value.replace("&&", "\x1f"); value.remove('&'); value.replace(QChar(0x1f), '&'); return value; }
    QString privateText(QString value, bool input) const {
        if (privacy.text == ReplayTextPrivacy::maskAll || (input && privacy.text != ReplayTextPrivacy::allow)) value = maskedText(value);
        return value.left(options.maxTextLength);
    }
    QJsonObject part(int id, const QRectF& local) const {
        QJsonObject result{{"id", id}, {"x", base.value("x").toDouble() + local.x()}, {"y", base.value("y").toDouble() + local.y()},
            {"width", std::max(qreal(0), local.width())}, {"height", std::max(qreal(0), local.height())}};
        setReplayClip(result, QRectF(result.value("x").toDouble(), result.value("y").toDouble(), local.width(), local.height()), viewport);
        return result;
    }
    void appendFrame(QJsonObject frame) {
        if (!rootEmitted && frame.value("id") == base.value("id")) {
            frames.append(frame); rootEmitted = true; return;
        }
        if (!available()) return;
        frames.append(frame); ++nodes;
    }
    void appendSurface(const QString& label, QGraphicsView* view = nullptr) {
        const auto surface = paintedSurface(label, view);
        if (!surface.isEmpty()) appendFrame(surface);
    }
    QJsonObject paintedSurface(const QString& label, QGraphicsView* view) const {
        const QPoint origin(base.value("x").toInt(), base.value("y").toInt());
        const QRect source = widget->rect().intersected(viewport.toRect().translated(-origin));
        if (source.isEmpty()) return {};
        auto frame = part(base.value("id").toInt(), source);
        frame.insert("type", "placeholder");
        frame.insert("label", label);
        // Keep the existing semantic shape if an optional fallback has no
        // permitted image. Known graphics controls have a labelled placeholder.
        const QJsonObject fallback = label.isEmpty() ? QJsonObject{} : frame;
        const bool large = qint64(widget->width()) * widget->height() >
            options.largeImagePrivacyThreshold * options.largeImagePrivacyThreshold;
        // Page text and images share one paint surface and must be masked together.
        if (privacy.text == ReplayTextPrivacy::allow && privacy.image != ReplayImagePrivacy::maskAll &&
            !(privacy.image == ReplayImagePrivacy::maskLargeOnly && large) &&
            options.maxImageDimension > 0 && options.maxImageBytes > 0) {
            if (widget->graphicsEffect() || widget->testAttribute(Qt::WA_WState_InPaintEvent)) return fallback;
            if (view && view->scene()) {
                const auto scenePrivacy = ReplayPrivacyResolver::resolve(view->scene(), privacy);
                const auto allowed = [large](const ReplayPrivacy& p) {
                    return !p.hidden && p.text == ReplayTextPrivacy::allow &&
                        (p.image == ReplayImagePrivacy::maskNone || (!large && p.image == ReplayImagePrivacy::maskLargeOnly));
                };
                if (!allowed(scenePrivacy)) return fallback;
                QSet<QGraphicsItem*> checked;
                for (auto* visible : view->items(source, Qt::IntersectsItemBoundingRect)) {
                    for (auto* item = visible; item && !checked.contains(item); item = item->parentItem()) {
                        auto* object = item->toGraphicsObject();
                        if (checked.size() >= options.maxNodeCount || !available() || item->graphicsEffect() ||
                            qobject_cast<QGraphicsProxyWidget*>(object) ||
                            (object && !allowed(ReplayPrivacyResolver::resolve(object, scenePrivacy)))) {
                            return fallback;
                        }
                        checked.insert(item);
                    }
                }
            }
            QSize size = source.size();
            if (std::max(size.width(), size.height()) > options.maxImageDimension)
                size.scale(options.maxImageDimension, options.maxImageDimension, Qt::KeepAspectRatio);
            QImage image(size, QImage::Format_ARGB32_Premultiplied);
            if (!image.isNull()) {
                image.fill(view && widget->autoFillBackground()
                    ? widget->palette().color(widget->backgroundRole()) : QColor(Qt::transparent));
                QPainter painter(&image);
                if (view) {
                    view->render(&painter, QRectF(QPointF(), size), source, Qt::IgnoreAspectRatio);
                } else {
                    painter.scale(qreal(size.width()) / source.width(), qreal(size.height()) / source.height());
                    // Draw only this widget's own paint surface. Children are visited independently.
                    widget->render(&painter, QPoint(), QRegion(source), QWidget::RenderFlags());
                }
                painter.end();
                if (label.isEmpty()) {
                    // Blank and uniformly filled containers retain their cheap
                    // shape; emit a PNG only if paintEvent supplied detail.
                    const auto* pixels = reinterpret_cast<const QRgb*>(image.constBits());
                    const auto* end = pixels + size_t(image.width()) * image.height();
                    if (std::all_of(pixels + 1, end, [first = *pixels](QRgb pixel) { return pixel == first; }))
                        return {};
                }
                QByteArray bytes;
                QBuffer buffer(&bytes);
                if (buffer.open(QIODevice::WriteOnly) && image.save(&buffer, "PNG") && bytes.size() <= options.maxImageBytes) {
                    frame.remove("label");
                    frame.insert("type", "image");
                    frame.insert("mimeType", "png");
                    frame.insert("base64", QString::fromLatin1(bytes.toBase64()));
                    frame.insert("isEmpty", false);
                    return frame;
                }
            }
        }
        return fallback;
    }
    void symbol(int slot, const QRectF& local, const QString& value, int id = 0) {
        auto frame = part(id ? id : ids.get(widget, slot), local);
        frame.insert("type", "text"); frame.insert("text", value);
        frame.insert("textStyle", QJsonObject{{"family", "Segoe UI Symbol"}, {"size", std::max(12, qRound(local.height()))},
            {"color", replayColor(color(QPalette::WindowText))}});
        frame.insert("textPosition", QJsonObject{{"alignment", QJsonObject{{"horizontal", "center"}, {"vertical", "center"}}}});
        appendFrame(frame);
    }
    void shape(int slot, const QRectF& local, const QColor& background, int border = 0, int radius = 0, int id = 0) {
        if (local.isEmpty()) return;
        auto frame = part(id ? id : ids.get(widget, slot), local);
        frame.insert("type", "shape");
        frame.insert("shapeStyle", QJsonObject{{"backgroundColor", replayColor(background)}, {"opacity", widget->windowOpacity()}, {"cornerRadius", radius}});
        if (border) frame.insert("border", QJsonObject{{"width", border}, {"color", replayColor(color(QPalette::Mid))}});
        appendFrame(frame);
    }
    void text(int slot, const QRectF& local, const QString& value, Qt::Alignment alignment = Qt::AlignLeft | Qt::AlignVCenter,
        bool input = false, int id = 0, const QColor& foreground = {}, const QFont& customFont = {}) {
        if (value.isEmpty() || local.isEmpty()) return;
        auto frame = part(id ? id : ids.get(widget, slot), local);
        const QFontInfo font(customFont == QFont() ? widget->font() : customFont);
        frame.insert("type", "text"); frame.insert("text", privateText(value, input));
        frame.insert("textStyle", QJsonObject{{"family", font.family()}, {"size", std::max(1, font.pixelSize())},
            {"color", replayColor(foreground.isValid() ? foreground : color(QPalette::WindowText))}});
        frame.insert("textPosition", QJsonObject{{"alignment", QJsonObject{
            {"horizontal", alignment.testFlag(Qt::AlignHCenter) ? "center" : alignment.testFlag(Qt::AlignRight) ? "right" : "left"},
            {"vertical", alignment.testFlag(Qt::AlignVCenter) ? "center" : alignment.testFlag(Qt::AlignBottom) ? "bottom" : "top"}}}});
        frame.insert("shapeStyle", QJsonObject{{"backgroundColor", "transparent"}, {"opacity", widget->windowOpacity()}});
        appendFrame(frame);
    }
    void icon(int slot, const QRect& local, const QIcon& source, int id = 0) {
        if (source.isNull() || local.isEmpty()) return;
        auto frame = part(id ? id : ids.get(widget, slot), local);
        const bool large = local.width() > options.largeImagePrivacyThreshold || local.height() > options.largeImagePrivacyThreshold;
        if (privacy.image == ReplayImagePrivacy::maskNone || (privacy.image == ReplayImagePrivacy::maskLargeOnly && !large)) {
            const int size = std::min(options.maxImageDimension, std::max(local.width(), local.height()));
            const QPixmap pixmap = source.pixmap(QSize(size, size), widget->isEnabled() ? QIcon::Normal : QIcon::Disabled);
            QByteArray bytes; QBuffer buffer(&bytes); buffer.open(QIODevice::WriteOnly); pixmap.save(&buffer, "PNG");
            if (!bytes.isEmpty() && bytes.size() <= options.maxImageBytes) {
                frame.insert("type", "image"); frame.insert("mimeType", "png"); frame.insert("base64", QString::fromLatin1(bytes.toBase64())); frame.insert("isEmpty", false);
            }
        }
        if (!frame.contains("type")) { frame.insert("type", "placeholder"); frame.insert("label", "Image"); }
        appendFrame(frame);
    }
    void indicatorFrame(int slot, const QRectF& rect, Qt::CheckState state, bool radio, int firstId = 0, int secondId = 0) {
        shape(slot, rect, color(state == Qt::Unchecked ? QPalette::Base : QPalette::Highlight), 1, radio ? qRound(rect.height() / 2) : 2, firstId);
        if (state == Qt::Unchecked) return;
        // State symbols describe the control rather than business text; the
        // text masking policy must not erase a checkmark or radio indicator.
        if (radio) shape(slot + 1, rect.adjusted(4, 4, -4, -4), color(QPalette::HighlightedText), 0, qRound(rect.height() / 2), secondId);
        else {
            auto frame = part(secondId ? secondId : ids.get(widget, slot + 1), rect);
            frame.insert("type", "text"); frame.insert("text", state == Qt::PartiallyChecked ? QString(QChar(0x2212)) : QString(QChar(0x2713)));
            frame.insert("textStyle", QJsonObject{{"family", "Segoe UI Symbol"}, {"size", qRound(rect.height())}, {"color", replayColor(color(QPalette::HighlightedText))}});
            frame.insert("textPosition", QJsonObject{{"alignment", QJsonObject{{"horizontal", "center"}, {"vertical", "center"}}}});
            appendFrame(frame);
        }
    }
    void actionFrame(QAction* action, const QRect& rect, bool selected) {
        if (!action->isVisible() || rect.isEmpty() || !available()) return;
        const int id = ids.get(action);
        if (action->isSeparator()) { shape(0, QRect(rect.left(), rect.center().y(), rect.width(), 1), color(QPalette::Mid), 0, 0, id); return; }
        shape(0, rect, selected ? color(QPalette::Highlight) : QColor(Qt::transparent), 0, 0, id);
        QRect content = rect.adjusted(5, 0, -5, 0);
        if (action->isCheckable()) {
            QRect indicator(content.left(), content.center().y() - 6, 13, 13);
            indicatorFrame(1, indicator, action->isChecked() ? Qt::Checked : Qt::Unchecked, false, ids.get(action, 1), ids.get(action, 2));
            content.setLeft(indicator.right() + 5);
        }
        if (!action->icon().isNull()) { const QRect r(content.left(), content.center().y() - 8, 16, 16); icon(3, r, action->icon(), ids.get(action, 3)); content.setLeft(r.right() + 5); }
        text(4, content, plain(action->text()), Qt::AlignLeft | Qt::AlignVCenter, false, ids.get(action, 4),
            selected ? color(QPalette::HighlightedText) : action->isEnabled() ? color(QPalette::WindowText) : widget->palette().color(QPalette::Disabled, QPalette::WindowText));
    }
    void sliderFrame(QAbstractSlider* slider) {
        shape(0, widget->rect(), Qt::transparent);
        const qreal ratio = fraction(slider->value(), slider->minimum(), slider->maximum());
        if (qobject_cast<QDial*>(slider)) {
            const QRectF circle = QRectF(widget->rect()).adjusted(4, 4, -4, -4);
            const qreal side = std::min(circle.width(), circle.height());
            const QRectF dial(circle.center().x() - side / 2, circle.center().y() - side / 2, side, side);
            shape(1, dial, color(QPalette::Button), 1, qRound(side / 2));
            const qreal angle = (225 - ratio * 270) * 3.14159265358979323846 / 180;
            shape(2, QRectF(dial.center().x() + std::cos(angle) * side * .32 - 3,
                dial.center().y() - std::sin(angle) * side * .32 - 3, 6, 6), color(QPalette::Highlight), 0, 3);
            return;
        }
        QStyleOptionSlider option;
        option.initFrom(slider); option.orientation = slider->orientation(); option.minimum = slider->minimum(); option.maximum = slider->maximum();
        option.sliderPosition = slider->sliderPosition(); option.sliderValue = slider->value(); option.pageStep = slider->pageStep(); option.singleStep = slider->singleStep();
        const bool horizontal = slider->orientation() == Qt::Horizontal;
        const bool scroll = qobject_cast<QScrollBar*>(slider) != nullptr;
        option.upsideDown = slider->invertedAppearance() ^ (horizontal ? widget->layoutDirection() == Qt::RightToLeft : !scroll);
        const auto control = scroll ? QStyle::CC_ScrollBar : QStyle::CC_Slider;
        const auto handle = widget->style()->subControlRect(control, &option, scroll ? QStyle::SC_ScrollBarSlider : QStyle::SC_SliderHandle, widget);
        auto groove = widget->style()->subControlRect(control, &option, scroll ? QStyle::SC_ScrollBarGroove : QStyle::SC_SliderGroove, widget);
        if (!scroll) { if (horizontal) { groove.setTop(widget->height() / 2 - 2); groove.setHeight(4); } else { groove.setLeft(widget->width() / 2 - 2); groove.setWidth(4); } }
        shape(1, groove, color(QPalette::Midlight), 1, 2);
        shape(2, handle, color(QPalette::Highlight), 1, 2);
    }
    void headers(QHeaderView* header) {
        const bool horizontal = header->orientation() == Qt::Horizontal;
        const int length = horizontal ? widget->width() : widget->height();
        // Native headers can use a different surface from the palette's button brush.
        // Sample an empty section once per header, without exposing model text.
        QStyleOptionHeader option;
        option.initFrom(header);
        option.orientation = header->orientation();
        option.state.setFlag(QStyle::State_Horizontal, horizontal);
        option.state |= QStyle::State_Raised;
        option.state &= ~(QStyle::State_MouseOver | QStyle::State_HasFocus);
        auto* style = header->style();
        QImage sample(48, 24, QImage::Format_ARGB32_Premultiplied);
        sample.fill(option.palette.window().color());
        option.rect = sample.rect();
        QPainter sectionPainter(&sample);
        style->drawControl(QStyle::CE_HeaderSection, &option, &sectionPainter, header);
        sectionPainter.end();
        const auto fill = sample.pixelColor(sample.rect().center());
        for (int position = 0; position < length && available();) {
            const int section = header->logicalIndexAt(position);
            if (section < 0) { ++position; continue; }
            const int start = header->sectionViewportPosition(section), size = header->sectionSize(section);
            const QRect rect = horizontal ? QRect(start, 0, size, widget->height()) : QRect(0, start, widget->width(), size);
            shape(section * 2 + 1, rect, fill, 1);
            const auto alignmentData = header->model()->headerData(section, header->orientation(), Qt::TextAlignmentRole);
            const Qt::Alignment alignment = alignmentData.isValid() ? Qt::Alignment(alignmentData.toInt()) : header->defaultAlignment();
            QRect label = rect.adjusted(3, 0, -3, 0);
            if (header->isSortIndicatorShown() && header->sortIndicatorSection() == section) {
                option.rect = rect;
                option.section = section;
                option.sortIndicator = header->sortIndicatorOrder() == Qt::AscendingOrder
                    ? QStyleOptionHeader::SortDown : QStyleOptionHeader::SortUp;
                label = style->subElementRect(QStyle::SE_HeaderLabel, &option, header);
                const QRect arrow = style->subElementRect(QStyle::SE_HeaderArrow, &option, header).intersected(rect);
                if (!arrow.isEmpty() && arrow.width() <= 64 && arrow.height() <= 64) {
                    // Styles differ in both arrow direction and placement. Let the active style draw it.
                    QPixmap glyph(arrow.size());
                    glyph.fill(Qt::transparent);
                    QPainter painter(&glyph);
                    option.rect = glyph.rect();
                    style->drawPrimitive(QStyle::PE_IndicatorHeaderArrow, &option, &painter, header);
                    painter.end();
                    icon(-1, arrow, QIcon(glyph));
                }
            }
            text(section * 2 + 2, label, header->model()->headerData(section, header->orientation(), Qt::DisplayRole).toString(), alignment);
            position = std::max(position + 1, start + size);
        }
    }
    static QStyleOptionViewItem selectedItem(QAbstractItemView* view, QPalette::ColorGroup group) {
        QStyleOptionViewItem item;
        item.initFrom(view);
        item.widget = view;
        item.state.setFlag(QStyle::State_Selected);
        item.state.setFlag(QStyle::State_Enabled, group != QPalette::Disabled);
        item.state.setFlag(QStyle::State_Active, group == QPalette::Active);
        item.state &= ~(QStyle::State_MouseOver | QStyle::State_HasFocus);
        item.palette.setCurrentColorGroup(group);
        item.showDecorationSelected = true;
        return item;
    }
    QColor selectionFills[QPalette::NColorGroups];
    QColor selectionFill(QAbstractItemView* view, QPalette::ColorGroup group) {
        auto& fill = selectionFills[group];
        if (fill.isValid()) return fill;
        // Native styles can overlay a translucent selection on the row and cell.
        // Paint an empty item once per viewport and color group, without model data.
        auto item = selectedItem(view, group);
        QImage sample(48, 24, QImage::Format_ARGB32_Premultiplied);
        sample.fill(item.palette.base().color());
        item.rect = sample.rect();
        QPainter painter(&sample);
        view->style()->drawPrimitive(QStyle::PE_PanelItemViewRow, &item, &painter, view);
        view->style()->drawControl(QStyle::CE_ItemViewItem, &item, &painter, view);
        painter.end();
        fill = sample.pixelColor(sample.rect().center());
        return fill;
    }
    QColor selectionText(QAbstractItemView* view, QPalette::ColorGroup group, const QBrush& foreground) const {
        const auto fallback = view->palette().color(group, QPalette::HighlightedText);
        if (foreground.style() == Qt::NoBrush || !available()) return fallback;
        // Some styles preserve ForegroundRole on selection, others use HighlightedText.
        // Ask the style for its actual pen using a synthetic label, never the cell value.
        auto item = selectedItem(view, group);
        item.palette.setBrush(QPalette::Text, foreground);
        item.features |= QStyleOptionViewItem::HasDisplay;
        item.text = QStringLiteral("M");
        item.rect = QRect(0, 0, 64, 32);
        DelegateReplayPaint paint(widget, item.rect);
        QPainter recorder(&paint);
        recorder.setFont(item.font);
        view->style()->drawControl(QStyle::CE_ItemViewItem, &item, &recorder, view);
        recorder.end();
        for (const auto& run : paint.parts)
            if (!run.text.isEmpty()) return run.color;
        return fallback;
    }
    bool delegateContent(QAbstractItemView* view, const QAbstractItemDelegate* delegate, const QModelIndex& index,
                         const QRect& rect, QPalette::ColorGroup group, bool selected) {
        // Only inspect explicit row/column delegates when both privacy policies allow it.
        if (privacy.text != ReplayTextPrivacy::allow || privacy.image != ReplayImagePrivacy::maskNone ||
            !delegate || delegate == view->itemDelegate() || !qobject_cast<QTableView*>(view) || !available()) return false;
        QStyleOptionViewItem item;
        item.initFrom(view);
        item.widget = view;
        item.rect = rect;
        item.state.setFlag(QStyle::State_Selected, selected);
        item.state.setFlag(QStyle::State_Enabled, group != QPalette::Disabled);
        item.state.setFlag(QStyle::State_Active, group == QPalette::Active);
        item.state.setFlag(QStyle::State_HasFocus, view->hasFocus() && view->currentIndex() == index);
        item.palette.setCurrentColorGroup(group);
        item.textElideMode = view->textElideMode();
        item.showDecorationSelected = true;
        DelegateReplayPaint paint(widget, rect);
        QPainter recorder(&paint);
        recorder.setFont(view->font());
        recorder.setPen(item.palette.text().color());
        delegate->paint(&recorder, item, index);
        recorder.end();
        // Retain the standard cell mapping for a single label or an incomplete capture.
        if (paint.truncated || paint.parts.size() < 2 || paint.parts.size() > options.maxNodeCount - nodes || !available() ||
            std::none_of(paint.parts.cbegin(), paint.parts.cend(), [](const auto& part) { return !part.text.isEmpty(); }))
            return false;
        int slot = 6;
        for (const auto& p : paint.parts) {
            const int id = ids.getModelIndex(view, index, slot++);
            if (p.text.isEmpty()) shape(0, p.bounds, p.color, p.border, 0, id);
            else text(0, p.bounds, p.text, Qt::AlignLeft | Qt::AlignVCenter, false, id, p.color, p.font);
        }
        return true;
    }
    void cell(QAbstractItemView* view, const QModelIndex& index) {
        if (!index.isValid() || !available()) return;
        const QRect rect = view->visualRect(index);
        if (rect.isEmpty() || !rect.intersects(widget->rect()) || view->indexWidget(index) != nullptr) return;
        const bool selected = view->selectionModel() && view->selectionModel()->isSelected(index);
        // QAbstractItemView clears State_Active when focus leaves the view.
        const auto group = !view->isEnabled() || !index.flags().testFlag(Qt::ItemIsEnabled)
            ? QPalette::Disabled : view->hasFocus() && view->isActiveWindow() ? QPalette::Active : QPalette::Inactive;
        const auto background = index.data(Qt::BackgroundRole).value<QBrush>();
        shape(0, rect, selected ? selectionFill(view, group) : background.style() != Qt::NoBrush ? background.color() : color(QPalette::Base),
            qobject_cast<QTableView*>(view) ? 1 : 0, 0, ids.getModelIndex(view, index, 0));
        QRect content = rect.adjusted(3, 0, -3, 0);
        if (auto* tree = qobject_cast<QTreeView*>(view); tree && index.column() == tree->treePosition() && index.model()->hasChildren(index)) {
            symbol(5, QRect(rect.left() - 15, rect.center().y() - 7, 13, 14),
                QString(QChar(tree->isExpanded(index) ? 0x25be : 0x25b8)), ids.getModelIndex(view, index, 5));
        }
        const auto check = index.data(Qt::CheckStateRole);
        if (check.isValid()) {
            const QRect indicator(content.left(), content.center().y() - 6, 13, 13);
            // Allocate every subpart through the identity map, never arithmetic
            // on IDs that could alias another control's node.
            shape(1, indicator, color(check.toInt() ? QPalette::Highlight : QPalette::Base), 1, 2, ids.getModelIndex(view, index, 1));
            if (check.toInt()) symbol(2, indicator, check.toInt() == Qt::PartiallyChecked ? "-" : QString(QChar(0x2713)), ids.getModelIndex(view, index, 2));
            content.setLeft(indicator.right() + 4);
        }
        const auto decoration = index.data(Qt::DecorationRole);
        const QIcon cellIcon = decoration.canConvert<QIcon>() ? decoration.value<QIcon>() : QIcon();
        if (!cellIcon.isNull()) { const QRect r(content.left(), content.center().y() - 8, 16, 16); icon(3, r, cellIcon, ids.getModelIndex(view, index, 3)); content.setLeft(r.right() + 4); }
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
        auto* delegate = view->itemDelegateForIndex(index);
#else
        auto* delegate = view->itemDelegate(index);
#endif
        if (!check.isValid() && cellIcon.isNull() && delegateContent(view, delegate, index, rect, group, selected)) return;
        const auto alignmentData = index.data(Qt::TextAlignmentRole);
        const Qt::Alignment alignment = alignmentData.isValid() ? Qt::Alignment(alignmentData.toInt()) : Qt::AlignLeft | Qt::AlignVCenter;
        QString value;
        if (const auto* styled = qobject_cast<QStyledItemDelegate*>(delegate)) value = styled->displayText(index.data(), view->locale());
        else value = index.data().toString();
        const bool input = index.flags().testFlag(Qt::ItemIsEditable);
        const QFont font = index.data(Qt::FontRole).value<QFont>().resolve(widget->font());
        value = QFontMetrics(font).elidedText(value, view->textElideMode(), std::max(0, content.width()));
        const auto foreground = index.data(Qt::ForegroundRole).value<QBrush>();
        text(4, content, value, alignment, input, ids.getModelIndex(view, index, 4), selected ? selectionText(view, group, foreground)
            : foreground.style() != Qt::NoBrush ? foreground.color() : color(QPalette::Text), font);
    }
    void items(QAbstractItemView* view) {
        if (!view->model()) return;
        if (auto* table = qobject_cast<QTableView*>(view)) {
            QSet<QPersistentModelIndex> seen;
            for (int y = 0; y < widget->height() && available();) {
                const int row = table->rowAt(y);
                if (row < 0) { ++y; continue; }
                for (int x = 0; x < widget->width() && available();) {
                    const int column = table->columnAt(x);
                    if (column < 0) { ++x; continue; }
                    const auto index = table->indexAt(QPoint(x, y));
                    if (!seen.contains(index)) { seen.insert(index); cell(table, index); }
                    x = std::max(x + 1, table->columnViewportPosition(column) + table->columnWidth(column));
                }
                y = std::max(y + 1, table->rowViewportPosition(row) + table->rowHeight(row));
            }
        } else if (auto* tree = qobject_cast<QTreeView*>(view)) {
            QModelIndex row;
            for (int y = 0; y < std::min(widget->height(), 32) && !row.isValid(); ++y) row = tree->indexAt(QPoint(widget->width() / 2, y));
            while (row.isValid() && available()) {
                bool visible = false;
                for (int x = 0; x < widget->width() && available();) {
                    const int column = tree->header()->logicalIndexAt(x);
                    if (column < 0) { ++x; continue; }
                    const auto index = row.sibling(row.row(), column);
                    if (tree->visualRect(index).top() >= widget->height()) return;
                    cell(tree, index); visible = true;
                    x = std::max(x + 1, tree->header()->sectionViewportPosition(column) + tree->header()->sectionSize(column));
                }
                if (!visible) break;
                row = tree->indexBelow(row.sibling(row.row(), 0));
            }
        } else {
            // Probe only viewport pixels, not model rowCount(): virtual models
            // may contain millions of rows or fetch more data on traversal.
            QSet<QPersistentModelIndex> seen;
            int probes = 0;
            for (int y = 0; y < widget->height() && available() && probes < 32000;) {
                int nextY = widget->height(); bool foundRow = false;
                for (int x = 0; x < widget->width() && available() && probes++ < 32000;) {
                    const auto index = view->indexAt(QPoint(x, y));
                    if (!index.isValid()) { ++x; continue; }
                    const QRect rect = view->visualRect(index);
                    if (!seen.contains(index)) { seen.insert(index); cell(view, index); }
                    foundRow = true; nextY = std::min(nextY, rect.bottom() + 1);
                    x = std::max(x + 1, rect.right() + 1);
                }
                y = foundRow ? std::max(y + 1, nextY) : y + 1;
            }
        }
    }
};

} // namespace guance::qt::detail
