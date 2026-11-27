#include "control_catalog_page.hpp"
#include "photo_sources.hpp"
#include "guance_qt.hpp"
#include "guance_qt_network.hpp"
#include "guance_qt_qml.hpp"
#include "guance_qt_webengine.hpp"
#include "guance_qt_widgets.hpp"
#include "guance_sdk.h"

#include <QApplication>
#include <QCloseEvent>
#include <QCommandLineOption>
#include <QCommandLineParser>
#include <QDateTime>
#include <QFile>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHostAddress>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QLocale>
#include <QMainWindow>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QPainter>
#include <QPalette>
#include <QPlainTextEdit>
#include <QPointer>
#include <QPushButton>
#include <QQmlContext>
#include <QQmlError>
#include <QQuickView>
#include <QRegularExpression>
#include <QScreen>
#include <QTabWidget>
#include <QTcpServer>
#include <QTcpSocket>
#include <QThread>
#include <QTimer>
#include <QScrollArea>
#include <QScrollBar>
#include <QQuickItem>
#include <QJSValue>
#include <QPropertyAnimation>
#include <QUrl>
#include <QVBoxLayout>
#include <QVariantMap>
#include <QWebEnginePage>
#include <QWebEngineView>
#include <QWidget>
#include <QWindow>

#include <cstdio>
#include <functional>

