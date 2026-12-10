#pragma once

#include "guance_qt_export.h"
#include "guance_sdk.h"

#include <QByteArray>
#include <QMap>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QVariantMap>

#include <cstdint>
#include <memory>

namespace guance::qt {

/** Configuration for an SDK instance owned by the Qt adapter. */
struct Config {
    QString datawayUrl;
    QString datakitUrl;
    QString clientToken;
    QString rumAppId;
    QString serviceName = QStringLiteral("df_rum_windows_qt");
    QString env = QStringLiteral("prod");
    QString version = QStringLiteral("1.0.0");
    float sessionSamplingRate = 100.0f; ///< Session sampling percentage (0-100).
    float sessionOnErrorSamplingRate = 0.0f;
    bool sessionReplayEnabled = false;
    float sessionReplaySamplingRate = 100.0f;
    float sessionReplayOnErrorSamplingRate = 0.0f;
    bool debug = false;
    QString cachePath;
    qint64 maxCacheBytes = 128LL * 1024 * 1024;
    int maxCacheFiles = 1024;
    qint64 maxCacheAgeSeconds = 7LL * 24 * 60 * 60;
    int maxBatchItems = 50;
    qint64 maxBatchBytes = 512LL * 1024;
    qint64 maxUploadBytesPerSecond = 256LL * 1024;
    qint64 uploadBurstBytes = 2LL * 1024 * 1024;
    double maxUploadRequestsPerSecond = 2.0;
    int maxUploadBatchesPerCycle = 4;
    int httpTimeoutMs = 10'000;
    QString proxyUrl;
    int replaySegmentRecordLimit = 500;
    qint64 replaySegmentBytesLimit = 1024 * 1024;
    bool compressIntakeRequests = true;
    int flushIntervalMs = 15'000;
    bool enableAppLaunchTracking = true;
};

enum class TraceType {
    ddtrace,
    zipkinMultiHeader,
    zipkinSingleHeader,
    traceparent,
    skywalking,
    jaeger
};

struct TraceOptions {
    bool enabled = false;
    bool linkRumData = true;
    float samplingRate = 100.0f; ///< Sampling percentage (0-100).
    TraceType type = TraceType::traceparent;
    QString serviceName;
    QStringList allowedUrlPrefixes;
    QStringList deniedUrlPrefixes;
};

struct TraceContext {
    bool sampled = false;
    bool linkRumData = false;
    QString traceId;
    QString spanId;
    QMap<QString, QString> headers;
};

struct ResourceCollectionOptions {
    bool enabled = true;
    bool captureUrlQuery = true;
    bool redactAllUrlQueryValues = false;
    QString redactedValue = QStringLiteral("<redacted>");
    QStringList redactedQueryParameterNames;
    bool captureHttpHeaders = true;
    QStringList redactedHeaderNames;
    QStringList allowedUrlPrefixes;
    QStringList deniedUrlPrefixes;
};

struct LogOptions {
    bool enabled = true;
    bool linkRumData = true;
    float samplingRate = 100.0f; ///< Sampling percentage (0-100).
    quint32 levelFilterMask = 0;
    bool discardOldest = false;
    QVariantMap globalContext;
};

enum class ReplayTextPrivacy {
    allow,
    maskSensitiveInputs,
    maskAllInputs,
    maskAll
};

enum class ReplayTouchPrivacy { show, hide };
enum class ReplayImagePrivacy { maskAll, maskLargeOnly, maskNone };

struct ReplayPrivacy {
    ReplayTextPrivacy text = ReplayTextPrivacy::maskAll;
    ReplayTouchPrivacy touch = ReplayTouchPrivacy::show;
    ReplayImagePrivacy image = ReplayImagePrivacy::maskAll;
    bool hidden = false;
};

struct ReplayOptions {
    ReplayPrivacy privacy;
    int snapshotIntervalMs = 10'000;
    int maxNodeCount = 2'000;
    int maxTreeDepth = 64;
    int maxTextLength = 256;
    int maxAttributeValueLength = 512;
    int maxImageBytes = 512 * 1024;
    int maxImageDimension = 1024;
    double largeImagePrivacyThreshold = 100.0;
};

struct AutomaticInstrumentationOptions {
    bool enableWidgets = true;
    bool enableQml = true;
    bool enableNetwork = true;
    bool enableWebEngine = true;
    bool enableQtFatalMessages = true;
    bool enableUiThreadBlock = true;
    bool enableNativeCrashReporting = true;
    int uiProbeIntervalMs = 250;
    int longTaskThresholdMs = 500;
    int longTaskCooldownMs = 5'000;
    ReplayOptions replay;
    // Set false when the application owns View lifetimes through startView/stopView.
    bool enableAutomaticViews = true;
};

class Sdk;
namespace detail { struct ReplayPrivacyResolver; }

/** Move-only lifetime for a manually completed Action. */
class GUANCE_WINDOWS_QT_EXPORT ActionScope final {
public:
    ActionScope() = default;
    ~ActionScope();
    ActionScope(ActionScope&& other) noexcept;
    ActionScope& operator=(ActionScope&& other) noexcept;
    ActionScope(const ActionScope&) = delete;
    ActionScope& operator=(const ActionScope&) = delete;

