#pragma once

#include "guance_qt.hpp"

#include <QJsonArray>
#include <QElapsedTimer>
#include <QRectF>
#include <QJsonObject>
#include <QPointF>
#include <QPointer>
#include <QSizeF>

class QWidget;
class QQuickWindow;

namespace guance::qt::detail {
class ReplayNodeIds;
class ReplayCapture;
struct ReplayPrivacyResolver {
    static ReplayPrivacy resolve(const QObject* object, ReplayPrivacy inherited);
};
void appendEmbeddedQuickWindow(QQuickWindow* window, const QRectF& bounds, const QRectF& clip,
    const ReplayPrivacy& inherited, const ReplayOptions& options, ReplayNodeIds& ids,
    int depth, int& nodes, QElapsedTimer& elapsed, ReplayCapture& capture);
ReplayCapture captureWidgetsScene(QWidget* window, const ReplayOptions& options, ReplayNodeIds& ids);
ReplayCapture captureQmlScene(QQuickWindow* window, const ReplayOptions& options, ReplayNodeIds& ids);

// GUI thread only. The existing change timer consumes the retry, so an
// intervening normal snapshot can satisfy it without queuing another task.
class ReplaySceneGuard {
public:
    bool takeRetry();
    void submit(const QString& source, QObject* window, unsigned int epoch, ReplayCapture capture);

private:
    QPointer<QObject> timeoutWindow;
    uint64_t generation = 0;
    uint64_t revision = 0;
    unsigned int identityEpoch = 0;
    bool pending = false;
};

// Private capture seams used by the monitors and native integration tests.
GUANCE_WINDOWS_QT_EXPORT QJsonArray collectWidgetsReplayScene(
    QWidget* window, const ReplayOptions& options, ReplayNodeIds& ids, bool* truncated = nullptr);
GUANCE_WINDOWS_QT_EXPORT QJsonArray collectQmlReplayScene(
    QQuickWindow* window, const ReplayOptions& options, ReplayNodeIds& ids, bool* truncated = nullptr);

// Shared through QObject properties so Widgets does not depend on WebEngine.
inline constexpr const char* replayWebViewSlotProperty = "_guance_qt_replay_webview_slot";

QByteArray replaySnapshotRecord(const QJsonArray& wireframes, qint64 timestampMs);
void submitReplaySnapshot(
    const QString& source,
    const QJsonArray& wireframes,
    qint64 timestampMs,
    const QString& viewId = {},
    QObject* window = nullptr);
void submitReplayScene(const QString& source, ReplayCapture capture, qint64 timestamp, QObject* window);
void clearReplayScene(const QString& source);
QByteArray replayIncrementalRecord(
    const QString& eventType,
    const QString& target,
    const QPointF& position,
    qint64 timestampMs,
    const QSizeF& size = {});
QString maskedText(const QString& text);
void activateAutomaticView(QObject* window, const QString& name, bool trackView);
void deactivateAutomaticView(QObject* window);
GUANCE_WINDOWS_QT_EXPORT bool isAutomaticViewWindow(const QObject* window);
bool isPopupWindow(const QWidget* window);
QWidget* viewWindowFor(QWidget* widget);
bool ownsCurrentWebViewHost(QWidget* widget);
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