namespace {

enum class OwnershipMode { standalone, mixed };

QString modeName(OwnershipMode mode) {
    return mode == OwnershipMode::standalone ? QStringLiteral("standalone") : QStringLiteral("mixed");
}

bool environmentFlag(const char* name, bool defaultValue) {
    const QString value = qEnvironmentVariable(name).trimmed().toLower();
    if (value.isEmpty()) return defaultValue;
    return value != QStringLiteral("0") && value != QStringLiteral("false") && value != QStringLiteral("off");
}

void acceptanceCheckpoint(const char* step) {
    if (!environmentFlag("GUANCE_QT_ACCEPTANCE_DEBUG", false)) return;
    std::fprintf(stderr, "[QtAcceptance] %s\n", step);
    std::fflush(stderr);
}

QString safeRunId(QString value) {
    value = value.trimmed();
    value.replace(QRegularExpression(QStringLiteral("[^A-Za-z0-9_.-]")), QStringLiteral("-"));
    while (value.contains(QStringLiteral("--"))) value.replace(QStringLiteral("--"), QStringLiteral("-"));
    if (value.isEmpty()) {
        value = QStringLiteral("qt-accept-%1").arg(QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd-HHmmss")));
    }
    return value.left(96);
}

QByteArray jsonForDisplay(const QVariantMap& values) {
    return QJsonDocument(QJsonObject::fromVariantMap(values)).toJson(QJsonDocument::Indented);
}

const QJsonObject& localRuntimeConfiguration() {
    static const QJsonObject configuration = []() {
        QFile file(QCoreApplication::applicationDirPath() + QStringLiteral("/qt-acceptance.local.json"));
        if (!file.open(QIODevice::ReadOnly)) return QJsonObject{};
        const QJsonDocument document = QJsonDocument::fromJson(file.readAll());
        return document.isObject() ? document.object() : QJsonObject{};
    }();
    return configuration;
}

QString runtimeSetting(const char* environmentName, const char* localKey) {
    const QString environmentValue = qEnvironmentVariable(environmentName).trimmed();
    if (!environmentValue.isEmpty()) return environmentValue;
    return localRuntimeConfiguration().value(QLatin1String(localKey)).toString().trimmed();
}

class LocalAcceptanceServer final : public QObject {
public:
    using Observer = std::function<void(const QString&, const QStringList&)>;

    explicit LocalAcceptanceServer(QString runId, QObject* parent = nullptr)
        : QObject(parent), runId_(std::move(runId)) {
        connect(&server_, &QTcpServer::newConnection, this, [this]() { acceptConnections(); });
    }

    bool start(QString* errorMessage) {
        if (server_.listen(QHostAddress::LocalHost, 0)) return true;
        if (errorMessage != nullptr) *errorMessage = server_.errorString();
        return false;
    }

    QUrl baseUrl() const {
        return QUrl(QStringLiteral("http://127.0.0.1:%1").arg(server_.serverPort()));
    }

    QUrl webUrl() const {
        return QUrl(baseUrl().toString() + QStringLiteral("/web"));
    }

    QUrl apiUrl(const QString& source) const {
        return QUrl(baseUrl().toString() + QStringLiteral("/api/echo?source=") + source);
    }

    void setObserver(Observer observer) { observer_ = std::move(observer); }

private:
    void acceptConnections() {
        while (server_.hasPendingConnections()) {
            QTcpSocket* socket = server_.nextPendingConnection();
            connect(socket, &QTcpSocket::readyRead, socket, [this, socket]() { readRequest(socket); });
            connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
        }
    }

    void readRequest(QTcpSocket* socket) {
        QByteArray request = socket->property("acceptanceRequest").toByteArray();
        request.append(socket->readAll());
        if (!request.contains("\r\n\r\n")) {
            socket->setProperty("acceptanceRequest", request);
            return;
        }
        socket->setProperty("acceptanceRequest", QByteArray{});
        const QList<QByteArray> lines = request.split('\n');
        const QList<QByteArray> firstLine = lines.value(0).trimmed().split(' ');
        const QString target = QString::fromUtf8(firstLine.value(1));
        const QUrl parsed(QStringLiteral("http://127.0.0.1") + target);

        static const QStringList traceHeaderNames = {
            QStringLiteral("traceparent"), QStringLiteral("tracestate"), QStringLiteral("b3"),
            QStringLiteral("x-b3-traceid"), QStringLiteral("x-b3-spanid"), QStringLiteral("x-b3-sampled"),
            QStringLiteral("x-datadog-trace-id"), QStringLiteral("x-datadog-parent-id"),
            QStringLiteral("x-datadog-sampling-priority"), QStringLiteral("sw8"),
            QStringLiteral("uber-trace-id")};
        QStringList observedTraceHeaders;
        for (int index = 1; index < lines.size(); ++index) {
            const QByteArray line = lines.at(index).trimmed();
            const int separator = line.indexOf(':');
            if (separator <= 0) continue;
            const QString name = QString::fromLatin1(line.left(separator)).trimmed().toLower();
            if (!traceHeaderNames.contains(name)) continue;
            const QString value = QString::fromLatin1(line.mid(separator + 1)).trimmed();
            observedTraceHeaders.append(name + QStringLiteral(": ") + value);
        }
        if (observer_) observer_(parsed.path(), observedTraceHeaders);

        int statusCode = 200;
        QByteArray reason = "OK";
        QByteArray contentType = "application/json; charset=utf-8";
        QByteArray body;
        if (parsed.path() == QStringLiteral("/web")) {
            QFile html(QStringLiteral(":/qt_acceptance/web/index.html"));
            if (html.open(QIODevice::ReadOnly)) {
                body = html.readAll();
                body.replace("__RUN_ID__", runId_.toUtf8());
                body.replace("__SCROLL_PROBE__", environmentFlag("GUANCE_QT_ACCEPTANCE_SCROLL_PROBE", false) ? "true" : "false");
                contentType = "text/html; charset=utf-8";
            } else {
                statusCode = 500;
                reason = "Internal Server Error";
                body = "Unable to load embedded acceptance page.";
                contentType = "text/plain; charset=utf-8";
            }
        } else if (parsed.path() == QStringLiteral("/dataflux-rum.js")) {
            const QString bundlePath = qEnvironmentVariable("GUANCE_QT_ACCEPTANCE_BROWSER_RUM_SCRIPT",
                QApplication::applicationDirPath() + QStringLiteral("/dataflux-rum.js"));
            QFile bundle(bundlePath);
            contentType = "application/javascript; charset=utf-8";
            if (bundle.open(QIODevice::ReadOnly)) {
                body = bundle.readAll();
            } else {
                statusCode = 404;
                reason = "Not Found";
                body = "// Browser RUM bundle missing. See samples/QtAcceptance/README.md.\n";
            }
        } else if (parsed.path() == QStringLiteral("/favicon.ico") || parsed.path() == QStringLiteral("/policy-check")) {
            statusCode = 204;
            reason = "No Content";
        } else {
            QJsonObject response;
            response.insert(QStringLiteral("ok"), true);
            response.insert(QStringLiteral("path"), parsed.path());
            response.insert(QStringLiteral("acceptance_run_id"), runId_);
            response.insert(QStringLiteral("trace_headers"), QJsonArray::fromStringList(observedTraceHeaders));
            body = QJsonDocument(response).toJson(QJsonDocument::Compact);
        }

        QByteArray response = "HTTP/1.1 " + QByteArray::number(statusCode) + ' ' + reason + "\r\n";
        response += "Content-Type: " + contentType + "\r\n";
        response += "Cache-Control: no-store\r\n";
        response += "Connection: close\r\n";
        response += "Content-Length: " + QByteArray::number(body.size()) + "\r\n\r\n";
        response += body;
        socket->write(response);
        socket->disconnectFromHost();
    }

    QString runId_;
    QTcpServer server_;
    Observer observer_;
};

class AcceptanceRuntime final {
public:
    AcceptanceRuntime(OwnershipMode mode, QString runId)
        : mode_(mode), runId_(std::move(runId)), serviceName_(QStringLiteral("qt-acceptance-%1").arg(modeName(mode))) {
        config_.datakitUrl = runtimeSetting("GUANCE_RUM_DATAKIT_URL", "datakitUrl");
        config_.datawayUrl = qEnvironmentVariable("GUANCE_RUM_DATAWAY_URL");
        config_.clientToken = qEnvironmentVariable("GUANCE_RUM_CLIENT_TOKEN");
        config_.rumAppId = runtimeSetting("GUANCE_RUM_APP_ID", "rumAppId");
        config_.serviceName = serviceName_;
        config_.env = QStringLiteral("local");
        config_.version = QStringLiteral("qt-acceptance-1.0");
        config_.sessionReplayEnabled = true;
        config_.sessionReplaySampleRate = 1.0;
        config_.sampleRate = 1.0;
        config_.debug = environmentFlag("GUANCE_QT_ACCEPTANCE_DEBUG", false);
        config_.compressIntakeRequests = environmentFlag("GUANCE_QT_ACCEPTANCE_COMPRESS_INTAKE", true);
        config_.flushIntervalMs = 2'000;
    }

    ~AcceptanceRuntime() { shutdown(); }

    QStringList missingConfiguration() const {
        QStringList missing;
        if (config_.rumAppId.trimmed().isEmpty()) missing.append(QStringLiteral("GUANCE_RUM_APP_ID"));
        const bool datakitReady = !config_.datakitUrl.trimmed().isEmpty();
        const bool datawayReady = !config_.datawayUrl.trimmed().isEmpty() && !config_.clientToken.trimmed().isEmpty();
        if (!datakitReady && !datawayReady) {
            missing.append(QStringLiteral("GUANCE_RUM_DATAKIT_URL or GUANCE_RUM_DATAWAY_URL + GUANCE_RUM_CLIENT_TOKEN"));
        }
        return missing;
    }

    bool initialize(QString* result) {
        const QStringList missing = missingConfiguration();
        if (!missing.isEmpty()) {
            if (result != nullptr) {
                *result = QStringLiteral("SDK inactive; set: %1").arg(missing.join(QStringLiteral(", ")));
            }
            return false;
        }

        QString error;
        bool initialized = false;
        if (mode_ == OwnershipMode::standalone) {
            initialized = guance::qt::Sdk::instance().initialize(config_, &error);
            idempotentAttachVerified_ = initialized && guance::qt::Sdk::instance().ownsNativeHandle();
        } else {
            mixedHandle_ = createNativeHandle(serviceName_);
            if (mixedHandle_ != nullptr) {
                initialized = guance::qt::Sdk::instance().attach(mixedHandle_, &error);
                QString secondAttachError;
                idempotentAttachVerified_ = initialized &&
                    guance::qt::Sdk::instance().attach(mixedHandle_, &secondAttachError);
            }
        }
        if (result != nullptr) {
            *result = initialized
                ? QStringLiteral("SDK active; ownership=%1; repeated attach/ownership check=%2")
                      .arg(modeName(mode_), idempotentAttachVerified_ ? QStringLiteral("PASS") : QStringLiteral("FAIL"))
                : QStringLiteral("SDK initialization failed: %1").arg(error);
        }
        return initialized;
    }

    bool configureTelemetry(const QUrl& localBaseUrl, QString* result) {
        if (!guance::qt::Sdk::instance().isActive()) return false;

        auto& sdk = guance::qt::Sdk::instance();
        sdk.addGlobalContext(QStringLiteral("acceptance_run_id"), runId_);
        sdk.addGlobalContext(QStringLiteral("acceptance_mode"), modeName(mode_));
        sdk.addRumContext(QStringLiteral("acceptance_framework"), QStringLiteral("qt"));

        guance::qt::ResourceCollectionOptions resource;
        resource.allowedUrlPrefixes = QStringList{localBaseUrl.toString()};
        resource.redactedHeaderNames = QStringList{
            QStringLiteral("authorization"), QStringLiteral("cookie"), QStringLiteral("x-datakit-token")};
        sdk.configureResourceCollection(resource);

        guance::qt::TraceOptions trace;
        trace.enabled = true;
        trace.type = guance::qt::TraceType::traceparent;
        trace.serviceName = serviceName_;
        trace.allowedUrlPrefixes = QStringList{localBaseUrl.toString()};
        sdk.configureTrace(trace);

        guance::qt::LogOptions log;
        log.globalContext = {
            {QStringLiteral("acceptance_run_id"), runId_},
            {QStringLiteral("acceptance_mode"), modeName(mode_)}};
        sdk.configureLogging(log);

        guance::qt::WebEngineOptions emptyPolicy;
        guance::qt::WebEngineInstrumentation::configure(emptyPolicy);
        QWebEnginePage policyProbe;
        policyProbe.setUrl(localBaseUrl.resolved(QUrl(QStringLiteral("/policy-check"))));
        defaultWebPolicyRejected_ = !guance::qt::WebEngineInstrumentation::attach(&policyProbe);
        guance::qt::WebEngineInstrumentation::detach(&policyProbe);

        guance::qt::WebEngineOptions web;
        web.allowedHosts = QStringList{
            QStringLiteral("127.0.0.1"), QStringLiteral("localhost"), QStringLiteral("*.localhost")};
        web.deniedHosts = QStringList{QStringLiteral("denied.localhost")};
        web.sessionReplayEnabled = true;
        web.shouldAttach = [](const QUrl& url) {
            const QString host = url.host().toLower();
            return url.scheme() == QStringLiteral("http") &&
                (host == QStringLiteral("127.0.0.1") || host == QStringLiteral("localhost") ||
                 host.endsWith(QStringLiteral(".localhost")));
        };
        guance::qt::WebEngineInstrumentation::configure(web);

        automaticOptions_.replay.snapshotIntervalMs = 2'000;
        automaticOptions_.replay.privacy.text = guance::qt::ReplayTextPrivacy::allow;
        automaticOptions_.replay.privacy.touch = guance::qt::ReplayTouchPrivacy::show;
        automaticOptions_.replay.privacy.image = guance::qt::ReplayImagePrivacy::maskNone;
        QString error;
        const bool enabled = sdk.enableAutomaticInstrumentation(automaticOptions_, &error);
        if (result != nullptr) {
            *result = QStringLiteral("automatic instrumentation=%1; default empty WebEngine policy rejection=%2%3")
                .arg(enabled ? QStringLiteral("enabled") : QStringLiteral("failed"),
                     defaultWebPolicyRejected_ ? QStringLiteral("PASS") : QStringLiteral("FAIL"),
                     error.isEmpty() ? QString() : QStringLiteral("; error=") + error);
        }
        return enabled;
    }

    QString detachDirectActionAndReattach() {
        if (mode_ != OwnershipMode::mixed || mixedHandle_ == nullptr) {
            return QStringLiteral("Mixed ownership probe is only available in --mode mixed.");
        }
        guance_sdk_diagnostics before{};
        guance_sdk_diagnostics after{};
        guance_sdk_get_diagnostics(mixedHandle_, &before);
        guance::qt::Sdk::instance().detach();
        const QByteArray actionName = QStringLiteral("%1-direct-after-detach").arg(runId_).toUtf8();
        guance_rum_add_action(mixedHandle_, actionName.constData(), "custom", 0);
        guance_sdk_flush(mixedHandle_);
        guance_sdk_get_diagnostics(mixedHandle_, &after);
        QString error;
        const bool attached = guance::qt::Sdk::instance().attach(mixedHandle_, &error);
        QString automaticError;
        const bool automatic = attached &&
            guance::qt::Sdk::instance().enableAutomaticInstrumentation(automaticOptions_, &automaticError);
        return QStringLiteral("detach/direct C++ Action/re-attach: handle delta=%1, attach=%2, automatic=%3%4")
            .arg(after.rum_events_enqueued - before.rum_events_enqueued)
            .arg(attached ? QStringLiteral("PASS") : QStringLiteral("FAIL"))
            .arg(automatic ? QStringLiteral("PASS") : QStringLiteral("FAIL"))
            .arg(error.isEmpty() && automaticError.isEmpty()
                     ? QString()
                     : QStringLiteral("; ") + error + automaticError);
    }

    bool reenableAutomatic(QString* error) {
        return guance::qt::Sdk::instance().enableAutomaticInstrumentation(automaticOptions_, error);
    }

    void shutdown() {
        if (shutdown_) return;
        shutdown_ = true;
        auto& sdk = guance::qt::Sdk::instance();
        if (sdk.isActive()) sdk.flush();
        if (mode_ == OwnershipMode::standalone) {
            sdk.shutdown();
        } else if (mixedHandle_ != nullptr) {
            if (sdk.nativeHandle() == mixedHandle_) sdk.detach();
            guance_sdk_flush(mixedHandle_);
            guance_sdk_shutdown(mixedHandle_);
            mixedHandle_ = nullptr;
        }
    }

    OwnershipMode mode() const { return mode_; }
    QString runId() const { return runId_; }
    QString serviceName() const { return serviceName_; }
    bool compressionEnabled() const { return config_.compressIntakeRequests; }
    bool defaultWebPolicyRejected() const { return defaultWebPolicyRejected_; }

private:
    guance_sdk_handle createNativeHandle(const QString& serviceName) const {
        const QByteArray datakit = config_.datakitUrl.toUtf8();
        const QByteArray dataway = config_.datawayUrl.toUtf8();
        const QByteArray token = config_.clientToken.toUtf8();
        const QByteArray appId = config_.rumAppId.toUtf8();
        const QByteArray service = serviceName.toUtf8();
        const QByteArray environment = config_.env.toUtf8();
        const QByteArray version = config_.version.toUtf8();
        guance_sdk_config native{};
        guance_sdk_config_init(&native);
        native.datakit_url = datakit.isEmpty() ? nullptr : datakit.constData();
        native.dataway_url = dataway.isEmpty() ? nullptr : dataway.constData();
        native.client_token = token.isEmpty() ? nullptr : token.constData();
        native.rum_app_id = appId.isEmpty() ? nullptr : appId.constData();
        native.service_name = service.constData();
        native.env = environment.constData();
        native.version = version.constData();
        native.sample_rate = 1.0;
        native.session_replay_enabled = 1;
        native.session_replay_sample_rate = 1.0;
        native.debug = config_.debug ? 1 : 0;
        native.compress_intake_requests = config_.compressIntakeRequests ? 1 : 0;
        native.flush_interval_ms = config_.flushIntervalMs;
        return guance_sdk_init(&native);
    }

    OwnershipMode mode_;
    QString runId_;
    QString serviceName_;
    guance::qt::Config config_;
    guance::qt::AutomaticInstrumentationOptions automaticOptions_;
    guance_sdk_handle mixedHandle_ = nullptr;
    bool idempotentAttachVerified_ = false;
    bool defaultWebPolicyRejected_ = false;
    bool shutdown_ = false;
};

class AcceptanceWindow final : public QMainWindow {
public:
    AcceptanceWindow(
        AcceptanceRuntime& runtime,
        LocalAcceptanceServer& server,
        QString initializationStatus,
        QString instrumentationStatus)
        : runtime_(runtime), server_(server), secretMarker_(QStringLiteral("synthetic-qt-secret-%1").arg(runtime.runId())) {
        setWindowTitle(QStringLiteral("Guance Qt acceptance - %1").arg(modeName(runtime.mode())));
        resize(1120, 820);
        if (environmentFlag("GUANCE_QT_ACCEPTANCE_VISUAL_PROBE", false)) {
            auto colors = palette();
            colors.setColor(QPalette::Window, QColor(0x12, 0x34, 0x56));
            colors.setColor(QPalette::WindowText, QColor(0xf0, 0xe0, 0xd0));
            setPalette(colors);
            setAutoFillBackground(true);
        }

        auto* central = new QWidget(this);
        auto* layout = new QVBoxLayout(central);
        tabs_ = new QTabWidget(central);
        layout->addWidget(tabs_, 1);
        status_ = new QPlainTextEdit(central);
        status_->setReadOnly(true);
        status_->setMaximumBlockCount(400);
        status_->setMaximumHeight(150);
        layout->addWidget(status_);
        setCentralWidget(central);

        addOverviewTab(std::move(initializationStatus), std::move(instrumentationStatus));
        addWidgetsTab();
        addQmlTab();
        addNetworkTab();
        if (!environmentFlag("GUANCE_QT_ACCEPTANCE_NATIVE_ONLY", false)) addWebEngineTab();
        addDiagnosticsTab();
        auto* catalog = createControlCatalogPage(tabs_);
        tabs_->addTab(catalog, QStringLiteral("Control Catalog"));
        tabs_->setCurrentWidget(catalog);
        if (environmentFlag("GUANCE_QT_ACCEPTANCE_SCROLL_PROBE", false)) addScrollTab();

        QPointer<AcceptanceWindow> guard(this);
        server_.setObserver([guard](const QString& path, const QStringList& traceHeaders) {
            if (guard == nullptr) return;
            guard->appendStatus(QStringLiteral("Local HTTP %1; trace headers: %2")
                .arg(path, traceHeaders.isEmpty() ? QStringLiteral("NONE") : traceHeaders.join(QStringLiteral(" | "))));
        });

        connect(&diagnosticTimer_, &QTimer::timeout, this, [this]() { refreshDiagnostics(); });
        diagnosticTimer_.setInterval(2'000);
        diagnosticTimer_.start();
    }

    ~AcceptanceWindow() override {
        acceptanceCheckpoint("acceptance window destructor entered");
        server_.setObserver({});
        if (qmlWindow_ != nullptr) delete qmlWindow_.data();
        acceptanceCheckpoint("acceptance window destructor body finished");
    }

    void runVisualProbe() {
        tabs_->setCurrentIndex(1);
        move(80, 80);
        resize(1120, 820);
        raise();
        activateWindow();
        appendStatus(QStringLiteral("Visual probe: Widgets 1120x820 at 80,80."));
        QTimer::singleShot(500, this, [this]() {
            recordVisualCheckpoint(QStringLiteral("qt_widgets"), QSize(1120, 820), size(), devicePixelRatioF());
            guance::qt::WidgetsInstrumentation::captureSnapshot(this);
        });
        QTimer::singleShot(2'000, this, [this]() {
            move(240, 160);
            resize(960, 700);
            guance::qt::WidgetsInstrumentation::captureSnapshot(this);
            appendStatus(QStringLiteral("Visual probe: Widgets 960x700 at 240,160."));
            QTimer::singleShot(500, this, [this]() {
                recordVisualCheckpoint(QStringLiteral("qt_widgets"), QSize(960, 700), size(), devicePixelRatioF());
                guance::qt::WidgetsInstrumentation::captureSnapshot(this);
            });
        });
        QTimer::singleShot(4'000, this, [this]() {
            openQmlWindow();
            if (qmlWindow_ != nullptr) {
                qmlWindow_->setPosition(360, 200);
                qmlWindow_->resize(620, 520);
                qmlWindow_->raise();
                qmlWindow_->requestActivate();
            }
            appendStatus(QStringLiteral("Visual probe: QML 620x520 at 360,200."));
            QTimer::singleShot(500, this, [this]() {
                if (qmlWindow_ == nullptr) return;
                recordVisualCheckpoint(QStringLiteral("qt_qml"), QSize(620, 520), qmlWindow_->size(), qmlWindow_->devicePixelRatio());
                guance::qt::QmlInstrumentation::captureSnapshot(qmlWindow_.data());
            });
        });
        QTimer::singleShot(6'000, this, [this]() {
            if (qmlWindow_ != nullptr) {
                qmlWindow_->resize(760, 600);
                guance::qt::QmlInstrumentation::captureSnapshot(qmlWindow_.data());
            }
            appendStatus(QStringLiteral("Visual probe: QML 760x600."));
            QTimer::singleShot(500, this, [this]() {
                if (qmlWindow_ == nullptr) return;
                recordVisualCheckpoint(QStringLiteral("qt_qml"), QSize(760, 600), qmlWindow_->size(), qmlWindow_->devicePixelRatio());
                guance::qt::QmlInstrumentation::captureSnapshot(qmlWindow_.data());
            });
        });
        QTimer::singleShot(8'000, this, [this]() {
            raise();
            activateWindow();
            guance::qt::WidgetsInstrumentation::captureSnapshot(this);
            appendStatus(QStringLiteral("Visual probe: switched back to Widgets."));
        });
        QTimer::singleShot(10'000, this, []() { guance::qt::Sdk::instance().flush(); });
    }

