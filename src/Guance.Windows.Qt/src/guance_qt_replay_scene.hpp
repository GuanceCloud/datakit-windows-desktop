#pragma once

#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPointer>
#include <QPersistentModelIndex>
#include <QRectF>
#include <QSet>
#include <QVector>
#include <QtMath>
#include <algorithm>
#include <cmath>

namespace guance::qt::detail {

// IDs belong to object lifetimes, not traversal positions. Synthetic parts of a
// control (for example tabs) have their own slot within that object.
class ReplayNodeIds {
public:
    ReplayNodeIds() = default;
    explicit ReplayNodeIds(int firstId) : nextId(firstId) {}
    unsigned int epoch() const { return currentEpoch; }
    int get(QObject* object, int slot = 0) {
        auto& entry = entries[object];
        if (entry.object.isNull()) {
            entry.object = object;
            entry.parts.clear();
            entry.modelParts.clear();
        }
        auto found = entry.parts.find(slot);
        if (found != entry.parts.end()) return found.value();
        const int id = nextId++;
        entry.parts.insert(slot, id);
        return id;
    }
    int getModelIndex(QObject* view, const QModelIndex& index, int part = 0) {
        // Persistent indexes follow insertions, moves and layout changes. Row
        // numbers alone can incorrectly associate an update with another cell.
        get(view);
        auto& parts = entries[view].modelParts[QPersistentModelIndex(index)];
        auto found = parts.find(part);
        if (found != parts.end()) return found.value();
        const int id = nextId++;
        parts.insert(part, id);
        return id;
    }
    void prune() {
        // Reserve the WebView namespace starting at 1,000,000. Rollover only
        // happens between bounded captures, and requires a new full baseline.
        if (nextId >= 900'000) {
            entries.clear();
            nextId = 1;
            ++currentEpoch;
        }
        for (auto it = entries.begin(); it != entries.end();) {
            if (it.value().object.isNull()) { it = entries.erase(it); continue; }
            auto& modelParts = it.value().modelParts;
            // QModelIndex row/column hashes can change when the model moves
            // records. Rehash valid persistent keys before the next lookup.
            decltype(Entry::modelParts) liveParts;
            for (auto cell = modelParts.cbegin(); cell != modelParts.cend(); ++cell)
                if (cell.key().isValid()) liveParts.insert(cell.key(), cell.value());
            modelParts.swap(liveParts);
            // Bound identity storage even when a virtualized view scrolls
            // through millions of records. A new epoch forces a full baseline.
            if (modelParts.size() > 4096) { modelParts.clear(); ++currentEpoch; }
            ++it;
        }
    }
private:
    struct Entry {
        QPointer<QObject> object;
        QHash<int, int> parts;
        QHash<QPersistentModelIndex, QHash<int, int>> modelParts;
    };
    QHash<QObject*, Entry> entries;
    int nextId = 1;
    unsigned int currentEpoch = 0;
};

inline void setReplayClip(QJsonObject& frame, const QRectF& bounds, const QRectF& viewport) {
    const QRectF visible = bounds.intersected(viewport);
    QJsonObject clip;
    const auto inset = [](qreal value, qreal size) {
        return std::clamp(qCeil(value), 0, std::max(0, qCeil(size)));
    };
    if (visible.isEmpty()) {
        clip.insert(QStringLiteral("top"), std::max(0, qCeil(bounds.height())));
        clip.insert(QStringLiteral("left"), std::max(0, qCeil(bounds.width())));
    } else {
        clip.insert(QStringLiteral("top"), inset(visible.top() - bounds.top(), bounds.height()));
        clip.insert(QStringLiteral("left"), inset(visible.left() - bounds.left(), bounds.width()));
        clip.insert(QStringLiteral("bottom"), inset(bounds.bottom() - visible.bottom(), bounds.height()));
        clip.insert(QStringLiteral("right"), inset(bounds.right() - visible.right(), bounds.width()));
    }
    // Always overwrite clip: the player merges updates into the old wireframe.
    frame.insert(QStringLiteral("clip"), clip);
}

inline QByteArray fullReplayScene(const QJsonArray& frames, qint64 timestamp) {
    return QJsonDocument(QJsonObject{
        {QStringLiteral("type"), 10},
        {QStringLiteral("timestamp"), static_cast<double>(timestamp)},
        {QStringLiteral("data"), QJsonObject{{QStringLiteral("wireframes"), frames}}}
    }).toJson(QJsonDocument::Compact);
}

inline QJsonArray boundReplayScene(QJsonArray frames) {
    // Leave room for Mutation envelopes and removal IDs below the 1 MiB limit.
    constexpr int limit = 900 * 1024;
    if (fullReplayScene(frames, 0).size() <= limit) return frames;
    for (int i = 0; i < frames.size(); ++i) {
        auto frame = frames.at(i).toObject();
        if (frame.value(QStringLiteral("type")) != QStringLiteral("image")) continue;
        frame.remove(QStringLiteral("base64"));
        frame.remove(QStringLiteral("mimeType"));
        frame.remove(QStringLiteral("isEmpty"));
        frame.insert(QStringLiteral("type"), QStringLiteral("placeholder"));
        frame.insert(QStringLiteral("label"), QStringLiteral("Image"));
        frames.replace(i, frame);
    }
    if (fullReplayScene(frames, 0).size() <= limit) return frames;
    int low = 0, high = frames.size();
    QJsonArray best;
    while (low <= high) {
        const int middle = low + (high - low) / 2;
        QJsonArray candidate;
        for (int i = 0; i < middle; ++i) candidate.append(frames.at(i));
        if (fullReplayScene(candidate, 0).size() <= limit) {
            best = candidate;
            low = middle + 1;
        } else high = middle - 1;
    }
    return best;
}

inline QByteArray replaySceneChange(
    const QJsonArray& previous, const QJsonArray& current, qint64 timestamp, bool& full) {
    full = previous.isEmpty();
    QHash<int, QJsonObject> old;
    QSet<int> currentIds;
    QVector<int> survivingOld, survivingNew;
    for (const auto value : previous) {
        const auto frame = value.toObject();
        old.insert(frame.value(QStringLiteral("id")).toInt(), frame);
    }
    bool sawNew = false;
    for (const auto value : current) {
        const int id = value.toObject().value(QStringLiteral("id")).toInt();
        currentIds.insert(id);
        if (old.contains(id)) {
            survivingNew.append(id);
            // The existing player assigns newly added nodes the highest z.
            // Insertion below an existing node therefore needs a new baseline.
            if (sawNew) full = true;
        } else sawNew = true;
    }
    for (const auto value : previous) {
        const int id = value.toObject().value(QStringLiteral("id")).toInt();
        if (currentIds.contains(id)) survivingOld.append(id);
    }
    if (survivingOld != survivingNew) full = true;
    if (full) return fullReplayScene(current, timestamp);
    QJsonArray adds, updates, removes;
    int previousId = 0;
    for (const auto value : current) {
        const auto frame = value.toObject();
        const int id = frame.value(QStringLiteral("id")).toInt();
        if (!old.contains(id)) {
            QJsonObject add{{QStringLiteral("wireframe"), frame}};
            if (previousId != 0) add.insert(QStringLiteral("previousId"), previousId);
            adds.append(add);
        } else if (old.value(id) != frame) updates.append(frame);
        previousId = id;
    }
    for (auto it = old.cbegin(); it != old.cend(); ++it) {
        if (!currentIds.contains(it.key())) removes.append(QJsonObject{{QStringLiteral("id"), it.key()}});
    }
    if (adds.isEmpty() && updates.isEmpty() && removes.isEmpty()) return {};
    return QJsonDocument(QJsonObject{
        {QStringLiteral("type"), 11},
        {QStringLiteral("timestamp"), static_cast<double>(timestamp)},
        {QStringLiteral("data"), QJsonObject{
            {QStringLiteral("source"), 0}, {QStringLiteral("adds"), adds},
            {QStringLiteral("updates"), updates}, {QStringLiteral("removes"), removes}}}
    }).toJson(QJsonDocument::Compact);
}

} // namespace guance::qt::detail
