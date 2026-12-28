#include "guance_qt.hpp"
#include "guance_qt_internal.hpp"
#include "guance_qt_replay_scene.hpp"

#include <QCoreApplication>
#include <QDateTime>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMutex>
#include <QMutexLocker>
#include <QPointer>
#include <QRunnable>
#include <QThread>
#include <QThreadPool>
#include <QTimer>
#include <QUrl>

#if defined(GUANCE_WINDOWS_QT_HAS_WIDGETS) || defined(GUANCE_WINDOWS_QT_HAS_QML)
#include <QWindow>
#include "guance_qt_replay_capture.hpp"
#endif
#if defined(GUANCE_WINDOWS_QT_HAS_WIDGETS) || defined(GUANCE_WINDOWS_QT_HAS_WEBENGINE)
#include <QWidget>
#endif
#if defined(GUANCE_WINDOWS_QT_HAS_QML)
#include <QQuickItem>
#endif

#include <algorithm>
#include <atomic>
#include <functional>
#include <limits>
#include <memory>
#include <type_traits>
#include <utility>
#include <vector>

namespace guance::qt {
namespace {

std::atomic<uint64_t> replayViewGeneration{0};
std::atomic<uint64_t> replaySceneRevision{0};

void writeReplayViewFocus(bool focused) {
    const qint64 timestamp = QDateTime::currentMSecsSinceEpoch();
    const QByteArray record = QJsonDocument(QJsonObject{
        {QStringLiteral("type"), 6},
        {QStringLiteral("timestamp"), static_cast<double>(timestamp)},
        {QStringLiteral("data"), QJsonObject{{QStringLiteral("has_focus"), focused}}}
    }).toJson(QJsonDocument::Compact);
    Sdk::instance().writeFrameworkReplayRecord(QStringLiteral("qt_window"), record, timestamp, false);
}

QString variantToString(const QVariant& value) {
    if (!value.isValid() || value.isNull()) {
        return {};
    }
    if (value.canConvert<QString>()) {
        return value.toString();
    }
    return QString::fromUtf8(QJsonDocument::fromVariant(value).toJson(QJsonDocument::Compact));
}

bool prefixMatch(
    const QString& url,
    const QStringList& allowed,
    const QStringList& denied) {
    for (const QString& prefix : denied) {
        if (!prefix.isEmpty() && url.startsWith(prefix, Qt::CaseInsensitive)) {
            return false;
        }
    }
    if (allowed.isEmpty()) {
        return false;
    }
    for (const QString& prefix : allowed) {
        if (!prefix.isEmpty() && url.startsWith(prefix, Qt::CaseInsensitive)) {
            return true;
        }
    }
    return false;
}

guance_trace_type traceTypeToNative(TraceType type) {
    switch (type) {
    case TraceType::ddtrace: return GUANCE_TRACE_DDTRACE;
    case TraceType::zipkinMultiHeader: return GUANCE_TRACE_ZIPKIN_MULTI_HEADER;
    case TraceType::zipkinSingleHeader: return GUANCE_TRACE_ZIPKIN_SINGLE_HEADER;
    case TraceType::skywalking: return GUANCE_TRACE_SKYWALKING;
    case TraceType::jaeger: return GUANCE_TRACE_JAEGER;
    case TraceType::traceparent:
    default: return GUANCE_TRACE_TRACEPARENT;
    }
}

std::atomic<Sdk*> fatalSdk{nullptr};
QtMessageHandler previousMessageHandler = nullptr;

qint64 millisecondsToNanoseconds(qint64 milliseconds) {
    constexpr qint64 multiplier = 1'000'000;
    return std::clamp<qint64>(
               milliseconds,
               0,
               std::numeric_limits<qint64>::max() / multiplier) * multiplier;
}

template <typename WindowId>
uintptr_t nativeWindowId(WindowId value) {
    if constexpr (std::is_pointer_v<WindowId>) {
        return reinterpret_cast<uintptr_t>(value);
    }
    return static_cast<uintptr_t>(value);
}

class FunctionRunnable final : public QRunnable {
public:
    explicit FunctionRunnable(std::function<void()> function)
        : function_(std::move(function)) {}

    void run() override { function_(); }

private:
    std::function<void()> function_;
};

void qtMessageHandler(QtMsgType type, const QMessageLogContext& context, const QString& message) {
    if (type == QtFatalMsg) {
        if (Sdk* sdk = fatalSdk.load()) {
            const QString location = QStringLiteral("%1:%2 %3")
                .arg(QString::fromUtf8(context.file == nullptr ? "" : context.file))
                .arg(context.line)
                .arg(QString::fromUtf8(context.function == nullptr ? "" : context.function));
            sdk->addError(location, message, QStringLiteral("QtFatalMsg"), QStringLiteral("qt"));
            sdk->flush();
        }
    }
    if (previousMessageHandler != nullptr) {
        previousMessageHandler(type, context, message);
    }
}

} // namespace

class Sdk::Private final {
public:
    struct ReplayOverride {
        QMetaObject::Connection destroyed;
        ReplayTextPrivacy text = ReplayTextPrivacy::maskAll;
        ReplayTouchPrivacy touch = ReplayTouchPrivacy::show;
        ReplayImagePrivacy image = ReplayImagePrivacy::maskAll;
        bool hidden = false;
        bool hasText = false;
        bool hasTouch = false;
        bool hasImage = false;
        bool hasHidden = false;
    };

    explicit Private(Sdk* owner) : q(owner) {}

    template <typename Update>
    void updateOverride(QObject* object, Update update) {
        {
            QMutexLocker lock(&mutex);
            const bool exists = replayOverrides.contains(object);
            update(replayOverrides[object]);
            if (exists) return;
        }

        // connectNotify/disconnectNotify can call application code. Keep them outside the SDK lock.
        const auto connection = QObject::connect(object, &QObject::destroyed, q, [this](QObject* target) {
            QMutexLocker lock(&mutex);
            replayOverrides.remove(target);
        }, Qt::DirectConnection);
        QMutexLocker lock(&mutex);
        const auto it = replayOverrides.find(object);
        if (it != replayOverrides.end() && !it->destroyed) {
            it->destroyed = connection;
        } else {
            lock.unlock();
            QObject::disconnect(connection);
        }
    }

    static int shouldTrace(const char* url, const char*, void* userData) {
        auto* self = static_cast<Private*>(userData);
        QMutexLocker lock(&self->mutex);
        return prefixMatch(
            QString::fromUtf8(url == nullptr ? "" : url),
            self->traceOptions.allowedUrlPrefixes,
            self->traceOptions.deniedUrlPrefixes) ? 1 : 0;
    }

    static int shouldCollect(const char* url, const char*, void* userData) {
        auto* self = static_cast<Private*>(userData);
        QMutexLocker lock(&self->mutex);
        const auto& options = self->resourceOptions;
        if (!options.enabled) {
            return 0;
        }
        const QString value = QString::fromUtf8(url == nullptr ? "" : url);
        for (const QString& prefix : options.deniedUrlPrefixes) {
            if (!prefix.isEmpty() && value.startsWith(prefix, Qt::CaseInsensitive)) {
                return 0;
            }
        }
        if (options.allowedUrlPrefixes.isEmpty()) {
            return 1;
        }
        for (const QString& prefix : options.allowedUrlPrefixes) {
            if (!prefix.isEmpty() && value.startsWith(prefix, Qt::CaseInsensitive)) {
                return 1;
            }
        }
        return 0;
    }