    void runAutomatedScenario() {
        auto& sdk = guance::qt::Sdk::instance();
        if (!sdk.isActive()) {
            appendStatus(QStringLiteral("Autorun skipped because SDK is inactive."));
            return;
        }

        appendStatus(QStringLiteral("Autorun acceptance scenario started."));
        sdk.setUser(QStringLiteral("acceptance-user-%1").arg(runtime_.runId()));
        sdk.startView(runtime_.runId() + QStringLiteral("-autorun-view"));
        sdk.addAction(runtime_.runId() + QStringLiteral("-autorun-action"), QStringLiteral("custom"), 0);
        sdk.addError(
            QStringLiteral("QtAcceptance::autorun"),
            QStringLiteral("Synthetic autorun error %1").arg(runtime_.runId()),
            QStringLiteral("AcceptanceAutorunError"));
        sdk.addLongTask(650, QStringLiteral("QtAcceptance::autorunLongTask"));
        sdk.addLog(
            QStringLiteral("Qt acceptance autorun %1").arg(runtime_.runId()),
            QStringLiteral("info"),
            {{QStringLiteral("acceptance_run_id"), runtime_.runId()},
             {QStringLiteral("acceptance_scenario"), QStringLiteral("autorun")}});
        issueRequest(guanceManager_, server_.apiUrl(QStringLiteral("autorun-explicit-manager")), QStringLiteral("autorun explicit manager"));
        issueRequest(plainManager_, server_.apiUrl(QStringLiteral("autorun-ordinary-manager")), QStringLiteral("autorun ordinary manager"));
        openQmlWindow();
        guance::qt::WidgetsInstrumentation::captureSnapshot(this);
        if (runtime_.mode() == OwnershipMode::mixed) {
            appendStatus(runtime_.detachDirectActionAndReattach());
        }

        QTimer::singleShot(2'000, this, [this]() {
            if (qmlWindow_ != nullptr) guance::qt::QmlInstrumentation::captureSnapshot(qmlWindow_.data());
            if (webTab_) {
                tabs_->setCurrentWidget(webTab_);
                runAutomatedWebProbe(40);
            }
        });

