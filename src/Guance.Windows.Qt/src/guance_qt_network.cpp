#include "guance_qt_network.hpp"

#include "guance_qt_internal.hpp"

#include <QChildEvent>
#include <QCoreApplication>
#include <QIODevice>
#include <QNetworkReply>
#include <QPointer>
#include <QHash>
#include <QThread>

#include <functional>
#include <utility>

namespace guance::qt {
namespace {

QString operationName(QNetworkAccessManager::Operation operation) {
    switch (operation) {
    case QNetworkAccessManager::HeadOperation: return QStringLiteral("HEAD");
    case QNetworkAccessManager::GetOperation: return QStringLiteral("GET");
    case QNetworkAccessManager::PutOperation: return QStringLiteral("PUT");
    case QNetworkAccessManager::PostOperation: return QStringLiteral("POST");
    case QNetworkAccessManager::DeleteOperation: return QStringLiteral("DELETE");
    case QNetworkAccessManager::CustomOperation: return QStringLiteral("CUSTOM");
    default: return QStringLiteral("GET");
    }
}

QByteArray rawHeaders(const QList<QByteArray>& names, const std::function<QByteArray(const QByteArray&)>& value) {
    QByteArray result;
    for (const QByteArray& name : names) {
        result += name;
        result += ": ";
        result += value(name);
        result += "\r\n";
    }
    return result;
}

class ReplyTracker final : public QObject {
public:
    ReplyTracker(
        QNetworkReply* value,
        QString resourceId,
        TraceContext traceValue,
        qint64 requestBytes,
        QObject* parent)
        : QObject(parent),
          reply(value),
          id(std::move(resourceId)),
          trace(std::move(traceValue)),
          requestSize(requestBytes) {
        QObject::connect(value, &QNetworkReply::finished, this, [this]() { complete(); });
        QObject::connect(value, &QObject::destroyed, this, [this]() {
            reply = nullptr;
            complete();
            deleteLater();
        });
        // Late discovery and synchronous replies can precede the finished connection.
        if (value->isFinished()) complete();
    }

    ~ReplyTracker() override { complete(); }

    void complete() {
        if (completed || id.isEmpty()) return;
        completed = true;
        int status = 0;
        qint64 responseSize = -1;
        QByteArray requestHeaders;
        QByteArray responseHeaders;
        if (reply != nullptr) {
            status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
            const QVariant length = reply->header(QNetworkRequest::ContentLengthHeader);
            if (length.isValid()) responseSize = length.toLongLong();
            requestHeaders = rawHeaders(
                reply->request().rawHeaderList(),
                [this](const QByteArray& name) { return reply->request().rawHeader(name); });
            responseHeaders = rawHeaders(
                reply->rawHeaderList(),
                [this](const QByteArray& name) { return reply->rawHeader(name); });
        }
        Sdk::instance().stopResource(
            id,
            status,
            responseSize,
            requestSize,
            QStringLiteral("http"),
            trace.linkRumData ? trace.traceId : QString{},
            trace.linkRumData ? trace.spanId : QString{},
            {},
            requestHeaders,
            responseHeaders);
        id.clear();
        deleteLater();
    }

private:
    QPointer<QNetworkReply> reply;
    QString id;
    TraceContext trace;
    qint64 requestSize = -1;
    bool completed = false;
};

void trackReply(QNetworkReply* reply, bool startedBeforeSend, const TraceContext& trace = {}, qint64 requestSize = -1) {
    if (reply == nullptr || reply->url().isEmpty() || reply->property("_guance_qt_tracked").toBool()) return;
    reply->setProperty("_guance_qt_tracked", true);
    const QString method = operationName(reply->operation());
    const QString id = Sdk::instance().beginResource(reply->url().toString(), method, true);
    if (id.isEmpty()) return;
    if (!startedBeforeSend) {
        emit Sdk::instance().diagnosticMessage(
            QStringLiteral("qt_network"),
            QStringLiteral("Attached to an existing QNetworkReply after send; Resource timing is best effort and Trace headers cannot be injected."));
    }
    new ReplyTracker(reply, id, trace, requestSize, reply);
}

class NetworkMonitor final : public QObject {
public:
    static NetworkMonitor& instance() {
        static NetworkMonitor value;
        return value;
    }

    bool install() {
        if (installed) return true;
        if (QCoreApplication::instance() == nullptr) return false;
        QCoreApplication::instance()->installEventFilter(this);
        installed = true;
        return true;
    }

