#pragma once

#include <QBuffer>
#include <QHash>
#include <QImage>
#include <QJsonArray>
#include <QJsonObject>
#include <utility>

namespace guance::qt::detail {

inline constexpr qint64 replayCaptureBudgetMs = 50;

// Only value types cross the GUI/serializer boundary. Every frame starts with
// its privacy-safe fallback, which also covers size limits and codec failures.
class ReplayCapture {
public:
    explicit ReplayCapture(int maxImageBytes = 0) : maxImageBytes_(maxImageBytes) {}

    QJsonArray frames;

    // Time exhaustion is transient. A configured node cap is deterministic:
    // keep its bounded scene and do not schedule another walk for it.
    enum class Limit { none, time, nodes };
    Limit limit = Limit::none;

    void endTraversal(qint64 elapsedMs, int nodes, int maxNodes) {
        if (elapsedMs > replayCaptureBudgetMs) limit = Limit::time;
        else if (nodes >= maxNodes) limit = Limit::nodes;
    }

    // Bound uncompressed pixel storage separately from encoded payload limits.
    // A 1024 x 1024 ARGB image takes 4 MiB regardless of PNG compression.
    static constexpr qint64 maxPixelBytes = 8 * 1024 * 1024;

    void addImage(int id, QImage pixels, QJsonObject placement = {}, bool gradient = false) {
        if (maxImageBytes_ <= 0 || pixels.isNull() ||
            pixels.sizeInBytes() > maxPixelBytes - pixelBytes_) return;
        pixelBytes_ += pixels.sizeInBytes();
        images_.insert(id, {std::move(pixels), std::move(placement), gradient});
    }

    // Complete in frame order, after traversal. Embedded Quick scenes can move
    // frames before submission, so resolve pixels by stable node ID.
    QJsonArray finish(bool* truncated = nullptr) && {
        if (truncated) *truncated = limit != Limit::none;
        for (int i = 0; i < frames.size() && !images_.isEmpty(); ++i) {
            auto frame = frames.at(i).toObject();
            auto it = images_.find(frame.value("id").toInt());
            if (it == images_.end()) continue;
            auto image = std::move(it.value());
            images_.erase(it);
            QByteArray png;
            QBuffer buffer(&png);
            if (!buffer.open(QIODevice::WriteOnly) || !image.pixels.save(&buffer, "PNG") ||
                png.isEmpty() || png.size() > maxImageBytes_) continue;
            for (auto p = image.placement.constBegin(); p != image.placement.constEnd(); ++p)
                frame.insert(p.key(), p.value());
            if (image.gradient) {
                auto style = frame.value("shapeStyle").toObject();
                style.insert("backgroundColor", "#00000000");
                frame.insert("shapeStyle", style);
            }
            frame.remove("label");
            frame.insert("type", "image");
            frame.insert("mimeType", "png");
            frame.insert("base64", QString::fromLatin1(png.toBase64()));
            frame.insert("isEmpty", false);
            frames.replace(i, frame);
        }
        return std::move(frames);
    }

private:
    struct Image {
        QImage pixels;
        QJsonObject placement;
        bool gradient;
    };
    QHash<int, Image> images_;
    int maxImageBytes_;
    qint64 pixelBytes_ = 0;
};

} // namespace guance::qt::detail