    bool onApplicationThread(QString* errorMessage) const {
        if (QCoreApplication::instance() == nullptr) {
            if (errorMessage != nullptr) {
                *errorMessage = QStringLiteral("QCoreApplication must exist before enabling Qt instrumentation.");
            }
            return false;
        }
        if (QThread::currentThread() != QCoreApplication::instance()->thread()) {
            if (errorMessage != nullptr) {
                *errorMessage = QStringLiteral("Qt instrumentation must be enabled from the application thread.");
            }
            return false;
        }
        return true;
    }

    void bindAboutToQuit() {
        if (aboutToQuitConnection || QCoreApplication::instance() == nullptr) {
            return;
        }
        aboutToQuitConnection = QObject::connect(
            QCoreApplication::instance(),
            &QCoreApplication::aboutToQuit,
            q,
            [this]() {
                q->flush();
                if (owned) {
                    q->shutdown();
                } else {
                    q->detach();
                }
            },
            Qt::DirectConnection);
    }

    void startProbe(const AutomaticInstrumentationOptions& options) {
        if (!options.enableUiThreadBlock) {
            return;
        }
        if (probeTimer == nullptr) {
            probeTimer = new QTimer(q);
            probeTimer->setTimerType(Qt::PreciseTimer);
            QObject::connect(probeTimer, &QTimer::timeout, q, [this]() {
                const qint64 now = QDateTime::currentMSecsSinceEpoch();
                if (lastProbeMs != 0) {
                    const qint64 blocked = now - lastProbeMs - autoOptions.uiProbeIntervalMs;
                    if (blocked >= autoOptions.longTaskThresholdMs &&
                        (lastLongTaskMs == 0 || now - lastLongTaskMs >= autoOptions.longTaskCooldownMs)) {
                        lastLongTaskMs = now;
                        q->addLongTask(blocked, QStringLiteral("Qt event loop was unresponsive"));
                    }
                }
                lastProbeMs = now;
            });
        }
        lastProbeMs = QDateTime::currentMSecsSinceEpoch();
        probeTimer->start(std::max(1, options.uiProbeIntervalMs));
    }

    void stopProbe() {
        if (probeTimer != nullptr) {
            probeTimer->stop();
        }
        lastProbeMs = 0;
        lastLongTaskMs = 0;
    }

