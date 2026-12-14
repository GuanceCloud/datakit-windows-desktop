#pragma once

#include <QPaintEngine>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>
#include <QVector>
#include <QWidget>

namespace guance::qt::detail {

// Capture the visible runs of an item delegate. A cell can draw more than its
// DisplayRole, including formatted text, colored tags and native button faces.
class DelegateReplayPaint final : public QPaintDevice, private QPaintEngine {
public:
    struct Part {
        QRect bounds;
        QColor color;
        QString text;
        QFont font;
        bool border = false;
    };

    DelegateReplayPaint(const QWidget* viewport, const QRect& cell)
        : QPaintEngine(AllFeatures), viewport(viewport), cell(cell) {}

    QPaintEngine* paintEngine() const override { return const_cast<DelegateReplayPaint*>(this); }
    QVector<Part> parts;
    bool truncated = false;

private:
    const QWidget* viewport;
    QRect cell;
    int metric(PaintDeviceMetric key) const override {
        switch (key) {
        case PdmWidth: return viewport->width();
        case PdmHeight: return viewport->height();
        case PdmDpiX: return viewport->logicalDpiX();
        case PdmDpiY: return viewport->logicalDpiY();
        case PdmDepth: return 32;
        case PdmDevicePixelRatio: return 1;
        case PdmDevicePixelRatioScaled: return int(devicePixelRatioFScale());
        default: return 0;
        }
    }
    Type type() const override { return User; }
    bool begin(QPaintDevice* target) override { setPaintDevice(target); return true; }
    bool end() override { return true; }
    void updateState(const QPaintEngineState&) override {}

    QRect visible(QRectF rect) {
        const auto* p = painter();
        if (p->opacity() <= 0) return {};
        if (p->hasClipping()) rect = rect.intersected(p->clipBoundingRect());
        if (rect.isEmpty()) return {};
        if (parts.size() >= 24) { truncated = true; return {}; }
        // Text origins can be at half pixels. Use the enclosing pixel bounds
        // consistently with the other widget and cell frames.
        return p->combinedTransform().mapRect(rect).toAlignedRect().intersected(cell);
    }
    void drawTextItem(const QPointF& origin, const QTextItem& item) override {
        const auto bounds = visible({origin.x(), origin.y() - item.ascent(), item.width(), item.ascent() + item.descent()});
        if (bounds.isEmpty() || item.text().trimmed().isEmpty() || !painter()->pen().color().alpha()) return;
        parts.append({bounds, painter()->pen().color(), item.text(), item.font()});
    }
    void fill(const QRectF& rect) {
        const auto bounds = visible(rect);
        const auto brush = painter()->brush();
        if (bounds.isEmpty() || bounds == cell || brush.style() == Qt::NoBrush || !brush.color().alpha()) return;
        parts.append({bounds, brush.color(), {}, {}, painter()->pen().style() != Qt::NoPen});
    }
    void drawRects(const QRect* rects, int count) override {
        for (int i = 0; i < count; ++i) fill(rects[i]);
    }
    void drawRects(const QRectF* rects, int count) override {
        for (int i = 0; i < count; ++i) fill(rects[i]);
    }
    void drawPath(const QPainterPath& path) override { fill(path.boundingRect()); }
    // Never let the base engine emulate unsupported primitives through the painter.
    void drawLines(const QLineF*, int) override {}
    void drawLines(const QLine*, int) override {}
    void drawPoints(const QPointF*, int) override {}
    void drawPoints(const QPoint*, int) override {}
    void drawPolygon(const QPointF*, int, PolygonDrawMode) override {}
    void drawPolygon(const QPoint*, int, PolygonDrawMode) override {}
    void drawEllipse(const QRectF&) override {}
    void drawEllipse(const QRect&) override {}
    void drawTiledPixmap(const QRectF&, const QPixmap&, const QPointF&) override {}
    // Approximate native button faces without storing bitmap content in a text run.
    void drawImage(const QRectF& rect, const QImage& image, const QRectF& source, Qt::ImageConversionFlags) override {
        const auto bounds = visible(rect);
        const auto center = source.center().toPoint();
        if (bounds.isEmpty() || bounds == cell || !image.rect().contains(center)) return;
        parts.append({bounds, image.pixelColor(center), {}, {}, true});
    }
    void drawPixmap(const QRectF& rect, const QPixmap& pixmap, const QRectF& source) override {
        const auto bounds = visible(rect);
        if (bounds.isEmpty() || bounds == cell) return;
        const auto center = source.center().toPoint();
        if (!pixmap.rect().contains(center)) return;
        const auto pixel = pixmap.copy(QRect(center, QSize(1, 1))).toImage();
        if (!pixel.isNull()) parts.append({bounds, pixel.pixelColor(0, 0), {}, {}, true});
    }
};

} // namespace guance::qt::detail
