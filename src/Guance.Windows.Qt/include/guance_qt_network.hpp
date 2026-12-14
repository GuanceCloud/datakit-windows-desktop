#pragma once

#include "guance_qt.hpp"

#include <QNetworkAccessManager>

namespace guance::qt {

/** QNetworkAccessManager that starts Resources before send and injects Trace headers. */
class GUANCE_WINDOWS_QT_NETWORK_EXPORT GuanceNetworkAccessManager : public QNetworkAccessManager {
    Q_OBJECT
public:
    explicit GuanceNetworkAccessManager(QObject* parent = nullptr);

protected:
    QNetworkReply* createRequest(
        Operation operation,
        const QNetworkRequest& request,
        QIODevice* outgoingData = nullptr) override;
};

/** Controls best-effort Resource discovery for existing QNetworkAccessManager instances. */
class GUANCE_WINDOWS_QT_NETWORK_EXPORT NetworkInstrumentation final {
public:
    static bool install(const AutomaticInstrumentationOptions& options = {});
    static void uninstall();
    static bool isInstalled();
    static void attach(QNetworkAccessManager* manager);
    static void detach(QNetworkAccessManager* manager);
};

} // namespace guance::qt