    Sdk* q;
    mutable QMutex mutex;
    guance_sdk_handle handle = nullptr;
    bool owned = false;
    bool automatic = false;
    bool nativeMonitoringEnabled = false;
    std::atomic<bool> replayViewActive{false};
    AutomaticInstrumentationOptions autoOptions;
    ResourceCollectionOptions resourceOptions;
    TraceOptions traceOptions;
    QHash<const QObject*, ReplayOverride> replayOverrides;
    QMetaObject::Connection aboutToQuitConnection;
    QTimer* probeTimer = nullptr;
    qint64 lastProbeMs = 0;
    qint64 lastLongTaskMs = 0;
};

ActionScope::ActionScope(QString id) : id_(std::move(id)) {}
ActionScope::~ActionScope() { complete(); }
ActionScope::ActionScope(ActionScope&& other) noexcept : id_(std::move(other.id_)) { other.id_.clear(); }
ActionScope& ActionScope::operator=(ActionScope&& other) noexcept {
    if (this != &other) {
        complete();
        id_ = std::move(other.id_);
        other.id_.clear();
    }
    return *this;
}
bool ActionScope::active() const noexcept { return !id_.isEmpty(); }
QString ActionScope::id() const { return id_; }
void ActionScope::complete() {
    if (!id_.isEmpty()) {
        Sdk::instance().stopAction(id_);
        id_.clear();
    }
}

ResourceScope::ResourceScope(QString id) : id_(std::move(id)) {}
ResourceScope::~ResourceScope() { fail(); }
ResourceScope::ResourceScope(ResourceScope&& other) noexcept : id_(std::move(other.id_)) { other.id_.clear(); }
ResourceScope& ResourceScope::operator=(ResourceScope&& other) noexcept {
    if (this != &other) {
        fail();
        id_ = std::move(other.id_);
        other.id_.clear();
    }
    return *this;
}
bool ResourceScope::active() const noexcept { return !id_.isEmpty(); }
QString ResourceScope::id() const { return id_; }
void ResourceScope::complete(
    int statusCode,
    qint64 responseSize,
    qint64 requestSize,
    const QString& resourceType,
    const QString& traceId,
    const QString& spanId,
    const QString& httpProtocol) {
    if (id_.isEmpty()) {
        return;
    }
    Sdk::instance().stopResource(
        id_, statusCode, responseSize, requestSize, resourceType, traceId, spanId, httpProtocol);
    id_.clear();
}
void ResourceScope::fail() { complete(0); }

Sdk& Sdk::instance() {
    static Sdk sdk;
    return sdk;
}

Sdk::Sdk() : d_(std::make_unique<Private>(this)) {
    qRegisterMetaType<AutomaticInstrumentationOptions>();
    qRegisterMetaType<ReplayPrivacy>();
}

Sdk::~Sdk() {
    if (d_->owned) {
        shutdown();
    } else {
        detach();
    }
}

bool Sdk::initialize(const Config& config, QString* errorMessage) {
    QMutexLocker lock(&d_->mutex);
    if (d_->handle != nullptr) {
        if (d_->owned) {
            return true;
        }
        if (errorMessage != nullptr) {
            *errorMessage = QStringLiteral("The Qt adapter is already attached to an application-owned Native Handle.");
        }
        return false;
    }

    const QByteArray dataway = config.datawayUrl.toUtf8();
    const QByteArray datakit = config.datakitUrl.toUtf8();
    const QByteArray token = config.clientToken.toUtf8();
    const QByteArray appId = config.rumAppId.toUtf8();
    const QByteArray service = config.serviceName.toUtf8();
    const QByteArray env = config.env.toUtf8();
    const QByteArray versionValue = config.version.toUtf8();
    const QByteArray cache = config.cachePath.toUtf8();
    const QByteArray proxy = config.proxyUrl.toUtf8();

    guance_sdk_config_v2 native{};
    guance_sdk_config_v2_init(&native);
    native.dataway_url = dataway.isEmpty() ? nullptr : dataway.constData();
    native.datakit_url = datakit.isEmpty() ? nullptr : datakit.constData();
    native.client_token = token.isEmpty() ? nullptr : token.constData();
    native.rum_app_id = appId.isEmpty() ? nullptr : appId.constData();
    native.service_name = service.constData();
    native.env = env.constData();
    native.application_version = versionValue.constData();
    native.session_sampling_rate = config.sessionSamplingRate;
    native.session_on_error_sampling_rate = config.sessionOnErrorSamplingRate;
    native.session_replay_enabled = config.sessionReplayEnabled ? 1 : 0;
    native.session_replay_sampling_rate = config.sessionReplaySamplingRate;
    native.session_replay_on_error_sampling_rate = config.sessionReplayOnErrorSamplingRate;
    native.debug = config.debug ? 1 : 0;
    native.cache_path = cache.isEmpty() ? nullptr : cache.constData();
    native.max_cache_bytes = config.maxCacheBytes;
    native.max_cache_files = config.maxCacheFiles;
    native.max_cache_age_seconds = config.maxCacheAgeSeconds;
    native.max_batch_items = config.maxBatchItems;
    native.max_batch_bytes = config.maxBatchBytes;
    native.max_upload_bytes_per_second = config.maxUploadBytesPerSecond;
    native.upload_burst_bytes = config.uploadBurstBytes;
    native.max_upload_requests_per_second = config.maxUploadRequestsPerSecond;
    native.max_upload_batches_per_cycle = config.maxUploadBatchesPerCycle;
    native.http_timeout_ms = config.httpTimeoutMs;
    native.proxy_url = proxy.isEmpty() ? nullptr : proxy.constData();
    native.session_replay_segment_record_limit = config.replaySegmentRecordLimit;
    native.session_replay_segment_bytes_limit = config.replaySegmentBytesLimit;
    native.compress_intake_requests = config.compressIntakeRequests ? 1 : 0;
    native.flush_interval_ms = config.flushIntervalMs;
    native.enable_app_launch_tracking = config.enableAppLaunchTracking ? 1 : 0;

    d_->handle = guance_sdk_init_v2(&native);
    if (d_->handle == nullptr) {
        if (errorMessage != nullptr) {
            *errorMessage = QStringLiteral("Native Core initialization failed. Check the intake, RUM App ID, and sampling percentages (0-100).");
        }
        return false;
    }
    d_->owned = true;
    d_->bindAboutToQuit();
    lock.unlock();
    emit activeChanged();
    return true;
}

bool Sdk::attach(guance_sdk_handle handle, QString* errorMessage) {
    if (handle == nullptr) {
        if (errorMessage != nullptr) {
            *errorMessage = QStringLiteral("Cannot attach a null Native Handle.");
        }
        return false;
    }
    QMutexLocker lock(&d_->mutex);
    if (d_->handle == handle) {
        return true;
    }
    if (d_->handle != nullptr) {
        if (errorMessage != nullptr) {
            *errorMessage = QStringLiteral("The Qt adapter is already connected to a different Native Handle.");
        }
        return false;
    }
    d_->handle = handle;
    d_->owned = false;
    d_->bindAboutToQuit();
    lock.unlock();
    emit activeChanged();
    return true;
}

void Sdk::detach() {
    if (ownsNativeHandle()) {
        return;
    }
    disableAutomaticInstrumentation();
    QMutexLocker lock(&d_->mutex);
    const bool changed = d_->handle != nullptr;
    d_->handle = nullptr;
    d_->replayViewActive = false;
    const auto overrides = std::move(d_->replayOverrides);
    lock.unlock();
    for (const auto& value : overrides) QObject::disconnect(value.destroyed);
    if (changed) {
        emit activeChanged();
    }
}

void Sdk::shutdown() {
    if (!ownsNativeHandle()) {
        return;
    }
    disableAutomaticInstrumentation();
    QMutexLocker lock(&d_->mutex);
    if (!d_->owned || d_->handle == nullptr) {
        return;
    }
    const auto handle = d_->handle;
    d_->handle = nullptr;
    d_->owned = false;
    d_->replayViewActive = false;
    const auto overrides = std::move(d_->replayOverrides);
    lock.unlock();
    for (const auto& value : overrides) QObject::disconnect(value.destroyed);
    guance_sdk_shutdown(handle);
    emit activeChanged();
}

void Sdk::flush() {
    if (const auto handle = nativeHandle()) {
        guance_sdk_flush(handle);
    }
}

bool Sdk::isActive() const noexcept { return nativeHandle() != nullptr; }
bool Sdk::ownsNativeHandle() const noexcept {
    QMutexLocker lock(&d_->mutex);
    return d_->owned;
}
guance_sdk_handle Sdk::nativeHandle() const noexcept {
    QMutexLocker lock(&d_->mutex);
    return d_->handle;
}
QString Sdk::version() const { return QString::fromUtf8(guance_sdk_get_version()); }

QVariantMap Sdk::diagnostics() const {
    guance_sdk_diagnostics value{};
    if (!guance_sdk_get_diagnostics(nativeHandle(), &value)) {
        return {};
    }
    return {
        {QStringLiteral("rumEventsEnqueued"), value.rum_events_enqueued},
        {QStringLiteral("rumUploadSuccessCount"), value.rum_upload_success_count},
        {QStringLiteral("rumUploadRetryCount"), value.rum_upload_retry_count},
        {QStringLiteral("rumUploadTerminalFailureCount"), value.rum_upload_terminal_failure_count},
        {QStringLiteral("replayUploadSuccessCount"), value.replay_upload_success_count},
        {QStringLiteral("cacheAllocatedBytes"), value.cache_allocated_bytes},
        {QStringLiteral("cacheFileCount"), value.cache_file_count},
        {QStringLiteral("sessionSampled"), value.session_sampled != 0},
        {QStringLiteral("sessionReplayAvailable"), guance_rum_is_session_replay_available(nativeHandle()) != 0},
        {QStringLiteral("sessionReplaySampled"), value.session_replay_sampled != 0}
    };
}

bool Sdk::enableAutomaticInstrumentation(
    const AutomaticInstrumentationOptions& options,
    QString* errorMessage) {
    if (!isActive()) {
        if (errorMessage != nullptr) {
            *errorMessage = QStringLiteral("Initialize or attach the Qt adapter first.");
        }
        return false;
    }
    if (!d_->onApplicationThread(errorMessage)) {
        return false;
    }
    if (automaticInstrumentationEnabled()) {
        disableAutomaticInstrumentation();
    }

    AutomaticInstrumentationOptions effective = options;
    effective.uiProbeIntervalMs = std::clamp(effective.uiProbeIntervalMs, 50, 10'000);
    effective.longTaskThresholdMs = std::clamp(effective.longTaskThresholdMs, 100, 60'000);
    effective.longTaskCooldownMs = std::clamp(effective.longTaskCooldownMs, 0, 60 * 60 * 1'000);
    effective.replay.snapshotIntervalMs = std::clamp(effective.replay.snapshotIntervalMs, 1'000, 10'000);
    effective.replay.maxNodeCount = std::clamp(effective.replay.maxNodeCount, 1, 2'000);
    effective.replay.maxTreeDepth = std::clamp(effective.replay.maxTreeDepth, 0, 64);
    effective.replay.maxTextLength = std::clamp(effective.replay.maxTextLength, 0, 256);
    effective.replay.maxAttributeValueLength = std::clamp(effective.replay.maxAttributeValueLength, 0, 512);
    effective.replay.maxImageBytes = std::clamp(effective.replay.maxImageBytes, 0, 512 * 1024);
    effective.replay.maxImageDimension = std::clamp(effective.replay.maxImageDimension, 1, 1'024);

    {
        QMutexLocker lock(&d_->mutex);
        d_->autoOptions = effective;
        d_->automatic = true;
    }
    if (effective.enableQtFatalMessages) {
        fatalSdk.store(this);
        previousMessageHandler = qInstallMessageHandler(qtMessageHandler);
    }
    d_->startProbe(effective);

    if (ownsNativeHandle() && effective.enableNativeCrashReporting) {
        guance_sdk_native_monitoring_config monitoring{};
        guance_sdk_native_monitoring_config_init(&monitoring);
        monitoring.enable_native_crash_reporting = 1;
        if (guance_sdk_enable_native_monitoring(nativeHandle(), &monitoring) != 0) {
            QMutexLocker lock(&d_->mutex);
            d_->nativeMonitoringEnabled = true;
        }
    }
#if defined(GUANCE_WINDOWS_QT_HAS_WIDGETS)
    detail::setWidgetsInstrumentationEnabled(effective.enableWidgets, effective);
#endif
#if defined(GUANCE_WINDOWS_QT_HAS_QML)
    detail::setQmlInstrumentationEnabled(effective.enableQml, effective);
#endif
#if defined(GUANCE_WINDOWS_QT_HAS_NETWORK)
    detail::setNetworkInstrumentationEnabled(effective.enableNetwork, effective);
#endif
#if defined(GUANCE_WINDOWS_QT_HAS_WEBENGINE)
    detail::setWebEngineInstrumentationEnabled(effective.enableWebEngine, effective);
#endif
    emit automaticInstrumentationChanged(true, effective);
    return true;
}

void Sdk::disableAutomaticInstrumentation() {
    AutomaticInstrumentationOptions options;
    bool wasEnabled = false;
    bool disableNative = false;
    {
        QMutexLocker lock(&d_->mutex);
        wasEnabled = d_->automatic;
        options = d_->autoOptions;
        d_->automatic = false;
        disableNative = d_->nativeMonitoringEnabled;
        d_->nativeMonitoringEnabled = false;
    }
    if (!wasEnabled) {
        return;
    }
#if defined(GUANCE_WINDOWS_QT_HAS_WEBENGINE)
    detail::setWebEngineInstrumentationEnabled(false, options);
#endif
#if defined(GUANCE_WINDOWS_QT_HAS_NETWORK)
    detail::setNetworkInstrumentationEnabled(false, options);
#endif
#if defined(GUANCE_WINDOWS_QT_HAS_QML)
    detail::setQmlInstrumentationEnabled(false, options);
#endif
#if defined(GUANCE_WINDOWS_QT_HAS_WIDGETS)
    detail::setWidgetsInstrumentationEnabled(false, options);
#endif
    d_->stopProbe();
    if (fatalSdk.exchange(nullptr) == this) {
        qInstallMessageHandler(previousMessageHandler);
        previousMessageHandler = nullptr;
    }
    if (disableNative) {
        guance_sdk_disable_native_monitoring(nativeHandle());
    }
    emit automaticInstrumentationChanged(false, options);
}

bool Sdk::automaticInstrumentationEnabled() const noexcept {
    QMutexLocker lock(&d_->mutex);
    return d_->automatic;
}
AutomaticInstrumentationOptions Sdk::automaticInstrumentationOptions() const {
    QMutexLocker lock(&d_->mutex);
    return d_->autoOptions;
}

bool Sdk::configureResourceCollection(const ResourceCollectionOptions& options) {
    const auto handle = nativeHandle();
    if (handle == nullptr) {
        return false;
    }
    std::vector<QByteArray> queryNames;
    std::vector<const char*> queryPointers;
    for (const auto& value : options.redactedQueryParameterNames) queryNames.push_back(value.toUtf8());
    for (const auto& value : queryNames) queryPointers.push_back(value.constData());
    std::vector<QByteArray> headerNames;
    std::vector<const char*> headerPointers;
    for (const auto& value : options.redactedHeaderNames) headerNames.push_back(value.toUtf8());
    for (const auto& value : headerNames) headerPointers.push_back(value.constData());
    const QByteArray redacted = options.redactedValue.toUtf8();
    {
        QMutexLocker lock(&d_->mutex);
        d_->resourceOptions = options;
    }
    guance_rum_resource_collection_config native{};
    guance_rum_resource_collection_config_init(&native);
    native.enabled = options.enabled ? 1 : 0;
    native.capture_url_query = options.captureUrlQuery ? 1 : 0;
    native.redact_all_url_query_values = options.redactAllUrlQueryValues ? 1 : 0;
    native.redacted_value = redacted.constData();
    if (!queryPointers.empty()) {
        native.redacted_query_parameter_names = queryPointers.data();
        native.redacted_query_parameter_name_count = static_cast<uint32_t>(queryPointers.size());
    }
    native.capture_http_headers = options.captureHttpHeaders ? 1 : 0;
    if (!headerPointers.empty()) {
        native.redacted_header_names = headerPointers.data();
        native.redacted_header_name_count = static_cast<uint32_t>(headerPointers.size());
    }
    native.should_collect = &Private::shouldCollect;
    native.user_data = d_.get();
    return guance_rum_configure_resource_collection(handle, &native) != 0;
}

bool Sdk::configureTrace(const TraceOptions& options) {
    const QByteArray service = options.serviceName.toUtf8();
    guance_trace_config_v2 native{};
    guance_trace_config_v2_init(&native);
    native.enable_auto_trace = options.enabled ? 1 : 0;
    native.enable_link_rum_data = options.linkRumData ? 1 : 0;
    native.sampling_rate = options.samplingRate;
    native.trace_type = traceTypeToNative(options.type);
    native.service_name = service.isEmpty() ? nullptr : service.constData();
    native.should_trace = &Private::shouldTrace;
    native.user_data = d_.get();
    QMutexLocker lock(&d_->mutex);
    if (!guance_trace_configure_v2(d_->handle, &native)) {
        return false;
    }
    d_->traceOptions = options;
    return true;
}

TraceContext Sdk::createTraceContext(const QString& url, const QString& method) const {
    TraceContext result;
    const QByteArray nativeUrl = url.toUtf8();
    const QByteArray nativeMethod = method.toUtf8();
    guance_trace_context native{};
    guance_trace_context_init(&native);
    if (!guance_trace_create_context(nativeHandle(), nativeUrl.constData(), nativeMethod.constData(), &native)) {
        return result;
    }
    result.sampled = native.sampled != 0;
    result.linkRumData = native.link_rum_data != 0;
    result.traceId = QString::fromUtf8(native.trace_id);
    result.spanId = QString::fromUtf8(native.span_id);
    for (uint32_t index = 0; index < native.header_count && index < GUANCE_TRACE_MAX_HEADERS; ++index) {
        result.headers.insert(QString::fromUtf8(native.headers[index].name), QString::fromUtf8(native.headers[index].value));
    }
    return result;
}

bool Sdk::configureLogging(const LogOptions& options) {
    std::vector<QByteArray> keys;
    std::vector<QByteArray> values;
    std::vector<guance_log_property> properties;
    keys.reserve(static_cast<std::size_t>(options.globalContext.size()));
    values.reserve(static_cast<std::size_t>(options.globalContext.size()));
    for (auto it = options.globalContext.cbegin(); it != options.globalContext.cend(); ++it) {
        keys.push_back(it.key().toUtf8());
        values.push_back(variantToString(it.value()).toUtf8());
    }
    properties.reserve(keys.size());
    for (std::size_t index = 0; index < keys.size(); ++index) {
        properties.push_back({keys[index].constData(), values[index].constData()});
    }
    guance_log_config_v2 native{};
    guance_log_config_v2_init(&native);
    native.enable_custom_log = options.enabled ? 1 : 0;
    native.enable_link_rum_data = options.linkRumData ? 1 : 0;
    native.sampling_rate = options.samplingRate;
    native.level_filter_mask = options.levelFilterMask;
    native.global_context = properties.empty() ? nullptr : properties.data();
    native.global_context_count = static_cast<uint32_t>(properties.size());
    native.discard_strategy = options.discardOldest ? GUANCE_LOG_DISCARD_OLDEST : GUANCE_LOG_DISCARD_NEW;
    return guance_log_configure_v2(nativeHandle(), &native) != 0;
}

bool Sdk::addLog(const QString& content, const QString& status, const QVariantMap& values) {
    std::vector<QByteArray> keys;
    std::vector<QByteArray> propertyValues;
    std::vector<guance_log_property> properties;
    for (auto it = values.cbegin(); it != values.cend(); ++it) {
        keys.push_back(it.key().toUtf8());
        propertyValues.push_back(variantToString(it.value()).toUtf8());
    }
    for (std::size_t index = 0; index < keys.size(); ++index) {
        properties.push_back({keys[index].constData(), propertyValues[index].constData()});
    }
    const QByteArray message = content.toUtf8();
    const QByteArray level = status.toUtf8();
    return guance_log_add(nativeHandle(), message.constData(), level.constData(), properties.data(), static_cast<uint32_t>(properties.size())) != 0;
}

QVariantMap Sdk::logDiagnostics() const {
    guance_log_diagnostics value{};
    guance_log_diagnostics_init(&value);
    if (!guance_log_get_diagnostics(nativeHandle(), &value)) {
        return {};
    }
    return {
        {QStringLiteral("logsEnqueued"), value.logs_enqueued},
        {QStringLiteral("logsDropped"), value.logs_dropped},
        {QStringLiteral("uploadSuccessCount"), value.upload_success_count},
        {QStringLiteral("uploadRetryCount"), value.upload_retry_count},
        {QStringLiteral("uploadTerminalFailureCount"), value.upload_terminal_failure_count},
        {QStringLiteral("lastUploadStatusCode"), value.last_upload_status_code},
        {QStringLiteral("lastUploadErrorCode"), value.last_upload_error_code}
    };
}

void Sdk::setUser(const QString& id, const QString& name, const QString& email) {
    const auto idValue = id.toUtf8();
    const auto nameValue = name.toUtf8();
    const auto emailValue = email.toUtf8();
    guance_sdk_set_user(nativeHandle(), idValue.constData(), nameValue.constData(), emailValue.constData());
}
void Sdk::clearUser() { guance_sdk_clear_user(nativeHandle()); }
void Sdk::addGlobalContext(const QString& key, const QVariant& value) {
    const auto nativeKey = key.toUtf8();
    const auto nativeValue = variantToString(value).toUtf8();
    guance_sdk_add_global_context(nativeHandle(), nativeKey.constData(), nativeValue.constData());
}
void Sdk::addRumContext(const QString& key, const QVariant& value) {
    const auto nativeKey = key.toUtf8();
    const auto nativeValue = variantToString(value).toUtf8();
    guance_rum_add_rum_context(nativeHandle(), nativeKey.constData(), nativeValue.constData());
}
void Sdk::startView(const QString& name) {
    const auto handle = nativeHandle();
    if (handle == nullptr) return;
    ++replayViewGeneration;
    if (d_->replayViewActive.exchange(true)) writeReplayViewFocus(false);
    const auto value = name.toUtf8();
    guance_rum_start_view(handle, value.constData());
    // A native View can remain active while an embedded Browser View starts.
    // The player needs its explicit active interval rather than treating the
    // next View's start as the end of this one.
    writeReplayViewFocus(true);
    // Show/Expose handlers still have to register the native window. Capture on
    // the next GUI turn so its fallback snapshot cannot have a later timestamp.
    auto* application = QCoreApplication::instance();
    if (application == nullptr) return;
    const auto generation = replayViewGeneration.load();
    QTimer::singleShot(0, application, [generation]() {
        if (generation != replayViewGeneration.load()) return;
#if defined(GUANCE_WINDOWS_QT_HAS_WIDGETS)
        detail::captureWidgetsReplaySnapshot();
#endif
#if defined(GUANCE_WINDOWS_QT_HAS_QML)
        detail::captureQmlReplaySnapshot();
#endif
    });
}
void Sdk::stopView() {
    ++replayViewGeneration;
    if (d_->replayViewActive.exchange(false)) writeReplayViewFocus(false);
    guance_rum_stop_view(nativeHandle());
}
void Sdk::addAction(const QString& name, const QString& type, qint64 durationMilliseconds) {
    const auto nameValue = name.toUtf8();
    const auto typeValue = type.toUtf8();
    guance_rum_add_action(
        nativeHandle(),
        nameValue.constData(),
        typeValue.constData(),
        millisecondsToNanoseconds(durationMilliseconds));
}
ActionScope Sdk::startAction(const QString& name, const QString& type, bool waitForCompletion) {
    return ActionScope(beginAction(name, type, waitForCompletion));
}
QString Sdk::beginAction(const QString& name, const QString& type, bool waitForCompletion) {
    const auto nameValue = name.toUtf8();
    const auto typeValue = type.toUtf8();
    const char* id = guance_rum_start_action_ext(nativeHandle(), nameValue.constData(), typeValue.constData(), waitForCompletion ? 1 : 0);
    return QString::fromUtf8(id == nullptr ? "" : id);
}
void Sdk::stopAction(const QString& actionId) {
    const auto id = actionId.toUtf8();
    guance_rum_stop_action(nativeHandle(), id.constData());
}
ResourceScope Sdk::startResource(const QString& url, const QString& method, bool automatic) {
    return ResourceScope(beginResource(url, method, automatic));
}
QString Sdk::beginResource(const QString& url, const QString& method, bool automatic) {
    const auto urlValue = url.toUtf8();
    const auto methodValue = method.toUtf8();
    const char* id = automatic
        ? guance_rum_start_auto_resource(nativeHandle(), urlValue.constData(), methodValue.constData())
        : guance_rum_start_resource(nativeHandle(), urlValue.constData(), methodValue.constData());
    return QString::fromUtf8(id == nullptr ? "" : id);
}
void Sdk::stopResource(
    const QString& resourceId,
    int statusCode,
    qint64 responseSize,
    qint64 requestSize,
    const QString& resourceType,
    const QString& traceId,
    const QString& spanId,
    const QString& httpProtocol,
    const QByteArray& requestHeaders,
    const QByteArray& responseHeaders) {
    const auto id = resourceId.toUtf8();
    const auto type = resourceType.toUtf8();
    const auto trace = traceId.toUtf8();
    const auto span = spanId.toUtf8();
    const auto protocol = httpProtocol.toUtf8();
    guance_rum_stop_resource_ext_with_headers(
        nativeHandle(),
        id.constData(),
        statusCode,
        responseSize,
        requestSize,
        type.constData(),
        trace.isEmpty() ? nullptr : trace.constData(),
        span.isEmpty() ? nullptr : span.constData(),
        protocol.isEmpty() ? nullptr : protocol.constData(),
        requestHeaders.isEmpty() ? nullptr : requestHeaders.constData(),
        responseHeaders.isEmpty() ? nullptr : responseHeaders.constData());
}
void Sdk::addError(const QString& stack, const QString& message, const QString& errorType, const QString& source) {
    const auto stackValue = stack.toUtf8();
    const auto messageValue = message.toUtf8();
    const auto typeValue = errorType.toUtf8();
    const auto sourceValue = source.toUtf8();
    guance_rum_add_error(nativeHandle(), stackValue.constData(), messageValue.constData(), typeValue.constData(), sourceValue.constData());
}
void Sdk::addLongTask(qint64 durationMilliseconds, const QString& stack) {
    const auto stackValue = stack.toUtf8();
    guance_rum_add_long_task(
        nativeHandle(),
        millisecondsToNanoseconds(durationMilliseconds),
        stackValue.constData());
}
void Sdk::startSessionReplay() { guance_rum_start_session_replay(nativeHandle()); }
void Sdk::stopSessionReplay() {
    ++replaySceneRevision;
    guance_rum_stop_session_replay(nativeHandle());
}

void Sdk::setReplayTextPrivacy(QObject* object, ReplayTextPrivacy privacy) {
    if (object == nullptr) return;
    d_->updateOverride(object, [&](Private::ReplayOverride& value) {
        if (!value.hasText || value.text != privacy) ++replaySceneRevision;
        value.text = privacy;
        value.hasText = true;
    });
    detail::syncNativeReplayPrivacy(object);
}
void Sdk::setReplayTouchPrivacy(QObject* object, ReplayTouchPrivacy privacy) {
    if (object == nullptr) return;
    d_->updateOverride(object, [&](Private::ReplayOverride& value) {
        value.touch = privacy;
        value.hasTouch = true;
    });
    detail::syncNativeReplayPrivacy(object);
}
void Sdk::setReplayImagePrivacy(QObject* object, ReplayImagePrivacy privacy) {
    if (object == nullptr) return;
    d_->updateOverride(object, [&](Private::ReplayOverride& value) {
        if (!value.hasImage || value.image != privacy) ++replaySceneRevision;
        value.image = privacy;
        value.hasImage = true;
    });
}
void Sdk::setReplayHidden(QObject* object, bool hidden) {
    if (object == nullptr) return;
    d_->updateOverride(object, [&](Private::ReplayOverride& value) {
        if (!value.hasHidden || value.hidden != hidden) ++replaySceneRevision;
        value.hidden = hidden;
        value.hasHidden = true;
    });
    detail::syncNativeReplayPrivacy(object);
}
void Sdk::clearReplayPrivacy(QObject* object) {
    QMetaObject::Connection connection;
    {
        QMutexLocker lock(&d_->mutex);
        const auto previous = d_->replayOverrides.take(object);
        if (previous.hasText || previous.hasImage || previous.hasHidden) ++replaySceneRevision;
        connection = previous.destroyed;
    }
    QObject::disconnect(connection);
    detail::syncNativeReplayPrivacy(object);
}
ReplayPrivacy Sdk::resolvedReplayPrivacy(const QObject* object) const {
    return detail::ReplayPrivacyResolver::resolve(object, automaticInstrumentationOptions().replay.privacy);
}

ReplayPrivacy detail::ReplayPrivacyResolver::resolve(const QObject* object, ReplayPrivacy result) {
    const auto& d_ = Sdk::instance().d_;
    // Delegates can have a visual parent different from their QObject owner.
    // Find the closest explicit rule in either hierarchy. At equal distance,
    // retain the stricter rule instead of allowing one branch to unmask another.
    std::vector<std::pair<const QObject*, int>> chain;
    if (object) chain.emplace_back(object, 0);
    QSet<const QObject*> visited;
    int textDepth = std::numeric_limits<int>::max(), touchDepth = textDepth, imageDepth = textDepth, hiddenDepth = textDepth;
    QMutexLocker lock(&d_->mutex);
    for (std::size_t index = 0; index < chain.size(); ++index) {
        const auto* current = chain[index].first;
        const int depth = chain[index].second;
        if (visited.contains(current)) continue;
        visited.insert(current);
        if (current->parent()) chain.emplace_back(current->parent(), depth + 1);
#if defined(GUANCE_WINDOWS_QT_HAS_QML)
        if (const auto* item = qobject_cast<const QQuickItem*>(current); item && item->parentItem()) chain.emplace_back(item->parentItem(), depth + 1);
#endif
        const auto found = d_->replayOverrides.constFind(current);
        if (found != d_->replayOverrides.cend()) {
            const auto& value = found.value();
            if (value.hasText && depth <= textDepth) { result.text = depth < textDepth ? value.text : std::max(result.text, value.text); textDepth = depth; }
            if (value.hasTouch && depth <= touchDepth) { result.touch = depth < touchDepth ? value.touch : std::max(result.touch, value.touch); touchDepth = depth; }
            if (value.hasImage && depth <= imageDepth) { result.image = depth < imageDepth ? value.image : std::min(result.image, value.image); imageDepth = depth; }
            if (value.hasHidden && depth <= hiddenDepth) { result.hidden = depth < hiddenDepth ? value.hidden : result.hidden || value.hidden; hiddenDepth = depth; }
        }
    }
    return result;
}
bool Sdk::writeFrameworkReplayRecord(
    const QString& source,
    const QByteArray& recordJson,
    qint64 timestampMs,
    bool fullSnapshot,
    const QString& coalesceKey,
    const QString& viewId) {
    const auto sourceValue = source.toUtf8();
    const auto keyValue = coalesceKey.toUtf8();
    const auto viewValue = viewId.toUtf8();
    guance_rum_framework_replay_record record{};
    guance_rum_framework_replay_record_init(&record);
    record.source = sourceValue.constData();
    record.view_id = viewValue.isEmpty() ? nullptr : viewValue.constData();
    record.record_json = recordJson.constData();
    record.record_json_length = static_cast<std::size_t>(recordJson.size());
    record.timestamp_ms = timestampMs;
    record.is_full_snapshot = fullSnapshot ? 1 : 0;
    record.coalesce_key = keyValue.isEmpty() ? nullptr : keyValue.constData();
    return guance_rum_capture_framework_replay_record(nativeHandle(), &record) != 0;
}

namespace detail {

namespace {
QPointer<QObject> activeAutomaticWindow;
bool trackWindowView = false;
}

void activateAutomaticView(QObject* window, const QString& name, bool trackView) {
    if (window == nullptr || (activeAutomaticWindow == window && trackWindowView == trackView)) return;
    // Replay follows the foreground window even when the application owns the RUM View.
    activeAutomaticWindow = window;
    trackWindowView = trackView;
    if (trackView) Sdk::instance().startView(name);
    else ++replayViewGeneration;
}

void deactivateAutomaticView(QObject* window) {
    if (window == nullptr || activeAutomaticWindow != window) return;
    activeAutomaticWindow.clear();
    if (trackWindowView) Sdk::instance().stopView();
    else ++replayViewGeneration;
    trackWindowView = false;
}

bool isAutomaticViewWindow(const QObject* window) {
    return window != nullptr && activeAutomaticWindow == window;
}

#if defined(GUANCE_WINDOWS_QT_HAS_WIDGETS) || defined(GUANCE_WINDOWS_QT_HAS_WEBENGINE)
bool isPopupWindow(const QWidget* window) {
    return window->windowType() == Qt::Popup || window->windowType() == Qt::ToolTip;
}

QWidget* viewWindowFor(QWidget* widget) {
    QWidget* window = widget ? widget->window() : nullptr;
    while (window && isPopupWindow(window)) {
        auto* owner = window->parentWidget();
        window = owner ? owner->window() : nullptr;
    }
    return window;
}

bool ownsCurrentWebViewHost(QWidget* widget) {
    QWidget* window = viewWindowFor(widget);
    // Background pages may still send events after a different window becomes the Native View.
    return window && (activeAutomaticWindow ? isAutomaticViewWindow(window) : window->isActiveWindow());
}
#endif

void syncNativeReplayPrivacy(QObject* object) {
#if defined(_WIN32) && (defined(GUANCE_WINDOWS_QT_HAS_WIDGETS) || defined(GUANCE_WINDOWS_QT_HAS_QML))
    if (object == nullptr) return;
    uintptr_t windowId = 0;
#if defined(GUANCE_WINDOWS_QT_HAS_WIDGETS)
    if (auto* widget = qobject_cast<QWidget*>(object)) {
        windowId = nativeWindowId(widget->effectiveWinId());
    }
#endif
    if (windowId == 0) {
        if (auto* window = qobject_cast<QWindow*>(object)) {
            windowId = nativeWindowId(window->winId());
        }
    }
    const auto handle = Sdk::instance().nativeHandle();
    if (windowId == 0 || handle == nullptr) return;
    const ReplayPrivacy privacy = Sdk::instance().resolvedReplayPrivacy(object);
    guance_rum_session_replay_text_privacy nativeText = GUANCE_RUM_REPLAY_TEXT_MASK_ALL;
    switch (privacy.text) {
    case ReplayTextPrivacy::allow: nativeText = GUANCE_RUM_REPLAY_TEXT_ALLOW; break;
    case ReplayTextPrivacy::maskSensitiveInputs: nativeText = GUANCE_RUM_REPLAY_TEXT_MASK_SENSITIVE_INPUTS; break;
    case ReplayTextPrivacy::maskAllInputs: nativeText = GUANCE_RUM_REPLAY_TEXT_MASK_ALL_INPUTS; break;
    case ReplayTextPrivacy::maskAll: break;
    }
    guance_rum_set_session_replay_text_privacy(handle, windowId, nativeText);
    guance_rum_set_session_replay_touch_privacy(
        handle,
        windowId,
        privacy.touch == ReplayTouchPrivacy::hide
            ? GUANCE_RUM_REPLAY_TOUCH_HIDE
            : GUANCE_RUM_REPLAY_TOUCH_SHOW);
    guance_rum_set_session_replay_hidden(handle, windowId, privacy.hidden ? 1 : 0);
#else
    Q_UNUSED(object)
#endif
}

QByteArray replaySnapshotRecord(const QJsonArray& wireframes, qint64 timestampMs) {
    constexpr int maximumRecordBytes = 1024 * 1024;
    const auto serialize = [timestampMs](const QJsonArray& frames) {
        QJsonObject data;
        data.insert(QStringLiteral("wireframes"), frames);
        QJsonObject record;
        record.insert(QStringLiteral("type"), 10);
        record.insert(QStringLiteral("timestamp"), static_cast<double>(timestampMs));
        record.insert(QStringLiteral("data"), data);
        return QJsonDocument(record).toJson(QJsonDocument::Compact);
    };

    QByteArray result = serialize(wireframes);
    if (result.size() <= maximumRecordBytes) return result;

    QJsonArray bounded = wireframes;
    for (int index = 0; index < bounded.size(); ++index) {
        QJsonObject frame = bounded.at(index).toObject();
        if (frame.value(QStringLiteral("type")).toString() == QStringLiteral("image")) {
            frame.remove(QStringLiteral("base64"));
            frame.remove(QStringLiteral("mimeType"));
            frame.remove(QStringLiteral("isEmpty"));
            frame.insert(QStringLiteral("type"), QStringLiteral("placeholder"));
            frame.insert(QStringLiteral("label"), QStringLiteral("Image"));
            bounded.replace(index, frame);
        }
    }
    result = serialize(bounded);
    if (result.size() <= maximumRecordBytes) return result;

    int low = 0;
    int high = bounded.size();
    QByteArray best = serialize(QJsonArray{});
    while (low <= high) {
        const int middle = low + (high - low) / 2;
        QJsonArray candidate;
        for (int index = 0; index < middle; ++index) candidate.append(bounded.at(index));
        const QByteArray candidateRecord = serialize(candidate);
        if (candidateRecord.size() <= maximumRecordBytes) {
            best = candidateRecord;
            low = middle + 1;
        } else {
            high = middle - 1;
        }
    }
    return best;
}

void submitReplaySnapshot(
    const QString& source,
    const QJsonArray& wireframes,
    qint64 timestampMs,
    const QString& viewId,
    QObject* window) {
    QPointer<QCoreApplication> application = QCoreApplication::instance();
    if (application == nullptr) return;
    const QPointer<QObject> snapshotWindow(window);
    const auto generation = replayViewGeneration.load();
    QSize viewport;
#if defined(GUANCE_WINDOWS_QT_HAS_WIDGETS)
    if (auto* widget = qobject_cast<QWidget*>(window)) viewport = widget->size();
#endif
#if defined(GUANCE_WINDOWS_QT_HAS_WIDGETS) || defined(GUANCE_WINDOWS_QT_HAS_QML)
    if (auto* nativeWindow = qobject_cast<QWindow*>(window)) viewport = nativeWindow->size();
#endif
    QThreadPool::globalInstance()->start(new FunctionRunnable(
        [application, source, wireframes, timestampMs, viewId, snapshotWindow, generation, viewport]() {
            const QByteArray record = replaySnapshotRecord(wireframes, timestampMs);
            // The player sizes its viewport from Meta records, not wireframe bounds.
            int width = 1;
            int height = 1;
            for (const auto& value : wireframes) {
                const auto frame = value.toObject();
                width = std::max(width, frame.value(QStringLiteral("x")).toInt() +
                                       frame.value(QStringLiteral("width")).toInt());
                height = std::max(height, frame.value(QStringLiteral("y")).toInt() +
                                         frame.value(QStringLiteral("height")).toInt());
            }
            if (viewport.isValid()) {
                width = std::max(1, viewport.width());
                height = std::max(1, viewport.height());
            }
            const QByteArray metadata = QJsonDocument(QJsonObject{
                {QStringLiteral("type"), 4},
                {QStringLiteral("timestamp"), static_cast<double>(timestampMs)},
                {QStringLiteral("data"), QJsonObject{
                    {QStringLiteral("href"), source},
                    {QStringLiteral("width"), width},
                    {QStringLiteral("height"), height}}}}).toJson(QJsonDocument::Compact);
            if (application == nullptr) return;
            QMetaObject::invokeMethod(
                application.data(),
                [application, source, record, metadata, timestampMs, viewId, snapshotWindow, generation]() {
                    if (application == nullptr) return;
                    // A queued snapshot must not be assigned to a later View.
                    if (generation != replayViewGeneration.load() ||
                        (!snapshotWindow.isNull() && !isAutomaticViewWindow(snapshotWindow.data()))) return;
                    Sdk::instance().writeFrameworkReplayRecord(
                        source, metadata, timestampMs, false, {}, viewId);
                    Sdk::instance().writeFrameworkReplayRecord(
                        source, record, timestampMs, true, {}, viewId);
                },
                Qt::QueuedConnection);
        }));
}

#if defined(GUANCE_WINDOWS_QT_HAS_WIDGETS) || defined(GUANCE_WINDOWS_QT_HAS_QML)
namespace {
struct SceneSubmission {
    QString source;
    QPointer<QObject> window;
    uint64_t generation = 0;
    uint64_t revision = 0;
    QJsonArray previous;
    ReplayCapture pending;
    QSize previousViewport;
    QSize pendingViewport;
    qint64 timestamp = 0;
    bool hasPending = false;
};
std::shared_ptr<SceneSubmission> activeSceneSubmission;
bool sceneSerializationBusy = false;

void dispatchReplayScene(const std::shared_ptr<SceneSubmission>& state) {
    if (state != activeSceneSubmission || sceneSerializationBusy || !state->hasPending) return;
    auto* app = QCoreApplication::instance();
    if (app == nullptr || state->window.isNull()) return;
    sceneSerializationBusy = true;
    state->hasPending = false;
    const auto viewport = state->pendingViewport;
    const auto previous = viewport == state->previousViewport ? state->previous : QJsonArray{};
    const auto timestamp = state->timestamp;
    const QPointer<QCoreApplication> application(app);
    // Independent of application worker pools, with one task and one replaceable
    // pending scene. Slow serialization cannot grow an unbounded task queue.
    static QThreadPool pool;
    pool.setMaxThreadCount(1);
    // Replacing the active view must immediately release its pending pixels,
    // even while the previous image is still being encoded.
    const std::weak_ptr<SceneSubmission> owner = state;
    pool.start(new FunctionRunnable([owner, capture = std::exchange(state->pending, ReplayCapture{}),
                                      previous, viewport, timestamp, application]() mutable {
        const auto bounded = boundReplayScene(std::move(capture).finish());
        bool full = false;
        const auto record = replaySceneChange(previous, bounded, timestamp, full);
        if (application.isNull()) return;
        QMetaObject::invokeMethod(application.data(), [owner, bounded, viewport, timestamp, record, full]() {
            sceneSerializationBusy = false;
            const auto state = owner.lock();
            if (!state || activeSceneSubmission != state || state->window.isNull() ||
                state->generation != replayViewGeneration.load() || state->revision != replaySceneRevision.load() ||
                !isAutomaticViewWindow(state->window.data())) {
                if (activeSceneSubmission == state) activeSceneSubmission.reset();
                if (activeSceneSubmission) dispatchReplayScene(activeSceneSubmission);
                return;
            }
            bool accepted = true;
            if (full || viewport != state->previousViewport) {
                const auto meta = QJsonDocument(QJsonObject{
                    {QStringLiteral("type"), 4},
                    {QStringLiteral("timestamp"), static_cast<double>(timestamp)},
                    {QStringLiteral("data"), QJsonObject{
                        {QStringLiteral("href"), state->source},
                        {QStringLiteral("width"), std::max(1, viewport.width())},
                        {QStringLiteral("height"), std::max(1, viewport.height())}}}
                }).toJson(QJsonDocument::Compact);
                accepted = Sdk::instance().writeFrameworkReplayRecord(state->source, meta, timestamp, false);
            }
            if (!record.isEmpty() && accepted) {
                // Dependent deltas must never be transport-coalesced independently.
                accepted = Sdk::instance().writeFrameworkReplayRecord(state->source, record, timestamp, full);
            }
            if (accepted) {
                state->previous = bounded;
                state->previousViewport = viewport;
            } else {
                // A rejected baseline/delta must not become the base for the next one.
                state->previous = {};
            }
            dispatchReplayScene(state);
        }, Qt::QueuedConnection);
    }));
}
} // namespace

#if defined(GUANCE_QT_SUBSCRIPTION_TEST)
bool hasReplaySceneForTest() { return activeSceneSubmission != nullptr; }
#endif

void clearReplayScene(const QString& source) {
    if (activeSceneSubmission && activeSceneSubmission->source == source) activeSceneSubmission.reset();
}

bool ReplaySceneGuard::takeRetry() {
    return std::exchange(pending, false) && isAutomaticViewWindow(timeoutWindow.data()) &&
        generation == replayViewGeneration.load() && revision == replaySceneRevision.load();
}

void ReplaySceneGuard::submit(const QString& source, QObject* window, unsigned int epoch, ReplayCapture capture) {
    const auto limit = capture.limit;
    if (limit == ReplayCapture::Limit::time) {
        // A partial walk cannot prove that any missing node was removed. Keep
        // both the accepted baseline and any complete pending scene untouched.
        const auto view = replayViewGeneration.load();
        const auto policy = replaySceneRevision.load();
        pending = timeoutWindow != window || generation != view || revision != policy;
        timeoutWindow = window;
        generation = view;
        revision = policy;
        emit Sdk::instance().diagnosticMessage(QStringLiteral("qt_replay"),
            QStringLiteral("%1 snapshot discarded after exceeding its capture time budget.").arg(source));
        return;
    }

    timeoutWindow.clear();
    pending = false;
    if (identityEpoch != epoch) {
        identityEpoch = epoch;
        clearReplayScene(source);
    }
    if (!capture.frames.isEmpty()) {
        submitReplayScene(source, std::move(capture), QDateTime::currentMSecsSinceEpoch(), window);
    }
    if (limit == ReplayCapture::Limit::nodes) {
        emit Sdk::instance().diagnosticMessage(QStringLiteral("qt_replay"),
            QStringLiteral("%1 snapshot reached its node limit.").arg(source));
    }
}

void submitReplayScene(const QString& source, ReplayCapture capture, qint64 timestamp, QObject* window) {
    if (window == nullptr || !isAutomaticViewWindow(window)) return;
    const auto generation = replayViewGeneration.load();
    const auto revision = replaySceneRevision.load();
    if (!activeSceneSubmission || activeSceneSubmission->window != window ||
        activeSceneSubmission->generation != generation || activeSceneSubmission->source != source ||
        activeSceneSubmission->revision != revision) {
        activeSceneSubmission = std::make_shared<SceneSubmission>();
        activeSceneSubmission->source = source;
        activeSceneSubmission->window = window;
        activeSceneSubmission->generation = generation;
        activeSceneSubmission->revision = revision;
    }
    auto& state = activeSceneSubmission;
    state->pending = std::move(capture);
    state->timestamp = timestamp;
    state->hasPending = true;
#if defined(GUANCE_WINDOWS_QT_HAS_WIDGETS)
    if (auto* widget = qobject_cast<QWidget*>(window)) state->pendingViewport = widget->size();
#endif
    if (auto* nativeWindow = qobject_cast<QWindow*>(window)) state->pendingViewport = nativeWindow->size();
    dispatchReplayScene(state);
}
#endif

QByteArray replayIncrementalRecord(
    const QString& eventType,
    const QString& target,
    const QPointF& position,
    qint64 timestampMs,
    const QSizeF& size) {
    QJsonObject data;
    if (eventType == QStringLiteral("pointer_down") || eventType == QStringLiteral("pointer_up")) {
        data.insert(QStringLiteral("source"), 9);
        data.insert(QStringLiteral("pointerType"), QStringLiteral("mouse"));
        data.insert(QStringLiteral("pointerId"), 0);
        data.insert(QStringLiteral("pointerEventType"),
                    eventType == QStringLiteral("pointer_down") ? QStringLiteral("down") : QStringLiteral("up"));
        data.insert(QStringLiteral("x"), qRound(position.x()));
        data.insert(QStringLiteral("y"), qRound(position.y()));
    } else if (eventType == QStringLiteral("click")) {
        data.insert(QStringLiteral("source"), 2);
        data.insert(QStringLiteral("target"), target);
        QJsonObject point;
        point.insert(QStringLiteral("id"), 0);
        point.insert(QStringLiteral("x"), qRound(position.x()));
        point.insert(QStringLiteral("y"), qRound(position.y()));
        point.insert(QStringLiteral("timestamp"), static_cast<double>(timestampMs));
        data.insert(QStringLiteral("positions"), QJsonArray{point});
    } else if (eventType == QStringLiteral("resize")) {
        data.insert(QStringLiteral("source"), 4);
        data.insert(QStringLiteral("target"), target);
        data.insert(QStringLiteral("width"), qRound(size.width()));
        data.insert(QStringLiteral("height"), qRound(size.height()));
    } else {
        data.insert(QStringLiteral("source"), 0);
        data.insert(QStringLiteral("adds"), QJsonArray{});
        data.insert(QStringLiteral("removes"), QJsonArray{});
        data.insert(QStringLiteral("updates"), QJsonArray{});
        data.insert(QStringLiteral("event_type"), eventType);
        data.insert(QStringLiteral("target"), target);
        data.insert(QStringLiteral("x"), qRound(position.x()));
        data.insert(QStringLiteral("y"), qRound(position.y()));
    }
    QJsonObject record;
    record.insert(QStringLiteral("type"), 11);
    record.insert(QStringLiteral("timestamp"), static_cast<double>(timestampMs));
    record.insert(QStringLiteral("data"), data);
    return QJsonDocument(record).toJson(QJsonDocument::Compact);
}

QString maskedText(const QString& text) {
    return QString(std::min(8, static_cast<int>(text.size())), QLatin1Char('*'));
}

} // namespace detail

} // namespace guance::qt