        QTimer::singleShot(6'000, this, [this]() {
            auto& sdk = guance::qt::Sdk::instance();
            sdk.stopView();
            sdk.flush();
            refreshDiagnostics();
            const QByteArray diagnostics = QJsonDocument(QJsonObject::fromVariantMap(diagnosticValues()))
                                               .toJson(QJsonDocument::Compact);
            std::fprintf(stderr, "[QtAcceptance] AUTORUN_DIAGNOSTICS=%s\n", diagnostics.constData());
            std::fflush(stderr);
            appendStatus(QStringLiteral("Autorun acceptance scenario flushed."));
        });
    }

    void runWebScenario() {
        if (!webTab_) return;
        tabs_->setCurrentWidget(webTab_);
        raise();
        activateWindow();
        runAutomatedWebProbe(40);
    }

    void runAutomatedWebProbe(int attemptsLeft) {
        QPointer<AcceptanceWindow> guard(this);
        webView_->page()->runJavaScript(QStringLiteral(
            "Boolean(document.getElementById('fallback-action') && "
            "window.qtWebAcceptance && window.qtWebAcceptance.ready)"),
            [guard, attemptsLeft](const QVariant& ready) {
                if (!guard) return;
                if (!ready.toBool()) {
                    if (attemptsLeft <= 0) {
                        guard->appendStatus(QStringLiteral("Autorun WebEngine readiness: FAIL (timeout)"));
                        return;
                    }
                    QTimer::singleShot(250, guard.data(), [guard, attemptsLeft]() {
                        if (guard) guard->runAutomatedWebProbe(attemptsLeft - 1);
                    });
                    return;
                }
                guard->webView_->page()->runJavaScript(QStringLiteral(
                    "window.qtWebAcceptance.run();"));
                QTimer::singleShot(750, guard.data(), [guard]() {
                    if (!guard) return;
                    guard->webView_->page()->runJavaScript(QStringLiteral(
                    "JSON.stringify((() => {const r=document.getElementById('fallback-action').getBoundingClientRect();"
                    "const v=window.visualViewport;"
                    "return {devicePixelRatio:devicePixelRatio,width:v?v.width*v.scale:innerWidth,"
                    "height:v?v.height*v.scale:innerHeight,outerWidth:innerWidth,outerHeight:innerHeight,"
                    "button:{x:r.x,y:r.y,width:r.width,height:r.height}};})())"),
                    [guard](const QVariant& value) {
                        if (!guard) return;
                        guard->webDpiMetrics_ = QJsonDocument::fromJson(value.toString().toUtf8()).object().toVariantMap();
                    });
                });
                guard->appendStatus(QStringLiteral("Autorun WebEngine readiness: PASS; real Browser RUM recording probes requested."));
            });
    }