    void uninstall() {
        if (installed && QCoreApplication::instance() != nullptr) QCoreApplication::instance()->removeEventFilter(this);
        for (auto* manager : managers.keys()) detach(manager);
        installed = false;
    }

    void attach(QNetworkAccessManager* manager) {
        if (manager == nullptr || managers.contains(manager)) return;
        if (manager->thread() != thread()) {
            emit Sdk::instance().diagnosticMessage(
                QStringLiteral("qt_network"),
                QStringLiteral("Cannot attach a QNetworkAccessManager from a different Qt thread."));
            return;
        }
        managers.insert(manager, QObject::connect(manager, &QObject::destroyed, this,
            [this, manager]() { managers.remove(manager); }));
        manager->installEventFilter(this);
        for (QNetworkReply* reply : manager->findChildren<QNetworkReply*>()) trackReply(reply, false);
    }

    void detach(QNetworkAccessManager* manager) {
        if (manager == nullptr) return;
        manager->removeEventFilter(this);
        QObject::disconnect(managers.take(manager));
    }

    bool eventFilter(QObject* watched, QEvent* event) override {
        if (auto* reply = qobject_cast<QNetworkReply*>(watched)) {
            if (reply->parent() == nullptr || !reply->parent()->property("_guance_qt_full_manager").toBool()) {
                trackReply(reply, false);
            }
        }
        if (event->type() == QEvent::ChildAdded) {
            auto* child = static_cast<QChildEvent*>(event)->child();
            if (auto* reply = qobject_cast<QNetworkReply*>(child)) {
                if (!watched->property("_guance_qt_full_manager").toBool()) trackReply(reply, false);
            }
        }
        return false;
    }

    bool installed = false;

private:
    QHash<QNetworkAccessManager*, QMetaObject::Connection> managers;
};

} // namespace

GuanceNetworkAccessManager::GuanceNetworkAccessManager(QObject* parent)
    : QNetworkAccessManager(parent) {
    setProperty("_guance_qt_full_manager", true);
}

QNetworkReply* GuanceNetworkAccessManager::createRequest(
    Operation operation,
    const QNetworkRequest& original,
    QIODevice* outgoingData) {
    QNetworkRequest request(original);
    const QString method = operationName(operation);
    const QString resourceId = Sdk::instance().beginResource(request.url().toString(), method, true);
    const TraceContext trace = Sdk::instance().createTraceContext(request.url().toString(), method);
    for (auto it = trace.headers.cbegin(); it != trace.headers.cend(); ++it) {
        const QByteArray name = it.key().toUtf8();
        if (!request.hasRawHeader(name)) request.setRawHeader(name, it.value().toUtf8());
    }
    qint64 requestSize = -1;
    if (outgoingData != nullptr && !outgoingData->isSequential()) requestSize = outgoingData->size();
    QNetworkReply* reply = QNetworkAccessManager::createRequest(operation, request, outgoingData);
    if (reply == nullptr) {
        Sdk::instance().stopResource(resourceId, 0, -1, requestSize);
        return nullptr;
    }
    reply->setProperty("_guance_qt_tracked", true);
    if (!resourceId.isEmpty()) {
        new ReplyTracker(reply, resourceId, trace, requestSize, reply);
    }
    return reply;
}

bool NetworkInstrumentation::install(const AutomaticInstrumentationOptions&) {
    if (QCoreApplication::instance() == nullptr ||
        QThread::currentThread() != QCoreApplication::instance()->thread()) return false;
    return NetworkMonitor::instance().install();
}
void NetworkInstrumentation::uninstall() { NetworkMonitor::instance().uninstall(); }
bool NetworkInstrumentation::isInstalled() { return NetworkMonitor::instance().installed; }
void NetworkInstrumentation::attach(QNetworkAccessManager* manager) {
    if (manager == nullptr || QCoreApplication::instance() == nullptr ||
        QThread::currentThread() != QCoreApplication::instance()->thread()) return;
    NetworkMonitor::instance().attach(manager);
}
void NetworkInstrumentation::detach(QNetworkAccessManager* manager) {
    if (manager == nullptr || QCoreApplication::instance() == nullptr ||
        QThread::currentThread() != QCoreApplication::instance()->thread()) return;
    NetworkMonitor::instance().detach(manager);
}

namespace detail {
void setNetworkInstrumentationEnabled(bool enabled, const AutomaticInstrumentationOptions& options) {
    if (enabled) NetworkInstrumentation::install(options);
    else NetworkInstrumentation::uninstall();
}
} // namespace detail

} // namespace guance::qt
