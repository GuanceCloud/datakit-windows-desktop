#include "guance_qt_widgets.hpp"
#include "guance_qt_qml.hpp"
#include "guance_qt_internal.hpp"
#include "guance_qt_replay_capture.hpp"
#if defined(GUANCE_WINDOWS_QT_HAS_NETWORK)
#include "guance_qt_network.hpp"
#include <QNetworkReply>
#include <QTemporaryDir>
#endif
#if defined(GUANCE_WINDOWS_QT_HAS_WEBENGINE)
#include "guance_qt_webengine.hpp"
#include <QWebEnginePage>
#endif

#include <QApplication>
#include <QEventLoop>
#include <QPainter>
#include <QQuickItem>
#include <QQuickWindow>
#include <QWidget>
#include <QSemaphore>
#include <QThread>
#include <QTimer>
#include <iostream>

namespace guance::qt {
namespace detail { bool hasReplaySceneForTest(); }
QObject* widgetsMonitorForTest();
QObject* qmlMonitorForTest();
int qmlWindowConnectionsForTest();
#if defined(GUANCE_WINDOWS_QT_HAS_WEBENGINE)
QTimer* pollTimerForTest(QWebEnginePage* page);
#endif
}

namespace {
using namespace guance::qt;

// Exercise real traversal and deliver timer ticks explicitly. No event loop
// races with the automatic snapshots while we inspect the submission state.
struct SlowRead {
    mutable int visits = 0;
    bool slow = false;
    void visit() const {
        ++visits;
        if (slow) QThread::msleep(65);
    }
};

struct SlowWidget : QWidget, SlowRead {
    using QWidget::QWidget;
    void paintEvent(QPaintEvent*) override {
        visit();
        QPainter p(this);
        p.fillRect(rect(), Qt::blue);
        p.fillRect(0, 0, 5, 5, Qt::white);
    }
};

class SlowItem : public QQuickItem, public SlowRead {
    Q_OBJECT
    Q_PROPERTY(QString text READ text)
public:
    using QQuickItem::QQuickItem;
    QString text() const { visit(); return QStringLiteral("price"); }
};

template<class Monitor, class Window, class Child>
bool timeoutCases(Window& window, Child& child, QObject* monitor, const QString& source) {
    window.resize(240, 160);
    window.show();
    QCoreApplication::processEvents();
    AutomaticInstrumentationOptions options;
    options.enableAutomaticViews = false;
    options.replay.privacy.text = ReplayTextPrivacy::allow;
    options.replay.privacy.image = ReplayImagePrivacy::maskNone;
    // Widgets resolves privacy through the SDK. Enable painting explicitly
    // for this synthetic window even when no SDK session was initialized.
    auto& sdk = Sdk::instance();
    sdk.setReplayTextPrivacy(&window, ReplayTextPrivacy::allow);
    sdk.setReplayImagePrivacy(&window, ReplayImagePrivacy::maskNone);
    if (!Monitor::install(options)) return false;
    detail::activateAutomaticView(&window, {}, false);
    QTimer* timer = nullptr;
    for (auto* t : monitor->findChildren<QTimer*>())
        if (t->interval() == 100) timer = t;
    if (!timer) return false;
    auto tick = [&] {
        child.visits = 0;
        QMetaObject::invokeMethod(timer, "timeout", Qt::DirectConnection);
        return child.visits > 0;
    };
    auto capture = [&] { Monitor::captureSnapshot(&window); };
    tick();
    detail::clearReplayScene(source);
    child.slow = true;
    child.visits = 0;
    capture();
    const int visits = child.visits;
    const bool submitted = detail::hasReplaySceneForTest();
    bool ok = visits > 0 && !submitted;
    const bool retried = tick();
    ok &= retried && !detail::hasReplaySceneForTest();
    ok &= !tick();
    capture(); // Normal triggers must not rearm a continuous timeout.
    ok &= !tick() && !detail::hasReplaySceneForTest();
    child.slow = false;
    capture();
    ok &= detail::hasReplaySceneForTest();
    detail::clearReplayScene(source);

    // A successful retry starts a new streak. A normal capture arriving
    // before the tick consumes that retry instead of causing a duplicate.
    child.slow = true;
    capture();
    child.slow = false;
    ok &= tick() && detail::hasReplaySceneForTest();
    ok &= !tick();
    child.slow = true;
    capture();
    child.slow = false;
    capture();
    ok &= !tick();

    child.slow = true;
    detail::clearReplayScene(source);
    capture();
    detail::deactivateAutomaticView(&window);
    detail::activateAutomaticView(&window, {}, false);
    ok &= !tick();
    capture();
    sdk.setReplayImagePrivacy(&window, ReplayImagePrivacy::maskAll);
    ok &= !tick() && !detail::hasReplaySceneForTest();
    sdk.clearReplayPrivacy(&window);
    Monitor::uninstall();

    // A configured node cap is deterministic. Keep bounded output without
    // spending another GUI tick on a scene that cannot grow.
    child.slow = false;
    options.replay.maxNodeCount = 1;
    if (!Monitor::install(options)) return false;
    detail::activateAutomaticView(&window, {}, false);
    capture();
    ok &= detail::hasReplaySceneForTest();
    detail::clearReplayScene(source);
    tick();
    ok &= !detail::hasReplaySceneForTest();
    Monitor::uninstall();
    std::cout << source.toStdString() << " visits=" << visits << " timeout submitted=" << submitted
              << " retried=" << retried << " ok=" << ok << '\n';
    return ok;
}

bool timeoutWidgets() {
    QWidget window;
    SlowWidget child(&window);
    child.resize(120, 80);
    return timeoutCases<WidgetsInstrumentation>(window, child, widgetsMonitorForTest(), "qt_widgets");
}

bool timeoutQml() {
    QQuickWindow window;
    SlowItem child(window.contentItem());
    child.setSize(QSizeF(120, 80));
    return timeoutCases<QmlInstrumentation>(window, child, qmlMonitorForTest(), "qt_qml");
}


bool pixelBudget() {
    detail::ReplayCapture capture(32768);
    for (int id = 1; id <= 3; ++id) {
        QImage image(1024, 1024, QImage::Format_ARGB32);
        image.fill(id == 1 ? Qt::red : Qt::blue);
        capture.addImage(id, std::move(image));
        capture.frames.prepend(QJsonObject{{"id", id}, {"type", "placeholder"}, {"label", "Image"}});
    }
    const auto frames = std::move(capture).finish();
    auto color = [&](int index) {
        const auto data = frames.at(index).toObject().value("base64").toString().toLatin1();
        return QImage::fromData(QByteArray::fromBase64(data), "PNG").pixelColor(0, 0);
    };
    // Two 4 MiB images fit. The third keeps its placeholder even though the
    // PNG would be small. Reversing the frames must preserve node identity.
    return frames.first().toObject().value("type") == "placeholder" &&
        !frames.first().toObject().contains("base64") && color(1) == Qt::blue && color(2) == Qt::red;
}

// QImage invokes its cleanup function when its last owner releases the pixels.
// Pause there to exercise backpressure without timing a particular PNG codec.
struct PixelProbe {
    QRgb pixel = qRgb(10, 20, 30);
    bool worker = false;
    QSemaphore released, resume;