    bool active() const noexcept;
    QString id() const;
    void complete();

private:
    friend class Sdk;
    explicit ActionScope(QString id);
    QString id_;
};

/** Move-only lifetime for one manual RUM Resource. */
class GUANCE_WINDOWS_QT_EXPORT ResourceScope final {
public:
    ResourceScope() = default;
    ~ResourceScope();
    ResourceScope(ResourceScope&& other) noexcept;
    ResourceScope& operator=(ResourceScope&& other) noexcept;
    ResourceScope(const ResourceScope&) = delete;
    ResourceScope& operator=(const ResourceScope&) = delete;

    bool active() const noexcept;
    QString id() const;
    void complete(
        int statusCode,
        qint64 responseSize = -1,
        qint64 requestSize = -1,
        const QString& resourceType = QStringLiteral("native"),
        const QString& traceId = {},
        const QString& spanId = {},
        const QString& httpProtocol = {});
    void fail();

private:
    friend class Sdk;
    explicit ResourceScope(QString id);
    QString id_;
};

/** Process-wide Qt adapter bound to exactly one Native SDK Handle. */
class GUANCE_WINDOWS_QT_EXPORT Sdk final : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool active READ isActive NOTIFY activeChanged)
    Q_PROPERTY(bool ownsNativeHandle READ ownsNativeHandle NOTIFY activeChanged)

public:
    static Sdk& instance();
    ~Sdk() override;

    bool initialize(const Config& config, QString* errorMessage = nullptr);
    bool attach(guance_sdk_handle handle, QString* errorMessage = nullptr);
    void detach();
    void shutdown();
    void flush();

    bool isActive() const noexcept;
    bool ownsNativeHandle() const noexcept;
    guance_sdk_handle nativeHandle() const noexcept;
    QString version() const;
    QVariantMap diagnostics() const;

    bool enableAutomaticInstrumentation(
        const AutomaticInstrumentationOptions& options = {},
        QString* errorMessage = nullptr);
    void disableAutomaticInstrumentation();
    bool automaticInstrumentationEnabled() const noexcept;
    AutomaticInstrumentationOptions automaticInstrumentationOptions() const;

    bool configureResourceCollection(const ResourceCollectionOptions& options);
    bool configureTrace(const TraceOptions& options);
    TraceContext createTraceContext(const QString& url, const QString& method) const;
    bool configureLogging(const LogOptions& options);
    bool addLog(const QString& content, const QString& status, const QVariantMap& properties = {});
    QVariantMap logDiagnostics() const;

    void setUser(const QString& id, const QString& name = {}, const QString& email = {});
    void clearUser();
    void addGlobalContext(const QString& key, const QVariant& value);
    void addRumContext(const QString& key, const QVariant& value);
    void startView(const QString& name);
    void stopView();
    void addAction(const QString& name, const QString& type, qint64 durationMilliseconds);
    QString beginAction(const QString& name, const QString& type, bool waitForCompletion = false);
    ActionScope startAction(const QString& name, const QString& type, bool waitForCompletion = false);
    void stopAction(const QString& actionId);
    QString beginResource(const QString& url, const QString& method, bool automatic = false);
    ResourceScope startResource(const QString& url, const QString& method, bool automatic = false);
    void stopResource(
        const QString& resourceId,
        int statusCode,
        qint64 responseSize = -1,
        qint64 requestSize = -1,
        const QString& resourceType = QStringLiteral("http"),
        const QString& traceId = {},
        const QString& spanId = {},
        const QString& httpProtocol = {},
        const QByteArray& requestHeaders = {},
        const QByteArray& responseHeaders = {});
    void addError(
        const QString& stack,
        const QString& message,
        const QString& errorType,
        const QString& source = QStringLiteral("qt"));
    void addLongTask(qint64 durationMilliseconds, const QString& stack = {});
    void startSessionReplay();
    void stopSessionReplay();

    void setReplayTextPrivacy(QObject* object, ReplayTextPrivacy privacy);
    void setReplayTouchPrivacy(QObject* object, ReplayTouchPrivacy privacy);
    void setReplayImagePrivacy(QObject* object, ReplayImagePrivacy privacy);
    void setReplayHidden(QObject* object, bool hidden = true);
    void clearReplayPrivacy(QObject* object);
    ReplayPrivacy resolvedReplayPrivacy(const QObject* object) const;
    bool writeFrameworkReplayRecord(
        const QString& source,
        const QByteArray& recordJson,
        qint64 timestampMs,
        bool fullSnapshot,
        const QString& coalesceKey = {},
        const QString& viewId = {});

signals:
    void activeChanged();
    void automaticInstrumentationChanged(
        bool enabled,
        const guance::qt::AutomaticInstrumentationOptions& options);
    void diagnosticMessage(const QString& category, const QString& message);

private:
    Sdk();
    friend struct detail::ReplayPrivacyResolver;
    class Private;
    std::unique_ptr<Private> d_;
};

} // namespace guance::qt

Q_DECLARE_METATYPE(guance::qt::AutomaticInstrumentationOptions)
Q_DECLARE_METATYPE(guance::qt::ReplayPrivacy)
