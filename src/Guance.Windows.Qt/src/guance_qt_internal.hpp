#pragma once

#include "guance_qt.hpp"

#include <QJsonArray>
#include <QJsonObject>
#include <QPointF>
#include <QSizeF>

namespace guance::qt::detail {

// Shared through QObject properties so Widgets does not depend on WebEngine.
inline constexpr const char* replayWebViewSlotProperty = "_guance_qt_replay_webview_slot";

QByteArray replaySnapshotRecord(const QJsonArray& wireframes, qint64 timestampMs);
void submitReplaySnapshot(
    const QString& source,
    const QJsonArray& wireframes,
    qint64 timestampMs,
    const QString& viewId = {},
    QObject* window = nullptr);
QByteArray replayIncrementalRecord(
    const QString& eventType,
    const QString& target,
    const QPointF& position,
    qint64 timestampMs,
    const QSizeF& size = {});
QString maskedText(const QString& text);
void activateAutomaticView(QObject* window, const QString& name);
void deactivateAutomaticView(QObject* window);
bool isAutomaticViewWindow(const QObject* window);
void syncNativeReplayPrivacy(QObject* object);

#if defined(GUANCE_WINDOWS_QT_HAS_WIDGETS)
void setWidgetsInstrumentationEnabled(bool enabled, const AutomaticInstrumentationOptions& options);
void captureWidgetsReplaySnapshot();
#endif
#if defined(GUANCE_WINDOWS_QT_HAS_QML)
void setQmlInstrumentationEnabled(bool enabled, const AutomaticInstrumentationOptions& options);
void captureQmlReplaySnapshot();
#endif
#if defined(GUANCE_WINDOWS_QT_HAS_NETWORK)
void setNetworkInstrumentationEnabled(bool enabled, const AutomaticInstrumentationOptions& options);
#endif
#if defined(GUANCE_WINDOWS_QT_HAS_WEBENGINE)
void setWebEngineInstrumentationEnabled(bool enabled, const AutomaticInstrumentationOptions& options);
#endif

} // namespace guance::qt::detail