    static void cleanup(void* context) {
        auto& probe = *static_cast<PixelProbe*>(context);
        probe.worker = QThread::currentThread() != qApp->thread();
        probe.released.release();
        if (probe.worker) probe.resume.tryAcquire(1, 5000);
    }

    void submit(QQuickWindow& window, int timestamp) {
        detail::ReplayCapture capture(32768);
        capture.frames.append(QJsonObject{{"id", 1}, {"type", "placeholder"}});
        capture.addImage(1, QImage(reinterpret_cast<uchar*>(&pixel), 1, 1, QImage::Format_RGB32, cleanup, this));
        detail::submitReplayScene("qt_qml", std::move(capture), timestamp, &window);
    }

    bool wait() {
        QElapsedTimer timer;
        timer.start();
        while (timer.elapsed() < 5000) {
            QCoreApplication::processEvents();
            if (released.tryAcquire(1, 5)) return true;
        }
        return false;
    }
};

bool encoding() {
    if (!pixelBudget()) return false;
    QQuickWindow window;
    detail::activateAutomaticView(&window, {}, false);
    static PixelProbe first, superseded, oldView, latest, stale;
    first.submit(window, 1);
    bool ok = first.wait() && first.worker;
    superseded.submit(window, 2);
    oldView.submit(window, 3);
    ok &= superseded.released.tryAcquire() && !superseded.worker;
    QQuickWindow next;
    detail::activateAutomaticView(&next, {}, false);
    latest.submit(next, 4);
    ok &= oldView.released.tryAcquire() && !oldView.worker;
    first.resume.release();
    ok &= latest.wait() && latest.worker;
    stale.submit(next, 5);
    Sdk::instance().setReplayImagePrivacy(&next, ReplayImagePrivacy::maskAll);
    latest.resume.release();
    ok &= stale.wait() && !stale.worker;
    stale.resume.release();
    detail::deactivateAutomaticView(&next);
    detail::clearReplayScene("qt_qml");
    return ok;
}

struct SignalCount : QObject {
    static int receiversOf(QObject* source, const char* signal) {
        auto receivers = &SignalCount::receivers;
        return (source->*receivers)(signal);
    }
};

bool timers(QObject* monitor) {
    const auto children = monitor->findChildren<QTimer*>(QString(), Qt::FindDirectChildrenOnly);
    bool ok = children.size() == 2;
    for (auto* timer : children) {
        const auto count = SignalCount::receiversOf(timer, SIGNAL(timeout()));
        std::cout << "interval=" << timer->interval() << " callbacks=" << count << '\n';
        ok &= timer->isActive() && count == 1;
    }
    return ok;
}

#if defined(GUANCE_WINDOWS_QT_HAS_WEBENGINE)
bool navigate(QWebEnginePage& page, const QString& host) {
    QEventLoop loop;
    QTimer timeout;
    timeout.setSingleShot(true);
    QObject::connect(&timeout, &QTimer::timeout, &loop, &QEventLoop::quit);
    bool loaded = false;
    QObject::connect(&page, &QWebEnginePage::loadFinished, &loop, [&](bool ok) {
        loaded = ok;
        loop.quit();
    });
    timeout.start(5000);
    page.setHtml(QStringLiteral("<title>local</title>"), QUrl("https://" + host + "/"));
    loop.exec();
    return loaded;
}

bool pageLifetime() {
    QWebEnginePage page;
    auto count = [&] { return SignalCount::receiversOf(&page, SIGNAL(destroyed(QObject*))); };
    const auto initial = count();
    for (int i = 0; i < 10; ++i) {
        WebEngineInstrumentation::attach(&page);
        WebEngineInstrumentation::configure({});
        WebEngineInstrumentation::detach(&page);
    }
    std::cout << "page callbacks=" << count() - initial << '\n';
    return count() == initial;
}

bool polling() {
    QWebEnginePage page;
    WebEngineOptions web;
    web.allowedHosts = QStringList{QStringLiteral("app.example.com")};
    WebEngineInstrumentation::configure(web);
    if (!navigate(page, "app.example.com") || !WebEngineInstrumentation::attach(&page)) return false;
    auto* timer = pollTimerForTest(&page);
    if (!timer) return false;
    for (int i = 0; i < 3; ++i) {
        if (!navigate(page, "other.example.com") || timer->isActive()) return false;
        if (!navigate(page, "app.example.com") || !timer->isActive()) return false;
    }
    const auto count = SignalCount::receiversOf(timer, SIGNAL(timeout()));
    std::cout << "poll callbacks=" << count << '\n';
    WebEngineInstrumentation::detach(&page);
    return count == 1;
}
#endif

#if defined(GUANCE_WINDOWS_QT_HAS_NETWORK)
bool networkLifetime() {
    QNetworkAccessManager manager;
    auto count = [&] { return SignalCount::receiversOf(&manager, SIGNAL(destroyed(QObject*))); };
    const auto initial = count();
    for (int i = 0; i < 10; ++i) {
        NetworkInstrumentation::attach(&manager);
        NetworkInstrumentation::detach(&manager);
    }
    NetworkInstrumentation::install({});
    NetworkInstrumentation::attach(&manager);
    NetworkInstrumentation::uninstall();
    std::cout << "network callbacks=" << count() - initial << '\n';
    return count() == initial;
}

class LocalReply final : public QNetworkReply {
public:
    explicit LocalReply(QNetworkAccessManager* parent) : QNetworkReply(parent) {
        setUrl(QUrl("https://app.example.com/data"));
        setOperation(QNetworkAccessManager::GetOperation);
        setAttribute(QNetworkRequest::HttpStatusCodeAttribute, 200);
        setFinished(true);
    }
    void abort() override {}
    qint64 readData(char*, qint64) override { return -1; }
};

bool finishedReplies() {
    QTemporaryDir cache;
    Config config;
    config.datakitUrl = QStringLiteral("http://127.0.0.1:1");
    config.rumAppId = QStringLiteral("qt-replies");
    config.cachePath = cache.path();
    auto& sdk = Sdk::instance();
    if (!cache.isValid() || !sdk.initialize(config)) return false;
    auto events = [&] { return sdk.diagnostics().value("rumEventsEnqueued").toLongLong(); };
    QNetworkAccessManager manager;
    for (int i = 0; i < 50; ++i) new LocalReply(&manager);
    const auto initial = events();
    NetworkInstrumentation::attach(&manager);
    const auto completed = events() - initial;
    NetworkInstrumentation::detach(&manager);
    qDeleteAll(manager.findChildren<QNetworkReply*>(QString(), Qt::FindDirectChildrenOnly));
    const auto total = events() - initial;
    std::cout << "completed before destruction=" << completed << " total=" << total << '\n';
    sdk.shutdown();
    return completed == 50 && total == 50;
}
#endif

bool windowLifetime() {
    for (int i = 0; i < 20; ++i) {
        QQuickWindow window;
        window.show();
        if (qmlWindowConnectionsForTest() < 1) return false;
    }
    std::cout << "subscriptions after closing 20 windows=" << qmlWindowConnectionsForTest() << '\n';
    return qmlWindowConnectionsForTest() == 0;
}

bool privacy() {
    auto& sdk = Sdk::instance();
    QObject target;
    auto count = [&]() { return SignalCount::receiversOf(&target, SIGNAL(destroyed(QObject*))); };
    const int initial = count();
    for (int i = 0; i < 10; ++i) {
        sdk.setReplayTextPrivacy(&target, ReplayTextPrivacy::allow);
        sdk.setReplayImagePrivacy(&target, ReplayImagePrivacy::maskNone);
        sdk.setReplayTouchPrivacy(&target, ReplayTouchPrivacy::hide);
        sdk.setReplayHidden(&target);
    }
    const int attached = count() - initial;
    const bool hidden = sdk.resolvedReplayPrivacy(&target).hidden;
    sdk.clearReplayPrivacy(&target);
    const int cleared = count() - initial;
    std::cout << "privacy callbacks attached=" << attached << " cleared=" << cleared << '\n';
    return attached == 1 && cleared == 0 && hidden && !sdk.resolvedReplayPrivacy(&target).hidden;
}
} // namespace

