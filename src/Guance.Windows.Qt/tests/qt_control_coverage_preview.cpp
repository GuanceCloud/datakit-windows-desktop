// Offline visual QA for the coverage report using the existing Qt WebEngine.
// This helper is built on demand and is deliberately not part of CTest.
#include <QApplication>
#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QImage>
#include <QPainter>
#include <QTimer>
#include <QWebEnginePage>
#include <QWebEngineView>
#include <functional>

int main(int argc, char** argv) {
    QApplication app(argc, argv);
    const auto arguments = app.arguments();
    if (arguments.size() < 4) return 2;
    const QString report = QFileInfo(arguments.at(1)).absoluteFilePath();
    const QString output = QFileInfo(arguments.at(2)).absoluteFilePath();
    QDir().mkpath(output);
    QStringList cases = arguments.mid(3);
    if (cases == QStringList{QStringLiteral("--webview")}) {
        QWebEngineView view;
        view.resize(900, 700);
        view.show();
        QObject::connect(&view, &QWebEngineView::loadFinished, &view, [&](bool loaded) {
            if (!loaded) { app.exit(5); return; }
            const auto check = QStringLiteral(
                "const doc = document.querySelector('#scene iframe')?.contentDocument;"
                "Boolean(doc?.querySelector('h2') && doc.querySelector('button') && doc.querySelector('table'))");
            view.page()->runJavaScript(check, [&](const QVariant& ready) {
                if (!ready.toBool()) { app.exit(3); return; }
                QTimer::singleShot(300, &view, [&] {
                    app.exit(view.grab().save(output + "/replay.png") ? 0 : 4);
                });
            });
        });
        QTimer::singleShot(20000, &app, [&] { app.exit(6); });
        view.load(QUrl::fromLocalFile(report));
        return app.exec();
    }
    const bool compact = cases.removeAll("--compact") > 0;
    const bool pair = cases.removeAll("--pair") > 0;
    QWebEngineView view;
    view.resize(pair ? 850 : 1250, compact ? 300 : 650);
    view.show();
    int current = 0;
    QList<QImage> contact;
    int sheet = 0;
    const auto saveContact = [&] {
        if (contact.isEmpty()) return;
        QImage image(view.width(), view.height() * contact.size(), QImage::Format_RGB32);
        image.fill(Qt::white);
        QPainter painter(&image);
        for (int i = 0; i < contact.size(); ++i) painter.drawImage(0, i * view.height(), contact.at(i));
        painter.end();
        image.save(output + QStringLiteral("/overview-%1.png").arg(++sheet, 2, 10, QLatin1Char('0')));
        contact.clear();
    };
    std::function<void()> capture;
    capture = [&] {
        if (current == cases.size()) { saveContact(); view.close(); app.exit(0); return; }
        const QString name = cases.at(current++);
        const QByteArray encoded = QJsonDocument(QJsonArray{name}).toJson(QJsonDocument::Compact);
        QString script = QStringLiteral("document.querySelector('#search').value=%1[0];filter();for(const a of document.querySelectorAll('article'))a.hidden=a.dataset.name!==document.querySelector('#search').value;").arg(QString::fromUtf8(encoded));
        if (compact) script += QStringLiteral("if(!document.querySelector('#compact')){const s=document.createElement('style');s.id='compact';s.textContent='body{margin:0}header,.category,article>p{display:none}article{margin:0;padding:8px;border:0}article h2{font-size:14px;margin:2px 0}article h3{font-size:11px;margin:4px 0}';document.head.append(s);}");
        script += QStringLiteral("document.querySelectorAll('article:not([hidden])').length");
        view.page()->runJavaScript(script, [&, name](const QVariant& value) {
            if (value.toInt() == 0) { app.exit(3); return; }
            QTimer::singleShot(200, &view, [&, name] {
                QString filename = name; filename.replace(' ', '-');
                const auto image = view.grab().toImage();
                if (!image.save(output + "/" + filename + ".png")) { app.exit(4); return; }
                if (compact) { contact.append(image); if (contact.size() == 6) saveContact(); }
                capture();
            });
        });
    };
    QObject::connect(view.page(), &QWebEnginePage::loadFinished, &view, [&](bool ok) { if (!ok) app.exit(5); else capture(); });
    QTimer::singleShot(90000, &app, [&] { app.exit(6); });
    view.load(QUrl::fromLocalFile(report));
    return app.exec();
}