protected:
    void closeEvent(QCloseEvent* event) override {
        acceptanceCheckpoint("close event entered");
        if (guance::qt::Sdk::instance().isActive()) guance::qt::Sdk::instance().flush();
        acceptanceCheckpoint("close event flush finished");
        refreshDiagnostics();
        const QByteArray finalDiagnostics = QJsonDocument(QJsonObject::fromVariantMap(diagnosticValues()))
                                               .toJson(QJsonDocument::Compact);
        std::fprintf(stderr, "[QtAcceptance] FINAL_DIAGNOSTICS=%s\n", finalDiagnostics.constData());
        std::fflush(stderr);
        // This independent top-level window otherwise keeps application.exec() alive.
        if (qmlWindow_ != nullptr) qmlWindow_->close();
        QMainWindow::closeEvent(event);
    }

private:
    void addScrollTab() {
        auto* tab = new QWidget(tabs_);
        auto* layout = new QVBoxLayout(tab);
        layout->addWidget(new QLabel(QStringLiteral("Continuous scroll: down, pause, continue, then reverse. Replay must retain intermediate positions."), tab));
        auto* area = new QScrollArea(tab);
        area->setObjectName(QStringLiteral("continuousScrollArea"));
        area->setWidgetResizable(true);
        auto* content = new QWidget(area);
        auto* rows = new QVBoxLayout(content);
        for (int i = 0; i < 40; ++i) {
            auto* row = new QLabel(QStringLiteral("Continuous scroll row %1").arg(i + 1), content);
            row->setFixedHeight(80);
            row->setAutoFillBackground(true);
            auto colors = row->palette();
            colors.setColor(QPalette::Window, i % 2 ? QColor("#dbeafe") : QColor("#dcfce7"));
            colors.setColor(QPalette::WindowText, QColor("#172033"));
            row->setPalette(colors);
            rows->addWidget(row);
        }
        area->setWidget(content);
        layout->addWidget(area, 1);
        auto* animation = new QPropertyAnimation(area->verticalScrollBar(), "value", area);
        animation->setDuration(std::clamp(qEnvironmentVariableIntValue("GUANCE_QT_ACCEPTANCE_SCROLL_DURATION_MS") > 0
            ? qEnvironmentVariableIntValue("GUANCE_QT_ACCEPTANCE_SCROLL_DURATION_MS") : 1500, 300, 30000));
        animation->setEasingCurve(QEasingCurve::InOutQuad);
        auto* navigation = new QHBoxLayout();
        for (const int direction : {1, -1}) {
            navigation->addWidget(button(direction > 0 ? QStringLiteral("Smooth scroll down") : QStringLiteral("Smooth scroll up"),
                [area, animation, direction]() {
                    animation->stop();
                    const auto* bar = area->verticalScrollBar();
                    animation->setStartValue(bar->value());
                    animation->setEndValue(std::clamp(bar->value() + direction * area->viewport()->height() * 2, bar->minimum(), bar->maximum()));
                    animation->start();
                }, tab));
        }
        navigation->addWidget(button(QStringLiteral("Pause scroll"), [animation]() { animation->pause(); }, tab));
        navigation->addWidget(button(QStringLiteral("Continue scroll"), [animation]() { animation->resume(); }, tab));
        layout->addLayout(navigation);
        connect(area->verticalScrollBar(), &QScrollBar::valueChanged, this, [this, area](int y) {
            if (scrollSamples_.size() >= 4000) return;
            scrollSamples_.append(QVariantMap{
                {QStringLiteral("timestamp"), QDateTime::currentMSecsSinceEpoch()},
                {QStringLiteral("y"), y},
                {QStringLiteral("viewportHeight"), area->viewport()->height()},
                {QStringLiteral("contentHeight"), area->widget()->height()}});
        });
        const int index = tabs_->addTab(tab, QStringLiteral("Continuous scroll"));
        tabs_->setCurrentIndex(index);
    }

    void recordVisualCheckpoint(const QString& source, const QSize& requested, const QSize& actual, qreal dpr) {
        visualCheckpoints_.append(QVariantMap{
            {QStringLiteral("source"), source}, {QStringLiteral("timestamp"), QDateTime::currentMSecsSinceEpoch()},
            {QStringLiteral("requestedWidth"), requested.width()}, {QStringLiteral("requestedHeight"), requested.height()},
            {QStringLiteral("width"), actual.width()}, {QStringLiteral("height"), actual.height()},
            {QStringLiteral("devicePixelRatio"), dpr}});
    }

    void appendStatus(const QString& message) {
        if (environmentFlag("GUANCE_QT_ACCEPTANCE_DEBUG", false)) {
            std::fprintf(stderr, "[QtAcceptance] STATUS=%s\n", qPrintable(message));
            std::fflush(stderr);
        }
        status_->appendPlainText(
            QStringLiteral("[%1] %2").arg(QDateTime::currentDateTime().toString(QStringLiteral("HH:mm:ss.zzz")), message));
    }

    QPushButton* button(const QString& text, const std::function<void()>& action, QWidget* parent) {
        auto* value = new QPushButton(text, parent);
        connect(value, &QPushButton::clicked, this, [action]() { action(); });
        return value;
    }

    void addOverviewTab(QString initializationStatus, QString instrumentationStatus) {
        auto* tab = new QWidget(tabs_);
        auto* layout = new QVBoxLayout(tab);
        auto* form = new QFormLayout();
        form->addRow(QStringLiteral("Run ID"), new QLabel(runtime_.runId(), tab));
        form->addRow(QStringLiteral("Service"), new QLabel(runtime_.serviceName(), tab));
        form->addRow(QStringLiteral("Ownership"), new QLabel(modeName(runtime_.mode()), tab));
        form->addRow(QStringLiteral("Intake compression"), new QLabel(runtime_.compressionEnabled() ? QStringLiteral("enabled") : QStringLiteral("disabled (diagnostic only)"), tab));
        form->addRow(QStringLiteral("Local server"), new QLabel(server_.baseUrl().toString(), tab));
        form->addRow(QStringLiteral("SDK initialization"), new QLabel(initializationStatus, tab));
        form->addRow(QStringLiteral("Instrumentation"), new QLabel(instrumentationStatus, tab));
        layout->addLayout(form);

        auto* controls = new QHBoxLayout();
        controls->addWidget(button(QStringLiteral("Set fake user"), [this]() {
            guance::qt::Sdk::instance().setUser(QStringLiteral("acceptance-user-%1").arg(runtime_.runId()));
            appendStatus(QStringLiteral("Fake user context set."));
        }, tab));
        controls->addWidget(button(QStringLiteral("Clear fake user"), [this]() {
            guance::qt::Sdk::instance().clearUser();
            appendStatus(QStringLiteral("User context cleared."));
        }, tab));
        controls->addWidget(button(QStringLiteral("Start explicit View"), [this]() {
            guance::qt::Sdk::instance().startView(runtime_.runId() + QStringLiteral("-widgets-explicit"));
            appendStatus(QStringLiteral("Explicit Widgets View started."));
        }, tab));
        controls->addWidget(button(QStringLiteral("Stop View"), [this]() {
            guance::qt::Sdk::instance().stopView();
            appendStatus(QStringLiteral("Active View stopped."));
        }, tab));
        controls->addWidget(button(QStringLiteral("Flush"), [this]() {
            guance::qt::Sdk::instance().flush();
            refreshDiagnostics();
            appendStatus(QStringLiteral("Synchronous flush completed."));
        }, tab));
        layout->addLayout(controls);

        if (runtime_.mode() == OwnershipMode::mixed) {
            layout->addWidget(button(QStringLiteral("Mixed: detach, direct C++ Action, re-attach"), [this]() {
                appendStatus(runtime_.detachDirectActionAndReattach());
            }, tab));
        }

        auto* guidance = new QLabel(
            QStringLiteral("Use only synthetic identities and text. Credentials are read from process environment variables and are never displayed."),
            tab);
        guidance->setWordWrap(true);
        layout->addWidget(guidance);
        layout->addStretch();
        tabs_->addTab(tab, QStringLiteral("Overview"));
        appendStatus(initializationStatus);
        appendStatus(instrumentationStatus);
    }

    void addWidgetsTab() {
        auto* tab = new QWidget(tabs_);
        auto* layout = new QVBoxLayout(tab);
        layout->addWidget(new QLabel(QStringLiteral("Edit this synthetic value and check it in Replay."), tab));
        auto* input = new QLineEdit(secretMarker_, tab);
        input->setObjectName(QStringLiteral("acceptancePrivateInput"));
        layout->addWidget(input);

        auto* image = new QLabel(tab);
        QPixmap pixmap(640, 180);
        pixmap.fill(QColor(QStringLiteral("#4f46e5")));
        QPainter painter(&pixmap);
        painter.setPen(Qt::white);
        painter.setFont(QFont(QStringLiteral("Segoe UI"), 18, QFont::Bold));
        painter.drawText(pixmap.rect(), Qt::AlignCenter, QStringLiteral("Synthetic image for Replay"));
        image->setPixmap(pixmap.scaledToWidth(520, Qt::SmoothTransformation));
        layout->addWidget(image);

        auto* controls = new QHBoxLayout();
        controls->addWidget(button(QStringLiteral("Record explicit Action"), [this]() {
            guance::qt::Sdk::instance().addAction(runtime_.runId() + QStringLiteral("-widgets-action"), QStringLiteral("custom"), 0);
            appendStatus(QStringLiteral("Explicit Widgets Action recorded."));
        }, tab));
        controls->addWidget(button(QStringLiteral("Record Error"), [this]() {
            guance::qt::Sdk::instance().addError(
                QStringLiteral("QtAcceptance::manual"),
                QStringLiteral("Synthetic Widgets acceptance error %1").arg(runtime_.runId()),
                QStringLiteral("AcceptanceWidgetsError"));
            appendStatus(QStringLiteral("Synthetic Error recorded."));
        }, tab));
        controls->addWidget(button(QStringLiteral("Record Long Task"), [this]() {
            guance::qt::Sdk::instance().addLongTask(650, QStringLiteral("QtAcceptance::manualLongTask"));
            appendStatus(QStringLiteral("Explicit Long Task recorded."));
        }, tab));
        controls->addWidget(button(QStringLiteral("Block UI 650 ms"), [this]() {
            QThread::msleep(650);
            appendStatus(QStringLiteral("UI thread blocked for 650 ms; automatic Long Task should be recorded."));
        }, tab));
        layout->addLayout(controls);
        layout->addWidget(button(QStringLiteral("Capture Widgets Replay snapshot"), [this]() {
            guance::qt::WidgetsInstrumentation::captureSnapshot(this);
            appendStatus(QStringLiteral("Widgets Replay snapshot requested."));
        }, tab));
        layout->addStretch();
        tabs_->addTab(tab, QStringLiteral("Widgets"));
    }

    void addQmlTab() {
        auto* tab = new QWidget(tabs_);
        auto* layout = new QVBoxLayout(tab);
        auto* explanation = new QLabel(
            QStringLiteral("Open a top-level QQuickView. The QML page exposes explicit View, Action, Log, Error, user and flush controls."),
            tab);
        explanation->setWordWrap(true);
        layout->addWidget(explanation);
        layout->addWidget(button(QStringLiteral("Open Qt Quick acceptance window"), [this]() { openQmlWindow(); }, tab));
        layout->addWidget(button(QStringLiteral("Capture Qt Quick Replay snapshot"), [this]() {
            if (qmlWindow_ != nullptr) {
                guance::qt::QmlInstrumentation::captureSnapshot(qmlWindow_.data());
                appendStatus(QStringLiteral("Qt Quick Replay snapshot requested."));
            }
        }, tab));
        layout->addStretch();
        tabs_->addTab(tab, QStringLiteral("Qt Quick / QML"));
    }

    void openQmlWindow() {
        if (qmlWindow_ != nullptr) {
            qmlWindow_->show();
            qmlWindow_->raise();
            qmlWindow_->requestActivate();
            return;
        }
        auto* view = new QQuickView();
        qmlWindow_ = view;
        view->setTitle(QStringLiteral("Guance Qt Quick acceptance - %1").arg(runtime_.runId()));
        view->setResizeMode(QQuickView::SizeRootObjectToView);
        setAcceptancePhotoSources(view->rootContext());
        view->rootContext()->setContextProperty(QStringLiteral("acceptanceRunId"), runtime_.runId());
        view->rootContext()->setContextProperty(QStringLiteral("acceptanceSecretMarker"), secretMarker_);
        view->rootContext()->setContextProperty(QStringLiteral("acceptanceVisualProbe"),
            environmentFlag("GUANCE_QT_ACCEPTANCE_VISUAL_PROBE", false));
        view->rootContext()->setContextProperty(QStringLiteral("acceptanceScrollProbe"),
            environmentFlag("GUANCE_QT_ACCEPTANCE_SCROLL_PROBE", false));
        view->rootContext()->setContextProperty(QStringLiteral("acceptanceScrollDuration"),
            std::clamp(qEnvironmentVariableIntValue("GUANCE_QT_ACCEPTANCE_SCROLL_DURATION_MS") > 0
                ? qEnvironmentVariableIntValue("GUANCE_QT_ACCEPTANCE_SCROLL_DURATION_MS") : 1500, 300, 30000));
        connect(view, &QQuickView::statusChanged, this, [this, view](QQuickView::Status status) {
            if (status == QQuickView::Ready) {
                appendStatus(QStringLiteral("Qt Quick acceptance window loaded."));
            } else if (status == QQuickView::Error) {
                QStringList errors;
                for (const QQmlError& error : view->errors()) errors.append(error.toString());
                appendStatus(QStringLiteral("Qt Quick load failed: %1").arg(errors.join(QStringLiteral(" | "))));
            }
        });
        connect(view, &QObject::destroyed, this, [this]() { qmlWindow_.clear(); });
        view->setSource(QUrl(QStringLiteral("qrc:/qt_acceptance/Acceptance.qml")));
        view->show();
    }

    void addNetworkTab() {
        auto* tab = new QWidget(tabs_);
        auto* layout = new QVBoxLayout(tab);
        auto* explanation = new QLabel(
            QStringLiteral("The explicit manager must inject traceparent before send. The ordinary manager is post-send best effort and only needs to create a Resource."),
            tab);
        explanation->setWordWrap(true);
        layout->addWidget(explanation);
        guanceManager_ = new guance::qt::GuanceNetworkAccessManager(this);
        plainManager_ = new QNetworkAccessManager(this);
        layout->addWidget(button(QStringLiteral("GET with GuanceNetworkAccessManager"), [this]() {
            issueRequest(guanceManager_, server_.apiUrl(QStringLiteral("explicit-manager")), QStringLiteral("explicit manager"));
        }, tab));
        layout->addWidget(button(QStringLiteral("GET with ordinary QNetworkAccessManager"), [this]() {
            issueRequest(plainManager_, server_.apiUrl(QStringLiteral("ordinary-manager")), QStringLiteral("ordinary manager"));
        }, tab));
        layout->addStretch();
        tabs_->addTab(tab, QStringLiteral("Network"));
    }

    void issueRequest(QNetworkAccessManager* manager, const QUrl& url, const QString& label) {
        QNetworkReply* reply = manager->get(QNetworkRequest(url));
        connect(reply, &QNetworkReply::finished, this, [this, reply, label]() {
            const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
            appendStatus(QStringLiteral("%1 finished: HTTP %2, bytes=%3, error=%4")
                .arg(label)
                .arg(status)
                .arg(reply->bytesAvailable())
                .arg(reply->error() == QNetworkReply::NoError ? QStringLiteral("none") : reply->errorString()));
            reply->deleteLater();
        });
    }

    void addWebEngineTab() {
        webTab_ = new QWidget(tabs_);
        tabs_->addTab(webTab_, QStringLiteral("WebEngine"));
        connect(tabs_, &QTabWidget::currentChanged, this, [this](int index) {
            if (tabs_->widget(index) == webTab_ && !webView_) populateWebEngineTab(webTab_);
        });
    }

    void populateWebEngineTab(QWidget* tab) {
        auto* layout = new QVBoxLayout(tab);
        auto* controls = new QHBoxLayout();
        controls->addWidget(button(QStringLiteral("Explicit attach (pin)"), [this]() {
            const bool attached = guance::qt::WebEngineInstrumentation::attach(webView_->page());
            appendStatus(QStringLiteral("Explicit WebEngine attach: %1").arg(attached ? QStringLiteral("PASS") : QStringLiteral("FAIL")));
        }, tab));
        controls->addWidget(button(QStringLiteral("Disable automatic"), [this]() {
            guance::qt::Sdk::instance().disableAutomaticInstrumentation();
            appendStatus(QStringLiteral("Automatic instrumentation disabled; current page attached=%1")
                .arg(guance::qt::WebEngineInstrumentation::isAttached(webView_->page()) ? QStringLiteral("yes") : QStringLiteral("no")));
        }, tab));
        controls->addWidget(button(QStringLiteral("Re-enable automatic"), [this]() {
            QString error;
            const bool enabled = runtime_.reenableAutomatic(&error);
            appendStatus(QStringLiteral("Automatic instrumentation re-enabled=%1%2")
                .arg(enabled ? QStringLiteral("yes") : QStringLiteral("no"),
                     error.isEmpty() ? QString() : QStringLiteral("; ") + error));
        }, tab));
        controls->addWidget(button(QStringLiteral("Explicit detach"), [this]() {
            guance::qt::WebEngineInstrumentation::detach(webView_->page());
            appendStatus(QStringLiteral("WebEngine page explicitly detached."));
        }, tab));
        controls->addWidget(button(QStringLiteral("Test deny host"), [this]() {
            auto* denied = new QWebEnginePage(this);
            denied->setUrl(QUrl(QStringLiteral("http://denied.localhost/acceptance")));
            const bool rejected = !guance::qt::WebEngineInstrumentation::attach(denied);
            guance::qt::WebEngineInstrumentation::detach(denied);
            denied->deleteLater();
            appendStatus(QStringLiteral("Denied-host explicit attach rejection: %1")
                .arg(rejected ? QStringLiteral("PASS") : QStringLiteral("FAIL")));
        }, tab));
        layout->addLayout(controls);

        webView_ = new QWebEngineView(tab);
        webView_->setMinimumHeight(500);
        connect(webView_, &QWebEngineView::loadFinished, this, [this](bool ok) {
            appendStatus(QStringLiteral("WebEngine page load=%1; automatically attached=%2")
                .arg(ok ? QStringLiteral("PASS") : QStringLiteral("FAIL"),
                     guance::qt::WebEngineInstrumentation::isAttached(webView_->page()) ? QStringLiteral("yes") : QStringLiteral("no")));
        });
        layout->addWidget(webView_, 1);
        webView_->setUrl(server_.webUrl());
    }

    void addDiagnosticsTab() {
        auto* tab = new QWidget(tabs_);
        auto* layout = new QVBoxLayout(tab);
        auto* controls = new QHBoxLayout();
        controls->addWidget(button(QStringLiteral("Refresh diagnostics"), [this]() { refreshDiagnostics(); }, tab));
        controls->addWidget(button(QStringLiteral("Flush then refresh"), [this]() {
            guance::qt::Sdk::instance().flush();
            refreshDiagnostics();
        }, tab));
        layout->addLayout(controls);
        diagnostics_ = new QPlainTextEdit(tab);
        diagnostics_->setReadOnly(true);
        layout->addWidget(diagnostics_, 1);
        tabs_->addTab(tab, QStringLiteral("Diagnostics"));
        refreshDiagnostics();
    }

    void refreshDiagnostics() {
        if (diagnostics_ == nullptr) return;
        if (environmentFlag("GUANCE_QT_ACCEPTANCE_SCROLL_PROBE", false) && webView_ != nullptr) {
            QPointer<AcceptanceWindow> guard(this);
            webView_->page()->runJavaScript(QStringLiteral("JSON.stringify(window.qtWebAcceptance && window.qtWebAcceptance.scrollSamples || [])"),
                [guard](const QVariant& value) {
                    if (guard) guard->webScrollSamples_ = QJsonDocument::fromJson(value.toString().toUtf8()).array().toVariantList();
                });
        }
        diagnostics_->setPlainText(QString::fromUtf8(jsonForDisplay(diagnosticValues())));
    }

    QVariantMap diagnosticValues() const {
        QVariantMap values;
        values.insert(QStringLiteral("qtVersion"), QString::fromLatin1(qVersion()));
        values.insert(QStringLiteral("requestedScaleFactor"), qEnvironmentVariable("QT_SCALE_FACTOR"));
        values.insert(QStringLiteral("visualCheckpoints"), visualCheckpoints_);
        values.insert(QStringLiteral("webDpi"), webDpiMetrics_);
        values.insert(QStringLiteral("widgetsScroll"), scrollSamples_);
        values.insert(QStringLiteral("webScroll"), webScrollSamples_);
        if (qmlWindow_ != nullptr && qmlWindow_->rootObject() != nullptr) {
            values.insert(QStringLiteral("qmlScroll"), qmlWindow_->rootObject()->property("scrollSamples").value<QJSValue>().toVariant());
        }
        values.insert(QStringLiteral("widgetsDpi"), QVariantMap{
            {QStringLiteral("width"), width()}, {QStringLiteral("height"), height()},
            {QStringLiteral("devicePixelRatio"), devicePixelRatioF()},
            {QStringLiteral("screen"), screen() != nullptr ? screen()->name() : QString()}});
        if (qmlWindow_ != nullptr) {
            values.insert(QStringLiteral("qmlDpi"), QVariantMap{
                {QStringLiteral("width"), qmlWindow_->width()}, {QStringLiteral("height"), qmlWindow_->height()},
                {QStringLiteral("devicePixelRatio"), qmlWindow_->devicePixelRatio()},
                {QStringLiteral("screen"), qmlWindow_->screen() != nullptr ? qmlWindow_->screen()->name() : QString()}});
        }
        QVariantList screenMetrics;
        for (const auto* display : QApplication::screens()) {
            const QRect geometry = display->geometry();
            screenMetrics.append(QVariantMap{
                {QStringLiteral("name"), display->name()},
                {QStringLiteral("x"), geometry.x()}, {QStringLiteral("y"), geometry.y()},
                {QStringLiteral("width"), geometry.width()}, {QStringLiteral("height"), geometry.height()},
                {QStringLiteral("logicalDpi"), display->logicalDotsPerInch()},
                {QStringLiteral("devicePixelRatio"), display->devicePixelRatio()}});
        }
        values.insert(QStringLiteral("screens"), screenMetrics);
        values.insert(QStringLiteral("sdkActive"), guance::qt::Sdk::instance().isActive());
        values.insert(QStringLiteral("ownsNativeHandle"), guance::qt::Sdk::instance().ownsNativeHandle());
        values.insert(QStringLiteral("automaticInstrumentation"), guance::qt::Sdk::instance().automaticInstrumentationEnabled());
        values.insert(QStringLiteral("defaultEmptyWebPolicyRejected"), runtime_.defaultWebPolicyRejected());
        values.insert(QStringLiteral("rumReplay"), guance::qt::Sdk::instance().diagnostics());
        values.insert(QStringLiteral("log"), guance::qt::Sdk::instance().logDiagnostics());
        return values;
    }

    AcceptanceRuntime& runtime_;
    LocalAcceptanceServer& server_;
    QString secretMarker_;
    QTabWidget* tabs_ = nullptr;
    QPlainTextEdit* status_ = nullptr;
    QPlainTextEdit* diagnostics_ = nullptr;
    guance::qt::GuanceNetworkAccessManager* guanceManager_ = nullptr;
    QNetworkAccessManager* plainManager_ = nullptr;
    QWidget* webTab_ = nullptr;
    QWebEngineView* webView_ = nullptr;
    QPointer<QQuickView> qmlWindow_;
    QVariantList visualCheckpoints_;
    QVariantMap webDpiMetrics_;
    QVariantList scrollSamples_;
    QVariantList webScrollSamples_;
    QTimer diagnosticTimer_;
};

} // namespace