int main(int argc, char** argv) {
    using namespace guance::qt;
    QApplication app(argc, argv);
    if (argc != 2) return 2;
    const auto scenario = QByteArray(argv[1]);
    if (scenario == "timeout_widgets") return timeoutWidgets() ? 0 : 1;
    if (scenario == "timeout_qml") return timeoutQml() ? 0 : 1;
    if (scenario == "encoding") return encoding() ? 0 : 1;
    if (scenario == "privacy") return privacy() ? 0 : 1;
#if defined(GUANCE_WINDOWS_QT_HAS_WEBENGINE)
    if (scenario == "polling") return polling() ? 0 : 1;
    if (scenario == "page") return pageLifetime() ? 0 : 1;
#endif
#if defined(GUANCE_WINDOWS_QT_HAS_NETWORK)
    if (scenario == "network") return networkLifetime() ? 0 : 1;
    if (scenario == "finished") return finishedReplies() ? 0 : 1;
#endif
    AutomaticInstrumentationOptions options;
    options.enableAutomaticViews = false;
    for (int i = 0; i < 10; ++i) {
        WidgetsInstrumentation::uninstall();
        QmlInstrumentation::uninstall();
        if (!WidgetsInstrumentation::install(options) || !QmlInstrumentation::install(options)) return 2;
    }
    const bool ok = scenario == "windows" ? windowLifetime()
        : (timers(widgetsMonitorForTest()) & timers(qmlMonitorForTest()));
    WidgetsInstrumentation::uninstall();
    QmlInstrumentation::uninstall();
    return ok ? 0 : 1;
}

#include "qt_subscription_smoke.moc"
