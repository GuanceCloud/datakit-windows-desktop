#include "guance_qt.hpp"
#include "guance_qt_network.hpp"
#include "guance_qt_widgets.hpp"
#include "replay_privacy_example.hpp"

#include <QApplication>
#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>
#include <QWidget>

namespace {

guance::qt::Config configuration() {
    guance::qt::Config value;
    value.datakitUrl = qEnvironmentVariable("GUANCE_RUM_DATAKIT_URL");
    value.datawayUrl = qEnvironmentVariable("GUANCE_RUM_DATAWAY_URL");
    value.clientToken = qEnvironmentVariable("GUANCE_RUM_CLIENT_TOKEN");
    value.rumAppId = qEnvironmentVariable("GUANCE_RUM_APP_ID");
    value.serviceName = QStringLiteral("qt-standalone-sample");
    value.sessionReplayEnabled = true;
    return value;
}

} // namespace

int main(int argc, char** argv) {
    QApplication application(argc, argv);
    QString error;
    if (!guance::qt::Sdk::instance().initialize(configuration(), &error)) {
        qCritical("Guance initialization failed: %s", qPrintable(error));
        return 1;
    }

    guance::qt::TraceOptions trace;
    trace.enabled = true;
    trace.allowedUrlPrefixes = QStringList{QStringLiteral("https://example.com/")};
    guance::qt::Sdk::instance().configureTrace(trace);
    guance::qt::Sdk::instance().enableAutomaticInstrumentation({}, &error);

    QWidget window;
    window.setWindowTitle(QStringLiteral("Guance Qt standalone mode"));
    auto* layout = new QVBoxLayout(&window);
    layout->addWidget(new QLabel(QStringLiteral("Qt owns the Native SDK Handle."), &window));
    layout->addWidget(createReplayPrivacyExample(&window, QStringLiteral("synthetic-qt-secret-standalone")));
    auto* button = new QPushButton(QStringLiteral("Record manual Action"), &window);
    layout->addWidget(button);
    QObject::connect(button, &QPushButton::clicked, []() {
        guance::qt::Sdk::instance().addAction(QStringLiteral("Standalone manual Action"), QStringLiteral("custom"), 0);
    });
    window.show();
    return application.exec();
}