int main(int argc, char** argv) {
    acceptanceCheckpoint("creating QApplication");
    QLocale::setDefault(QLocale(QLocale::English, QLocale::UnitedStates));
    QApplication application(argc, argv);
    acceptanceCheckpoint("QApplication created");
    application.setApplicationName(QStringLiteral("Guance Qt Acceptance"));
    application.setOrganizationName(QStringLiteral("Guance"));

    QCommandLineParser parser;
    parser.setApplicationDescription(QStringLiteral("Manual Windows Qt real-data acceptance harness"));
    parser.addHelpOption();
    QCommandLineOption modeOption(
        {QStringLiteral("m"), QStringLiteral("mode")},
        QStringLiteral("Native Handle ownership mode: standalone or mixed."),
        QStringLiteral("mode"),
        QStringLiteral("standalone"));
    parser.addOption(modeOption);
    parser.process(application);

    const QString requestedMode = parser.value(modeOption).trimmed().toLower();
    if (requestedMode != QStringLiteral("standalone") && requestedMode != QStringLiteral("mixed")) {
        qCritical("--mode must be standalone or mixed");
        return 2;
    }
    const OwnershipMode mode = requestedMode == QStringLiteral("mixed")
        ? OwnershipMode::mixed
        : OwnershipMode::standalone;
    const QString runId = safeRunId(qEnvironmentVariable("GUANCE_QT_ACCEPTANCE_RUN_ID"));

    guance::qt::registerQmlTypes();
    acceptanceCheckpoint("QML types registered");
    LocalAcceptanceServer server(runId);
    QString serverError;
    if (!server.start(&serverError)) {
        qCritical("Local acceptance server failed: %s", qPrintable(serverError));
        return 3;
    }
    acceptanceCheckpoint("local server started");

    AcceptanceRuntime runtime(mode, runId);
    QString initializationStatus;
    acceptanceCheckpoint("initializing SDK");
    runtime.initialize(&initializationStatus);
    acceptanceCheckpoint("SDK initialization returned");
    QString instrumentationStatus = QStringLiteral("not configured because SDK is inactive");
    if (guance::qt::Sdk::instance().isActive()) {
        acceptanceCheckpoint("configuring instrumentation");
        runtime.configureTelemetry(server.baseUrl(), &instrumentationStatus);
        acceptanceCheckpoint("instrumentation configuration returned");
        guance::qt::Sdk::instance().addLog(
            QStringLiteral("Qt acceptance launch %1").arg(runId),
            QStringLiteral("info"),
            {{QStringLiteral("acceptance_run_id"), runId},
             {QStringLiteral("acceptance_mode"), modeName(mode)}});
    }

    int result = 0;
    {
        acceptanceCheckpoint("constructing acceptance window");
        AcceptanceWindow window(runtime, server, initializationStatus, instrumentationStatus);
        acceptanceCheckpoint("acceptance window constructed");
        window.show();
        acceptanceCheckpoint("acceptance window shown");
        const int exitAfterMs = qEnvironmentVariableIntValue("GUANCE_QT_ACCEPTANCE_EXIT_AFTER_MS");
        if (exitAfterMs > 0) {
            QTimer::singleShot(exitAfterMs, &window, [&window]() {
                acceptanceCheckpoint("timed close requested");
                window.close();
            });
        }
        if (environmentFlag("GUANCE_QT_ACCEPTANCE_WEB_PROBE", false)) {
            QTimer::singleShot(500, &window, [&window]() { window.runWebScenario(); });
        } else if (environmentFlag("GUANCE_QT_ACCEPTANCE_VISUAL_PROBE", false)) {
            QTimer::singleShot(500, &window, [&window]() { window.runVisualProbe(); });
        } else if (environmentFlag("GUANCE_QT_ACCEPTANCE_AUTORUN", false) ||
            localRuntimeConfiguration().value(QStringLiteral("autorun")).toBool()) {
            QTimer::singleShot(0, &window, [&window]() { window.runAutomatedScenario(); });
        }
        result = application.exec();
        acceptanceCheckpoint("application event loop finished");
    }
    acceptanceCheckpoint("acceptance window destroyed; shutting down runtime");
    runtime.shutdown();
    acceptanceCheckpoint("runtime shutdown finished");
    return result;
}
