#include "guance_qt_webengine.hpp"

#include "guance_qt_internal.hpp"

#include <QApplication>
#include <QChildEvent>
#include <QDateTime>
#include <QFile>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonValue>
#include <QPointer>
#include <QRegularExpression>
#include <QSet>
#include <QTimer>
#include <QThread>
#include <QUuid>
#include <QWebChannel>
#include <QWidget>

#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
#include <QtWebEngineCore/QWebEnginePage>
#include <QtWebEngineCore/QWebEngineScript>
#include <QtWebEngineCore/QWebEngineScriptCollection>
#include <QtWebEngineWidgets/QWebEngineView>
#else
#include <QWebEnginePage>
#include <QWebEngineScript>
#include <QWebEngineScriptCollection>
#include <QWebEngineView>
#endif

#include <algorithm>
#include <cmath>
#include <limits>

namespace guance::qt {
namespace {

bool hostMatches(const QString& host, const QString& rule) {
    const QString normalizedHost = host.toLower();
    const QString normalizedRule = rule.trimmed().toLower();
    if (normalizedRule.startsWith(QStringLiteral("*."))) {
        const QString suffix = normalizedRule.mid(1);
        return normalizedHost.endsWith(suffix) && normalizedHost.size() > suffix.size();
    }
    return normalizedHost == normalizedRule;
}

bool urlAllowed(const QUrl& url, const WebEngineOptions& options) {
    if (url.scheme().compare(QStringLiteral("http"), Qt::CaseInsensitive) != 0 &&
        url.scheme().compare(QStringLiteral("https"), Qt::CaseInsensitive) != 0) return false;
    for (const QString& rule : options.deniedHosts) {
        if (hostMatches(url.host(), rule)) return false;
    }
    bool hostAllowed = false;
    for (const QString& rule : options.allowedHosts) {
        if (hostMatches(url.host(), rule)) {
            hostAllowed = true;
            break;
        }
    }
    if (!options.allowedHosts.isEmpty() && !hostAllowed) return false;
    if (options.shouldAttach) {
        try {
            return options.shouldAttach(url);
        } catch (...) {
            return false;
        }
    }
    return hostAllowed;
}

bool sameOrigin(const QUrl& left, const QUrl& right) {
    const int leftPort = left.port(left.scheme().compare(QStringLiteral("https"), Qt::CaseInsensitive) == 0 ? 443 : 80);
    const int rightPort = right.port(right.scheme().compare(QStringLiteral("https"), Qt::CaseInsensitive) == 0 ? 443 : 80);
    return left.scheme().compare(right.scheme(), Qt::CaseInsensitive) == 0 &&
           left.host().compare(right.host(), Qt::CaseInsensitive) == 0 &&
           leftPort == rightPort;
}

QString jsString(const QString& value) {
    const QByteArray json = QJsonDocument(QJsonArray{value}).toJson(QJsonDocument::Compact);
    return QString::fromUtf8(json.mid(1, json.size() - 2));
}

QString escapeLineKey(QString value) {
    value.replace(QStringLiteral("\\"), QStringLiteral("\\\\"));
    value.replace(QStringLiteral(","), QStringLiteral("\\,"));
    value.replace(QStringLiteral(" "), QStringLiteral("\\ "));
    value.replace(QStringLiteral("="), QStringLiteral("\\="));
    value.replace(QLatin1Char('\r'), QStringLiteral("\\r"));
    value.replace(QLatin1Char('\n'), QStringLiteral("\\n"));
    return value;
}

QString escapeFieldString(QString value) {
    value.replace(QStringLiteral("\\"), QStringLiteral("\\\\"));
    value.replace(QStringLiteral("\""), QStringLiteral("\\\""));
    value.replace(QLatin1Char('\r'), QStringLiteral("\\r"));
    value.replace(QLatin1Char('\n'), QStringLiteral("\\n"));
    return value;
}

bool safeKey(const QString& value) {
    static const QRegularExpression expression(QStringLiteral("^[A-Za-z0-9_.-]{1,128}$"));
    return expression.match(value).hasMatch() &&
        value != QStringLiteral("__proto__") &&
        value != QStringLiteral("constructor") &&
        value != QStringLiteral("prototype");
}

bool safeIdentifier(const QString& value) {
    static const QRegularExpression expression(QStringLiteral("^[A-Za-z0-9_.-]{1,128}$"));
    return expression.match(value).hasMatch();
}

bool containsUnsupportedControl(const QString& value) {
    for (const QChar character : value) {
        const ushort code = character.unicode();
        if ((code < 0x20 && code != '\r' && code != '\n' && code != '\t') || code == 0x7f) {
            return true;
        }
    }
    return false;
}

QString tagValue(const QJsonValue& value) {
    if (value.isString()) {
        const QString text = value.toString();
        if (text.size() > 4'096 || containsUnsupportedControl(text)) return {};
        return escapeLineKey(text);
    }
    if (value.isBool()) return value.toBool() ? QStringLiteral("true") : QStringLiteral("false");
    if (value.isDouble() && std::isfinite(value.toDouble())) return QString::number(value.toDouble(), 'g', 15);
    if (value.isNull() || value.isUndefined()) return {};
    QJsonArray container;
    container.append(value);
    QByteArray json = QJsonDocument(container).toJson(QJsonDocument::Compact);
    return escapeLineKey(QString::fromUtf8(json.mid(1, json.size() - 2)));
}

QString fieldValue(const QJsonValue& value) {
    if (value.isBool()) return value.toBool() ? QStringLiteral("true") : QStringLiteral("false");
    if (value.isDouble() && std::isfinite(value.toDouble())) {
        const double number = value.toDouble();
        if (std::floor(number) == number && std::abs(number) <= 9.0e15) return QString::number(number, 'f', 0) + QLatin1Char('i');
        return QString::number(number, 'g', 15);
    }
    QString text;
    if (value.isString()) text = value.toString();
    else if (value.isNull() || value.isUndefined()) text.clear();
    else {
        QJsonArray container;
        container.append(value);
        const QByteArray json = QJsonDocument(container).toJson(QJsonDocument::Compact);
        text = QString::fromUtf8(json.mid(1, json.size() - 2));
    }
    if (text.size() > 64 * 1024 || containsUnsupportedControl(text)) return {};
    return QStringLiteral("\"") + escapeFieldString(text) + QStringLiteral("\"");
}

QByteArray rumLine(const QJsonObject& record) {
    static const QSet<QString> measurements{
        QStringLiteral("view"), QStringLiteral("action"), QStringLiteral("resource"),
        QStringLiteral("error"), QStringLiteral("long_task")};
    const QString measurement = record.value(QStringLiteral("measurement")).toString();
    const double timestamp = record.value(QStringLiteral("time")).toDouble();
    if (!record.value(QStringLiteral("tags")).isObject() ||
        !record.value(QStringLiteral("fields")).isObject()) return {};
    const QJsonObject tags = record.value(QStringLiteral("tags")).toObject();
    const QJsonObject fields = record.value(QStringLiteral("fields")).toObject();
    constexpr double maximumTimestampMs =
        static_cast<double>(std::numeric_limits<qint64>::max() / 1'000'000);
    if (!measurements.contains(measurement) || !std::isfinite(timestamp) || timestamp <= 0 ||
        std::floor(timestamp) != timestamp || timestamp > maximumTimestampMs || fields.isEmpty() ||
        tags.size() > 256 || fields.size() > 256) return {};

    QString line = measurement;
    QStringList tagKeys = tags.keys();
    std::sort(tagKeys.begin(), tagKeys.end());
    for (const QString& key : tagKeys) {
        if (!safeKey(key)) continue;
        const QString value = tagValue(tags.value(key));
        if (!value.isEmpty()) line += QLatin1Char(',') + escapeLineKey(key) + QLatin1Char('=') + value;
    }
    QStringList serializedFields;
    QStringList fieldKeys = fields.keys();
    std::sort(fieldKeys.begin(), fieldKeys.end());
    for (const QString& key : fieldKeys) {
        if (safeKey(key)) {
            const QString value = fieldValue(fields.value(key));
            if (!value.isEmpty()) serializedFields.append(escapeLineKey(key) + QLatin1Char('=') + value);
        }
    }
    if (serializedFields.isEmpty()) return {};
    const qint64 timestampNs = static_cast<qint64>(timestamp) * 1'000'000;
    line += QLatin1Char(' ') + serializedFields.join(QLatin1Char(',')) + QLatin1Char(' ') + QString::number(timestampNs);
    return line.toUtf8();
}

QString bridgeScript(
    const QString& objectName,
    const QString& token,
    bool replayEnabled,
    bool polling,
    const QString& queueName,
    const QString& cleanupName,
    int maxMessageBytes) {
    QString bootstrap;
    if (!polling) {
        QFile channelScript(QStringLiteral(":/qtwebchannel/qwebchannel.js"));
        if (!channelScript.open(QIODevice::ReadOnly)) return {};
        bootstrap = QString::fromUtf8(channelScript.readAll());
    }
    const QString script = QString::fromUtf8(R"JS(
(() => {
  'use strict';
  if (window.top !== window) return;
  const TOKEN = %1;
  const OBJECT_NAME = %2;
  const REPLAY_ENABLED = %3;
  const USE_WEB_CHANNEL = %4;
  const QUEUE_NAME = %5;
  const CLEANUP_NAME = %6;
  const MAX_MESSAGE_BYTES = %7;
  const MAX_QUEUE_BYTES = 4 * 1024 * 1024;
  if (USE_WEB_CHANNEL && (!window.qt || !window.qt.webChannelTransport)) return;
  try { if (typeof window[CLEANUP_NAME] === 'function') window[CLEANUP_NAME](); } catch (_) {}
  const ChannelConstructor = USE_WEB_CHANNEL ? QWebChannel : function(_transport, ready) {
    window[QUEUE_NAME] = {messages: [], bytes: 0};
    const native = { postMessage(message) {
      const queue = window[QUEUE_NAME];
      if (!queue || !Array.isArray(queue.messages) || typeof message !== 'string') return;
      const bytes = new Blob([message]).size;
      if (bytes > MAX_MESSAGE_BYTES || queue.bytes + bytes > MAX_QUEUE_BYTES) return;
      queue.messages.push(message);
      queue.bytes += bytes;
    }};
    const objects = {};
    objects[OBJECT_NAME] = native;
    ready({objects});
  };
  const cleanup = [];
  const id = () => (window.crypto && window.crypto.randomUUID ? window.crypto.randomUUID().replace(/-/g, '') : Math.random().toString(16).slice(2));
  const text = value => String(value || '').replace(/\s+/g, ' ').trim().slice(0, 512);
  const now = () => Date.now();
  const viewId = id();
  const viewStarted = now();
  let officialRumActive = false;
  const on = (target, name, handler, options) => {
    target.addEventListener(name, handler, options);
    cleanup.push(() => target.removeEventListener(name, handler, options));
  };
  new ChannelConstructor(USE_WEB_CHANNEL ? window.qt.webChannelTransport : {}, channel => {
    const native = channel.objects[OBJECT_NAME];
    if (!native || typeof native.postMessage !== 'function') return;
    const post = (kind, data) => {
      try { native.postMessage(JSON.stringify({version:1, token:TOKEN, source:location.href, kind, data})); } catch (_) {}
    };
    const sendRum = record => post('rum', record);
    const viewTags = () => ({view_id:viewId, view_name:text(document.title || location.href), view_referrer:document.referrer || '', view_url:location.href, view_type:'webview'});
    const emitView = active => sendRum({measurement:'view', time:now(), tags:viewTags(), fields:{is_active:active, time_spent:Math.max(0, (now()-viewStarted)*1000000)}});
    emitView(true);
    on(window, 'pagehide', () => emitView(false), true);
    on(document, 'click', event => {
      if (officialRumActive) return;
      const target = event.target;
      const name = text(target && (target.getAttribute('aria-label') || target.innerText || target.id || target.tagName)) || 'document';
      sendRum({measurement:'action', time:now(), tags:Object.assign(viewTags(), {action_id:id(), action_name:name, action_type:'click'}), fields:{duration:0, resource_count:0, error_count:0, long_task_count:0}});
    }, true);
    on(window, 'error', event => {
      if (officialRumActive) return;
      sendRum({measurement:'error', time:now(), tags:Object.assign(viewTags(), {error_type:'JavaScriptError', error_source:'webview'}), fields:{error_message:text(event.message), error_stack:String(event.error && event.error.stack || '')}});
    }, true);
    try {
      const observer = new PerformanceObserver(list => {
        if (officialRumActive) return;
        for (const entry of list.getEntries()) {
          sendRum({measurement:'resource', time:Math.max(1, Math.round(performance.timeOrigin + entry.startTime)), tags:Object.assign(viewTags(), {resource_id:id(), resource_url:String(entry.name), resource_method:'GET', resource_type:String(entry.initiatorType || 'other'), resource_status_group:'0xx'}), fields:{resource_status:0, resource_duration:Math.max(0, Math.round(entry.duration*1000000)), resource_size:Math.max(0, Math.round(entry.transferSize || 0))}});
        }
      });
      observer.observe({type:'resource', buffered:true});
      cleanup.push(() => observer.disconnect());
    } catch (_) {}
    const previous = window.FTWebViewJavascriptBridge;
    window.FTWebViewJavascriptBridge = {
      getCapabilities() {
        let capabilities = [];
        try {
          if (previous && typeof previous.getCapabilities === 'function') {
            const value = previous.getCapabilities();
            capabilities = Array.isArray(value) ? value : JSON.parse(value || '[]');
          }
        } catch (_) {}
        if (REPLAY_ENABLED && !capabilities.includes('records')) capabilities.push('records');
        return JSON.stringify(capabilities);
      },
      getPrivacyLevel() {
        try {
          if (previous && typeof previous.getPrivacyLevel === 'function') return previous.getPrivacyLevel();
        } catch (_) {}
        return 'mask';
      },
      getAllowedWebViewHosts() {
        try {
          if (previous && typeof previous.getAllowedWebViewHosts === 'function') return previous.getAllowedWebViewHosts();
        } catch (_) {}
        return null;
      },
      sendEvent(event) {
        try {
          const value = typeof event === 'string' ? JSON.parse(event) : event;
          if (!value || typeof value !== 'object') return;
          if (value.name === 'rum') {
            officialRumActive = true;
            post('rum', value.data);
          } else {
            post(value.name === 'session_replay' ? 'session_replay' : value.name, value);
          }
        } catch (_) {}
        try {
          if (previous && typeof previous.sendEvent === 'function') previous.sendEvent(event);
        } catch (_) {}
      }
    };
    const installedBridge = window.FTWebViewJavascriptBridge;
    cleanup.push(() => { if (window.FTWebViewJavascriptBridge === installedBridge) window.FTWebViewJavascriptBridge = previous; });
    if (!USE_WEB_CHANNEL) cleanup.push(() => { try { delete window[QUEUE_NAME]; } catch (_) {} });
    window[CLEANUP_NAME] = () => {
      while (cleanup.length) { try { cleanup.pop()(); } catch (_) {} }
      try { delete window[CLEANUP_NAME]; } catch (_) {}
    };
  });
})();
)JS").arg(jsString(token))
      .arg(jsString(objectName))
      .arg(replayEnabled ? QStringLiteral("true") : QStringLiteral("false"))
      .arg(polling ? QStringLiteral("false") : QStringLiteral("true"))
      .arg(jsString(queueName))
      .arg(jsString(cleanupName))
      .arg(maxMessageBytes);
    return bootstrap + QLatin1Char('\n') + script;
}

class Attachment;

class Bridge final : public QObject {
    Q_OBJECT
public:
    explicit Bridge(Attachment* owner);

public slots:
    void postMessage(const QString& message);

private:
    Attachment* owner_;
};

class Attachment final : public QObject {
public:
    Attachment(QWebEnginePage* value, WebEngineOptions optionsValue, QObject* parent)
        : QObject(parent), page(value), options(std::move(optionsValue)),
          token(QUuid::createUuid().toString(QUuid::WithoutBraces)),
          objectName(QStringLiteral("guanceQtBridge_%1").arg(token.left(12))),
          queueName(QStringLiteral("__guanceQtQueue_%1").arg(token.left(12))),
          cleanupName(QStringLiteral("__guanceQtCleanup_%1").arg(token.left(12))),
          bridge(this) {
        options.maxMessageBytes = std::clamp(options.maxMessageBytes, 1'024, 4 * 1'024 * 1'024);
        options.maxMessagesPerSecond = std::clamp(options.maxMessagesPerSecond, 1, 10'000);
        QObject::connect(page, &QWebEnginePage::urlChanged, this, [this](const QUrl&) { refresh(); });
        QObject::connect(page, &QObject::destroyed, this, [this]() { page = nullptr; deleteLater(); });
    }

    ~Attachment() override { remove(); }

    bool accepts(const QUrl& source) const {
        return page != nullptr && urlAllowed(source, options) && sameOrigin(source, page->url());
    }

    void bindReplaySlot() {
        QWidget* view = nullptr;
        if (page != nullptr && options.sessionReplayEnabled &&
            guance_rum_is_session_replay_available(Sdk::instance().nativeHandle()) != 0) {
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
            view = QWebEngineView::forPage(page);
#else
            view = page->view();
#endif
        }
        if (replayView == view) return;
        clearReplaySlot();
        if (view == nullptr) return;
        // Keep slot IDs outside the bounded Widgets traversal IDs. The player
        // uses the wireframe ID to locate the nested WebView replay root.
        static int nextSlotId = 1'000'000;
        constexpr const char* stableSlotProperty = "_guance_qt_replay_webview_slot_id";
        replaySlotId = page->property(stableSlotProperty).toInt();
        if (replaySlotId <= 0) {
            replaySlotId = ++nextSlotId;
            page->setProperty(stableSlotProperty, replaySlotId);
        }
        replayView = view;
        view->setProperty(detail::replayWebViewSlotProperty, replaySlotId);
    }

    void clearReplaySlot() {
        if (replayView != nullptr &&
            replayView->property(detail::replayWebViewSlotProperty).toInt() == replaySlotId) {
            replayView->setProperty(detail::replayWebViewSlotProperty, QVariant{});
        }
        replayView = nullptr;
        replaySlotId = 0;
    }

    void receive(const QString& message) {
        const qint64 now = QDateTime::currentMSecsSinceEpoch();
        if (rateWindowStartMs == 0 || now - rateWindowStartMs >= 1'000) {
            rateWindowStartMs = now;
            rateWindowMessages = 0;
        }
        if (++rateWindowMessages > options.maxMessagesPerSecond) return;
        const QByteArray bytes = message.toUtf8();
        if (bytes.isEmpty() || bytes.size() > options.maxMessageBytes) return;
        QJsonParseError error{};
        const QJsonDocument document = QJsonDocument::fromJson(bytes, &error);
        if (error.error != QJsonParseError::NoError || !document.isObject()) return;
        const QJsonObject envelope = document.object();
        if (envelope.value(QStringLiteral("version")).toInt() != 1) return;
        if (envelope.value(QStringLiteral("token")).toString() != token) return;
        const QString sourceValue = envelope.value(QStringLiteral("source")).toString();
        if (sourceValue.isEmpty() || sourceValue.size() > 2'048) return;
        const QUrl source(sourceValue);
        if (!accepts(source)) return;
        const QString kind = envelope.value(QStringLiteral("kind")).toString();
        if (kind != QStringLiteral("rum") &&
            kind != QStringLiteral("log") &&
            kind != QStringLiteral("session_replay")) return;
        const QJsonValue data = envelope.value(QStringLiteral("data"));
        if (kind == QStringLiteral("rum") && data.isObject()) {
            QByteArray line = rumLine(data.toObject());
            if (!line.isEmpty() && line.size() < options.maxMessageBytes) {
                line.append('\n');
                guance_sdk_write_line(
                    Sdk::instance().nativeHandle(),
                    line.constData(),
                    static_cast<std::size_t>(line.size()));
            }
        } else if (kind == QStringLiteral("log") && data.isObject()) {
            const QJsonObject event = data.toObject().value(QStringLiteral("data")).toObject();
            Sdk::instance().addLog(
                event.value(QStringLiteral("message")).toString(),
                event.value(QStringLiteral("status")).toString(QStringLiteral("info")),
                event.toVariantMap());
        } else if (kind == QStringLiteral("session_replay") && options.sessionReplayEnabled && data.isObject()) {
            const QJsonObject event = data.toObject();
            QJsonObject record = event.value(QStringLiteral("data")).toObject();
            bindReplaySlot();
            if (replaySlotId > 0) record.insert(QStringLiteral("slotId"), QString::number(replaySlotId));
            const QString viewId = event.value(QStringLiteral("view")).toObject().value(QStringLiteral("id")).toString();
            const qint64 timestamp = static_cast<qint64>(record.value(QStringLiteral("timestamp")).toDouble());
            const QByteArray json = QJsonDocument(record).toJson(QJsonDocument::Compact);
            if (safeIdentifier(viewId) && timestamp > 0 && json.size() <= options.maxMessageBytes) {
                const auto view = viewId.toUtf8();
                guance_rum_capture_browser_replay_record(
                    Sdk::instance().nativeHandle(), nullptr, view.constData(), json.constData(),
                    static_cast<std::size_t>(json.size()), timestamp,
                    record.value(QStringLiteral("type")).toInt() == 2 ? 1 : 0);
            }
        }
    }

    void refresh() {
        if (page == nullptr) return;
        if (!urlAllowed(page->url(), options)) {
            remove();
            return;
        }
        bindReplaySlot();
        if (installed) return;
        channel = page->webChannel();
        polling = true;
        if (channel == nullptr) {
            ownedChannel = new QWebChannel(this);
            channel = ownedChannel;
            page->setWebChannel(channel);
        }
        channel->registerObject(objectName, &bridge);
        source = bridgeScript(
            objectName,
            token,
            options.sessionReplayEnabled &&
                guance_rum_is_session_replay_available(Sdk::instance().nativeHandle()) != 0,
            true,
            queueName,
            cleanupName,
            options.maxMessageBytes);
        if (source.isEmpty()) {
            remove();
            return;
        }
        script.setName(QStringLiteral("Guance.Windows.Qt.WebEngine.%1").arg(token));
        script.setInjectionPoint(QWebEngineScript::DocumentCreation);
        script.setWorldId(QWebEngineScript::MainWorld);
        script.setRunsOnSubFrames(false);
        script.setSourceCode(source);
        page->scripts().insert(script);
        page->runJavaScript(source);
        installed = true;
        if (polling) startPolling();
    }

    void startPolling() {
        pollTimer.setInterval(100);
        QObject::connect(&pollTimer, &QTimer::timeout, this, [this]() {
            if (page == nullptr || pollInFlight) return;
            pollInFlight = true;
            const QString drain = QStringLiteral(
                "(() => { const q = window[%1]; if (!q || !Array.isArray(q.messages)) return []; "
                "const batch = q.messages.splice(0, 128); let bytes = 0; "
                "for (const message of batch) bytes += typeof message === 'string' ? new Blob([message]).size : 0; "
                "q.bytes = Math.max(0, Number(q.bytes || 0) - bytes); return batch; })()")
                .arg(jsString(queueName));
            QPointer<Attachment> guard(this);
            page->runJavaScript(drain, [guard](const QVariant& value) {
                if (guard == nullptr) return;
                guard->pollInFlight = false;
                const QVariantList messages = value.toList();
                for (const QVariant& message : messages) {
                    guard->receive(message.toString());
                }
            });
        });
        pollTimer.start();
    }

    void remove() {
        clearReplaySlot();
        pollTimer.stop();
        pollInFlight = false;
        if (page != nullptr && installed) {
            page->runJavaScript(
                QStringLiteral("window[%1] && window[%1]();").arg(jsString(cleanupName)));
            page->scripts().remove(script);
        }
        if (channel != nullptr) channel->deregisterObject(&bridge);
        if (page != nullptr && ownedChannel != nullptr && page->webChannel() == ownedChannel) page->setWebChannel(nullptr);
        if (ownedChannel != nullptr) ownedChannel->deleteLater();
        ownedChannel = nullptr;
        channel = nullptr;
        installed = false;
        polling = false;
    }

    QPointer<QWebEnginePage> page;
    QPointer<QWidget> replayView;
    int replaySlotId = 0;
    WebEngineOptions options;
    QString token;
    QString objectName;
    QString queueName;
    QString cleanupName;
    Bridge bridge;
    QPointer<QWebChannel> channel;
    QWebChannel* ownedChannel = nullptr;
    QWebEngineScript script;
    QString source;
    bool installed = false;
    bool polling = false;
    bool pollInFlight = false;
    QTimer pollTimer;
    qint64 rateWindowStartMs = 0;
    int rateWindowMessages = 0;
};

Bridge::Bridge(Attachment* owner) : QObject(owner), owner_(owner) {}
void Bridge::postMessage(const QString& message) { if (owner_ != nullptr) owner_->receive(message); }

class WebEngineMonitor final : public QObject {
public:
    static WebEngineMonitor& instance() {
        static WebEngineMonitor value;
        return value;
    }

    bool install() {
        if (installed) return true;
        if (QCoreApplication::instance() == nullptr) return false;
        QCoreApplication::instance()->installEventFilter(this);
        installed = true;
        if (auto* app = qobject_cast<QApplication*>(QCoreApplication::instance())) {
            for (QWebEnginePage* page : app->findChildren<QWebEnginePage*>()) {
                attach(page, false);
            }
            for (QWidget* widget : app->allWidgets()) {
                if (auto* view = qobject_cast<QWebEngineView*>(widget)) attach(view->page(), false);
            }
        }
        return true;
    }

    void uninstall() {
        if (!installed) return;
        if (QCoreApplication::instance() != nullptr) QCoreApplication::instance()->removeEventFilter(this);
        const auto pages = attachments.keys();
        for (QWebEnginePage* page : pages) {
            if (explicitPages.contains(page)) continue;
            if (Attachment* attachment = attachments.take(page)) delete attachment;
        }
        installed = false;
    }

    bool attach(QWebEnginePage* page, bool explicitAttachment) {
        if (page == nullptr) return false;
        if (explicitAttachment) explicitPages.insert(page);
        if (Attachment* existing = attachments.value(page)) return existing->installed;
        auto* attachment = new Attachment(page, configured, this);
        attachments.insert(page, attachment);
        // Publishing the attachment first prevents page/property/channel events
        // raised during installation from recursively attaching the same page.
        attachment->refresh();
        QObject::connect(page, &QObject::destroyed, this, [this, page]() {
            attachments.remove(page);
            explicitPages.remove(page);
        });
        return attachment->installed;
    }

    void configure(const WebEngineOptions& options) {
        configured = options;
        const auto pages = attachments.keys();
        for (QWebEnginePage* page : pages) {
            if (Attachment* attachment = attachments.take(page)) delete attachment;
            if (page != nullptr) {
                auto* attachment = new Attachment(page, configured, this);
                attachments.insert(page, attachment);
                attachment->refresh();
            }
        }
    }

    void detach(QWebEnginePage* page) {
        explicitPages.remove(page);
        if (Attachment* attachment = attachments.take(page)) delete attachment;
    }

    bool eventFilter(QObject* watched, QEvent* event) override {
        if (auto* page = qobject_cast<QWebEnginePage*>(watched)) attach(page, false);
        if (event->type() == QEvent::ChildAdded) {
            if (auto* page = qobject_cast<QWebEnginePage*>(static_cast<QChildEvent*>(event)->child())) {
                attach(page, false);
            }
        }
        return false;
    }

    WebEngineOptions configured;
    QHash<QWebEnginePage*, Attachment*> attachments;
    QSet<QWebEnginePage*> explicitPages;
    bool installed = false;
};

} // namespace

void WebEngineInstrumentation::configure(const WebEngineOptions& options) { WebEngineMonitor::instance().configure(options); }
WebEngineOptions WebEngineInstrumentation::options() { return WebEngineMonitor::instance().configured; }
bool WebEngineInstrumentation::install(const AutomaticInstrumentationOptions&) {
    if (QCoreApplication::instance() == nullptr ||
        QThread::currentThread() != QCoreApplication::instance()->thread()) return false;
    return WebEngineMonitor::instance().install();
}
void WebEngineInstrumentation::uninstall() { WebEngineMonitor::instance().uninstall(); }
bool WebEngineInstrumentation::isInstalled() { return WebEngineMonitor::instance().installed; }
bool WebEngineInstrumentation::attach(QWebEnginePage* page) {
    if (page == nullptr || QThread::currentThread() != page->thread()) return false;
    return WebEngineMonitor::instance().attach(page, true);
}
void WebEngineInstrumentation::detach(QWebEnginePage* page) {
    if (page == nullptr || QThread::currentThread() != page->thread()) return;
    WebEngineMonitor::instance().detach(page);
}
bool WebEngineInstrumentation::isAttached(QWebEnginePage* page) {
    if (Attachment* attachment = WebEngineMonitor::instance().attachments.value(page)) {
        return attachment->installed;
    }
    return false;
}

namespace detail {
void setWebEngineInstrumentationEnabled(bool enabled, const AutomaticInstrumentationOptions& options) {
    if (enabled) WebEngineInstrumentation::install(options);
    else WebEngineInstrumentation::uninstall();
}
} // namespace detail

} // namespace guance::qt

#include "guance_qt_webengine.moc"
