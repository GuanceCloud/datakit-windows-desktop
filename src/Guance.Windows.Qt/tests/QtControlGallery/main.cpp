#include "guance_qt.hpp"
#include "../../src/guance_qt_internal.hpp"
#include "../../src/guance_qt_replay_scene.hpp"
#include "../qt_control_catalog.hpp"

#include <QQmlComponent>
#include <QQmlEngine>
#include <QQmlContext>
#include <QQuickItem>
#include <QQuickWindow>
#include <QSaveFile>
#include <QPointer>
#include <QCryptographicHash>
#include <QWebEnginePage>
#include <QWebEngineView>
#include <memory>

using namespace guance::qt;
using namespace guance::qt::coverage;

namespace {
struct Entry {
    QString family, name, category, qml;
    std::function<QWidget*()> create;
    QString key() const { return family + "/" + name; }
};

bool saveJson(const QString& path, const QJsonObject& value) {
    QSaveFile file(path);
    const bool saved = file.open(QIODevice::WriteOnly) && file.write(QJsonDocument(value).toJson(QJsonDocument::Indented)) >= 0 && file.commit();
    if (!saved)
        qWarning().noquote() << "Cannot save regression record:" << path;
    return saved;
}

class Gallery final : public QMainWindow {
public:
    explicit Gallery(QString output, QString runtime, bool smoke) : smoke(smoke) {
        setWindowTitle(QStringLiteral("Qt 控件人工回归 · Qt ") + QT_VERSION_STR);
        resize(1300, 900);
        outputRoot = output.isEmpty() ? QCoreApplication::applicationDirPath() + "/qt-control-regression" : QFileInfo(output).absoluteFilePath();
        if (smoke) outputRoot += "/smoke";
        QDir().mkpath(outputRoot);
        QFile adapter(QCoreApplication::applicationDirPath() + "/guance_windows_qt.dll");
        if (adapter.open(QIODevice::ReadOnly)) adapterHash = QString::fromLatin1(QCryptographicHash::hash(adapter.readAll(), QCryptographicHash::Sha256).toHex());
        const QString renderer = runtime.isEmpty() ? QCoreApplication::applicationDirPath() + "/qt-control-gallery-runtime.html" : QFileInfo(runtime).absoluteFilePath();
        QFile rendererFile(renderer);
        if (rendererFile.open(QIODevice::ReadOnly)) rendererHash = QString::fromLatin1(QCryptographicHash::hash(rendererFile.readAll(), QCryptographicHash::Sha256).toHex());
        for (const auto& item : widgetCases()) {
            if (item.name == "QVideoWidget") continue;
            entries.append({"widgets", item.name, categoryFor(item.name), {}, item.create});
        }
        for (const auto& item : qmlCases()) entries.append({"qml", item.first, categoryFor(item.first), item.second, {}});
        std::stable_sort(entries.begin(), entries.end(), [](const Entry& a, const Entry& b) {
            if (a.family != b.family) return a.family > b.family; // Widgets first.
            if (a.category != b.category) return a.category < b.category;
            return a.name < b.name;
        });
        buildUi();
        loadResults();
        newRound(false);
        buildTree();
        connect(replay->page(), &QWebEnginePage::loadFinished, this, [this](bool ok) {
            if (!ok) { statusBar()->showMessage(QStringLiteral("回放转换器加载失败，请查看使用说明")); if (this->smoke) qApp->exit(8); return; }
            replay->page()->runJavaScript("typeof window.renderScene === 'function'", [this](const QVariant& value) {
                rendererReady = value.toBool();
                if (!rendererReady) { statusBar()->showMessage(QStringLiteral("回放转换器未准备；可操作原始控件和导出图元")); if (this->smoke) qApp->exit(9); return; }
                if (this->smoke) startSmoke(); else capture(false);
            });
        });
        if (QFile::exists(renderer)) replay->load(QUrl::fromLocalFile(renderer));
        else replay->setHtml(QStringLiteral("<p>回放转换器未准备。请按人工回归使用说明生成本地转换器文件。</p>"));
        connect(&refresh, &QTimer::timeout, this, [this] { if (!busy) capture(false); });
        refresh.setInterval(500);
        if (smoke) QTimer::singleShot(45000, this, [] { qApp->exit(10); });
    }

    ~Gallery() override { clearPreview(); }

private:
    QList<Entry> entries;
    QTreeWidget* tree = nullptr;
    QLineEdit* search = nullptr;
    QLabel *route = nullptr, *limitation = nullptr, *roundLabel = nullptr, *summary = nullptr;
    QWidget* originalPane = nullptr;
    QVBoxLayout* originalLayout = nullptr;
    QWebEngineView* replay = nullptr;
    QSplitter* compare = nullptr;
    QListWidget* steps = nullptr;
    QLineEdit* notes = nullptr;
    QTableWidget* resultTable = nullptr;
    QCheckBox *mask = nullptr, *allowImages = nullptr, *disabled = nullptr, *realtime = nullptr;
    QWidget* stateBar = nullptr;
    QLabel* stateCaption = nullptr;
    QList<QPushButton*> stateButtons;
    QPushButton *openButton = nullptr, *closeButton = nullptr;
    QWidget* liveRoot = nullptr;
    QWidget* liveWidget = nullptr;
    QWidget* quickContainer = nullptr;
    QQuickWindow* quick = nullptr;
    QQmlEngine* engine = nullptr;
    QQuickItem* quickRoot = nullptr;
    QObject* liveObject = nullptr;
    QJsonObject records;
    QString outputRoot, roundDir, roundId, adapterHash, rendererHash;
    QHash<QString, QString> drafts;
    int selected = -1, generation = 0;
    bool rendererReady = false, busy = false, smoke = false;
    bool lastTruncated = false, lastEvidenceComplete = false;
    QStringList smokeCases;
    int smokeIndex = 0;
    QTimer refresh;
    QPointer<QObject> privacyRoot;
    bool appliedMask = true;
    bool appliedImages = false;
    std::unique_ptr<detail::ReplayNodeIds> identities = std::make_unique<detail::ReplayNodeIds>();

    void buildUi() {
        auto* center = new QWidget;
        auto* layout = new QVBoxLayout(center);
        auto* title = new QLabel(QStringLiteral("按分类逐项操作 → 捕获对照 → 记录结论"));
        QFont titleFont = title->font(); titleFont.setPointSize(15); titleFont.setBold(true); title->setFont(titleFont);
        layout->addWidget(title);
        auto* hint = new QLabel(QStringLiteral("离线回归，使用合成测试数据。左侧按框架和控件类别导航，每次只呈现一个测试用例。"));
        layout->addWidget(hint);
        auto* splitter = new QSplitter;
        auto* navigation = new QWidget;
        auto* navLayout = new QVBoxLayout(navigation);
        navLayout->setContentsMargins(0, 0, 4, 0);
        search = new QLineEdit; search->setPlaceholderText(QStringLiteral("搜索控件或分类")); navLayout->addWidget(search);
        tree = new QTreeWidget; tree->setHeaderHidden(true); navLayout->addWidget(tree);
        summary = new QLabel; summary->setWordWrap(true); navLayout->addWidget(summary);
        splitter->addWidget(navigation);
        auto* tabs = new QTabWidget;
        auto* work = new QWidget;
        auto* workLayout = new QVBoxLayout(work);
        route = new QLabel; route->setWordWrap(true); workLayout->addWidget(route);
        auto* actions = new QHBoxLayout;
        auto* captureButton = new QPushButton(QStringLiteral("捕获并对照"));
        actions->addWidget(captureButton);
        auto* exportButton = new QPushButton(QStringLiteral("导出当前证据")); actions->addWidget(exportButton);
        auto* resetButton = new QPushButton(QStringLiteral("重置本例")); actions->addWidget(resetButton);
        realtime = new QCheckBox(QStringLiteral("实时对照")); actions->addWidget(realtime);
        mask = new QCheckBox(QStringLiteral("隐私遮罩")); actions->addWidget(mask);
        allowImages = new QCheckBox(QStringLiteral("允许图片")); actions->addWidget(allowImages);
        disabled = new QCheckBox(QStringLiteral("禁用控件")); actions->addWidget(disabled);
        actions->addStretch(); workLayout->addLayout(actions);
        stateBar = new QWidget; auto* states = new QHBoxLayout(stateBar); states->setContentsMargins(0, 0, 0, 0);
        stateCaption = new QLabel(QStringLiteral("数值/状态辅助：")); states->addWidget(stateCaption);
        for (int i = 0; i < 3; ++i) {
            auto* button = new QPushButton(QStringList{QStringLiteral("最小 / 初始"), QStringLiteral("中间"), QStringLiteral("最大 / 末端")}.at(i));
            connect(button, &QPushButton::clicked, this, [this, i] { applyState(i); }); states->addWidget(button);
            stateButtons.append(button);
        }
        auto* open = new QPushButton(QStringLiteral("打开弹层")); auto* close = new QPushButton(QStringLiteral("关闭弹层"));
        openButton = open; closeButton = close;
        connect(open, &QPushButton::clicked, this, [this] { popup(true); }); connect(close, &QPushButton::clicked, this, [this] { popup(false); });
        states->addWidget(open); states->addWidget(close); states->addStretch(); workLayout->addWidget(stateBar);
        compare = new QSplitter;
        auto* original = new QGroupBox(QStringLiteral("原始控件 · 可直接操作"));
        original->setMinimumWidth(380);
        originalLayout = new QVBoxLayout(original);
        originalPane = original;
        compare->addWidget(original);
        auto* playback = new QGroupBox(QStringLiteral("回放图元 · Web Console 转换器"));
        playback->setMinimumWidth(380);
        auto* playbackLayout = new QVBoxLayout(playback); replay = new QWebEngineView; playbackLayout->addWidget(replay); compare->addWidget(playback);
        compare->setStretchFactor(0, 1); compare->setStretchFactor(1, 1); compare->setSizes({480, 480}); workLayout->addWidget(compare, 1);
        steps = new QListWidget; steps->setWordWrap(true); steps->setMaximumHeight(115); workLayout->addWidget(steps);
        limitation = new QLabel; limitation->setWordWrap(true); workLayout->addWidget(limitation);
        notes = new QLineEdit; notes->setPlaceholderText(QStringLiteral("记录实际表现、异常步骤、主题或缩放等条件")); workLayout->addWidget(notes);
        auto* verdicts = new QHBoxLayout;
        for (const auto& verdict : QStringList{QStringLiteral("通过"), QStringLiteral("异常"), QStringLiteral("待验证")}) {
            auto* button = new QPushButton(QStringLiteral("记录：") + verdict);
            connect(button, &QPushButton::clicked, this, [this, verdict] { record(verdict); }); verdicts->addWidget(button);
        }
        auto* next = new QPushButton(QStringLiteral("下一项")); connect(next, &QPushButton::clicked, this, [this] { if (!busy) selectIndex((selected + 1) % entries.size()); }); verdicts->addWidget(next);
        workLayout->addLayout(verdicts);
        tabs->addTab(work, QStringLiteral("操作与对照"));
        resultTable = new QTableWidget;
        resultTable->setColumnCount(5); resultTable->setHorizontalHeaderLabels({QStringLiteral("框架"), QStringLiteral("分类"), QStringLiteral("控件"), QStringLiteral("结论"), QStringLiteral("说明")});
        resultTable->horizontalHeader()->setStretchLastSection(true); resultTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
        tabs->addTab(resultTable, QStringLiteral("本轮回归记录"));
        connect(resultTable, &QTableWidget::cellDoubleClicked, this, [this, tabs](int row, int) { if (!busy) { selectIndex(row); tabs->setCurrentIndex(0); } });
        splitter->addWidget(tabs); splitter->setStretchFactor(1, 1); splitter->setSizes({235, 1020}); layout->addWidget(splitter, 1);
        auto* footer = new QHBoxLayout;
        roundLabel = new QLabel; roundLabel->setTextInteractionFlags(Qt::TextSelectableByMouse); roundLabel->setWordWrap(true); footer->addWidget(roundLabel, 1);
        auto* newButton = new QPushButton(QStringLiteral("开始新一轮")); footer->addWidget(newButton); layout->addLayout(footer);
        setCentralWidget(center);
        connect(captureButton, &QPushButton::clicked, this, [this] { capture(false); });
        connect(exportButton, &QPushButton::clicked, this, [this] { capture(true); });
        connect(resetButton, &QPushButton::clicked, this, [this] { if (!busy && selected >= 0) showEntry(selected); });
        connect(realtime, &QCheckBox::toggled, this, [this](bool value) { if (value) refresh.start(); else refresh.stop(); });
        connect(mask, &QCheckBox::toggled, this, [this] { capture(false); });
        connect(allowImages, &QCheckBox::toggled, this, [this] { capture(false); });
        connect(disabled, &QCheckBox::toggled, this, [this](bool value) { if (liveWidget) liveWidget->setEnabled(!value); if (liveObject) liveObject->setProperty("enabled", !value); capture(false); });
        connect(search, &QLineEdit::textChanged, this, [this](const QString& query) { filterTree(query); });
        connect(tree, &QTreeWidget::currentItemChanged, this, [this](QTreeWidgetItem* item) { if (item && item->data(0, Qt::UserRole).isValid()) showEntry(item->data(0, Qt::UserRole).toInt()); });
        connect(newButton, &QPushButton::clicked, this, [this] { if (!busy && QMessageBox::question(this, QStringLiteral("新一轮回归"), QStringLiteral("现有记录会保留到原目录。开始新的空白回归轮次？")) == QMessageBox::Yes) newRound(true); });
    }

    void buildTree() {
        tree->clear();
        QHash<QString, QTreeWidgetItem*> parents;
        for (int index = 0; index < entries.size(); ++index) {
            const auto& entry = entries.at(index);
            const QString familyLabel = entry.family == "widgets" ? QStringLiteral("Qt Widgets") : QStringLiteral("Qt Quick / QML");
            if (!parents.contains(entry.family)) parents[entry.family] = new QTreeWidgetItem(tree, {familyLabel});
            const QString group = entry.family + entry.category;
            if (!parents.contains(group)) parents[group] = new QTreeWidgetItem(parents[entry.family], {entry.category});
            auto* leaf = new QTreeWidgetItem(parents[group], {entry.name}); leaf->setData(0, Qt::UserRole, index);
            const auto verdict = records.value(entry.key()).toObject().value("verdict").toString();
            if (!verdict.isEmpty()) { leaf->setText(0, entry.name + " · " + verdict); leaf->setForeground(0, verdict == QStringLiteral("异常") ? QColor(190, 65, 45) : verdict == QStringLiteral("通过") ? QColor(25, 130, 80) : QColor(100, 110, 125)); }
        }
        parents.value("widgets")->setExpanded(true);
        updateResults();
        selectIndex(selected < 0 ? 0 : selected);
    }

    void filterTree(const QString& query) {
        for (int f = 0; f < tree->topLevelItemCount(); ++f) {
            auto* family = tree->topLevelItem(f); bool familyVisible = false;
            for (int g = 0; g < family->childCount(); ++g) {
                auto* group = family->child(g); bool groupVisible = false;
                for (int c = 0; c < group->childCount(); ++c) {
                    auto* leaf = group->child(c);
                    const bool show = (family->text(0) + group->text(0) + leaf->text(0)).contains(query, Qt::CaseInsensitive);
                    leaf->setHidden(!show); groupVisible |= show;
                }
                group->setHidden(!groupVisible); if (!query.isEmpty() && groupVisible) group->setExpanded(true); familyVisible |= groupVisible;
            }
            family->setHidden(!familyVisible); if (!query.isEmpty() && familyVisible) family->setExpanded(true);
        }
    }

    void selectIndex(int index) {
        QTreeWidgetItemIterator iterator(tree);
        while (*iterator) {
            auto* item = *iterator;
            if (item->data(0, Qt::UserRole).isValid() && item->data(0, Qt::UserRole).toInt() == index) {
                if (search->text().isEmpty()) for (int f = 0; f < tree->topLevelItemCount(); ++f) {
                    auto* family = tree->topLevelItem(f); family->setExpanded(family == item->parent()->parent());
                    for (int g = 0; g < family->childCount(); ++g) family->child(g)->setExpanded(family->child(g) == item->parent());
                }
                item->parent()->setExpanded(true); item->parent()->parent()->setExpanded(true); tree->setCurrentItem(item); tree->scrollToItem(item); return;
            }
            ++iterator;
        }
    }

    void clearPreview() {
        ++generation;
        if (quickContainer) { delete quickContainer; quickContainer = nullptr; quick = nullptr; quickRoot = nullptr; }
        if (engine) { delete engine; engine = nullptr; }
        if (liveRoot) { delete liveRoot; liveRoot = nullptr; }
        liveWidget = nullptr; liveObject = nullptr;
    }

    void showEntry(int index) {
        if (selected >= 0) drafts.insert(entries.at(selected).key(), notes->text());
        clearPreview(); selected = index; identities = std::make_unique<detail::ReplayNodeIds>();
        const auto& entry = entries.at(index);
        const bool hasStates = entry.category.startsWith("01") || entry.category.startsWith("03");
        const bool hasPopup = entry.name == "QMenu" || QStringList{"Menu", "Popup", "Dialog", "ToolTip"}.contains(entry.name);
        stateCaption->setVisible(hasStates); for (auto* button : stateButtons) button->setVisible(hasStates);
        openButton->setVisible(hasPopup); closeButton->setVisible(hasPopup); stateBar->setVisible(hasStates || hasPopup);
        route->setText((entry.family == "widgets" ? QStringLiteral("Qt Widgets") : QStringLiteral("Qt Quick / QML")) + "  ›  " + entry.category + "  ›  " + entry.name);
        steps->clear(); int number = 1; for (const auto& step : manualSteps(entry.name)) steps->addItem(QString::number(number++) + ". " + step);
        limitation->setText(QStringLiteral("本轮标准：主要内容有对应可见元素即可通过；字体、颜色、主题和动画差异仅记备注。 ") + limitationFor(entry.name));
        notes->setText(drafts.value(entry.key(), records.value(entry.key()).toObject().value("note").toString()));
        if (entry.family == "widgets") {
            if(entry.name=="QPrintDialog" || entry.name=="QPageSetupDialog") {
                limitation->setText(QStringLiteral("⚠️ Windows 原生打印/页面设置对话框不能嵌入此画廊；需独立原生窗口配对采集，不自动打开或提交打印。"));
                return;
            }
            liveRoot = new QWidget; liveRoot->setAutoFillBackground(true); auto* layout = new QVBoxLayout(liveRoot);
            liveWidget = entry.create(); liveWidget->setParent(liveRoot, Qt::Widget); liveWidget->setEnabled(!disabled->isChecked()); layout->addWidget(liveWidget);
            prepareManualData(liveWidget);
            const bool stretch = qobject_cast<QAbstractScrollArea*>(liveWidget) || entry.category.startsWith("05") || entry.name == "QCalendarWidget";
            if (!stretch) {
                layout->setAlignment(Qt::AlignTop); liveWidget->setMaximumWidth(420);
                if (qobject_cast<QDial*>(liveWidget)) liveWidget->setFixedSize(160, 160);
                if (qobject_cast<QLCDNumber*>(liveWidget)) liveWidget->setFixedHeight(140);
                layout->addStretch();
            }
            originalLayout->addWidget(liveRoot); liveRoot->show();
        } else {
            engine = new QQmlEngine(this);
            auto* tableModel=model(engine);
            auto* treeModel=model(engine); treeModel->item(0)->appendRow(new QStandardItem("Tree child"));
            engine->rootContext()->setContextProperty("fixtureTableModel",tableModel);
            engine->rootContext()->setContextProperty("fixtureTreeModel",treeModel);
            engine->rootContext()->setContextProperty("fixtureSelectionModel",new QItemSelectionModel(tableModel,engine));
            QQmlComponent component(engine);
            const QString source = qmlFixtureDocument(entry.name,entry.qml,450,340);
            component.setData(source.toUtf8(), QUrl("qrc:/manual-control-gallery.qml"));
            auto* object=component.create();
            if (!object) { statusBar()->showMessage(component.errorString()); return; }
            quick=qobject_cast<QQuickWindow*>(object);
            if(quick) quickRoot=quick->contentItem();
            else {
                quick=new QQuickWindow; quick->resize(450,340);
                quickRoot=qobject_cast<QQuickItem*>(object);
                quickRoot->setParent(quick->contentItem()); quickRoot->setParentItem(quick->contentItem());
            }
            quickContainer = QWidget::createWindowContainer(quick); quickContainer->setMinimumSize(380, 240); originalLayout->addWidget(quickContainer);
            auto* host = quickRoot->findChild<QQuickItem*>("galleryHost");
            if (host && !host->childItems().isEmpty()) liveObject = host->childItems().first();
            if (QStringList{"Menu", "Popup", "Dialog", "ToolTip", "Drawer"}.contains(entry.name))
                for (auto* object : quickRoot->findChildren<QObject*>()) if (object->metaObject()->indexOfProperty("opened") >= 0) { liveObject = object; if (object->metaObject()->indexOfProperty("popupType") >= 0) object->setProperty("popupType", 0); QMetaObject::invokeMethod(object, "open"); }
            if (liveObject) liveObject->setProperty("enabled", !disabled->isChecked());
            if (liveObject && QStringList{"ListView", "GridView", "Tumbler"}.contains(entry.name)) {
                QStringList values; for (int row = 1; row <= 80; ++row) values.append(QStringLiteral("Row %1 · 回归数据").arg(row));
                liveObject->setProperty("model", values);
            }
            quickContainer->show();
        }
        compare->setSizes({480, 480});
        const int current = generation;
        QTimer::singleShot(120, this, [this, current] { if (current == generation && !busy) capture(false); });
    }

    void prepareManualData(QWidget* control) {
        if (auto* list = qobject_cast<QListWidget*>(control)) {
            for (int row = list->count(); row < 80; ++row) {
                auto* item = new QListWidgetItem(QStringLiteral("List item %1").arg(row + 1), list);
                item->setFlags(item->flags() | Qt::ItemIsEditable);
                if (row % 4 == 0) item->setCheckState(row % 8 == 0 ? Qt::Checked : Qt::Unchecked);
            }
        } else if (auto* table = qobject_cast<QTableWidget*>(control)) {
            table->setRowCount(80); table->setColumnCount(8);
            table->setHorizontalHeaderLabels({"Name", "Status", "Checked", "Icon", "Value", "Category", "Notes", "Last column"});
            for (int row = 0; row < 80; ++row) for (int column = 0; column < 8; ++column) {
                if (table->item(row, column)) continue;
                auto* item = new QTableWidgetItem(column == 0 ? QStringLiteral("cell-%1").arg(row) : QStringLiteral("R%1 C%2").arg(row + 1).arg(column + 1));
                if (column == 2) item->setCheckState(row % 2 ? Qt::Checked : Qt::Unchecked);
                if (column == 3) item->setIcon(style()->standardIcon(QStyle::SP_FileIcon));
                table->setItem(row, column, item);
            }
            table->setSortingEnabled(true);
        } else if (auto* tree = qobject_cast<QTreeWidget*>(control)) {
            for (int row = 1; row <= 30; ++row) {
                auto* parent = new QTreeWidgetItem(tree, {QStringLiteral("Parent %1").arg(row)});
                for (int child = 1; child <= 4; ++child) new QTreeWidgetItem(parent, {QStringLiteral("Child %1.%2").arg(row).arg(child)});
                parent->setExpanded(row < 4);
            }
            tree->setSortingEnabled(true);
        } else if (auto* view = qobject_cast<QAbstractItemView*>(control)) {
            if (auto* data = qobject_cast<QStandardItemModel*>(view->model())) {
                const bool table = qobject_cast<QTableView*>(view) != nullptr;
                data->setColumnCount(table ? 8 : 2);
                if (table) data->setHorizontalHeaderLabels({"Name", "Status", "Value", "Category", "Owner", "Created", "Notes", "Last column"});
                for (int row = data->rowCount(); row < 80; ++row) {
                    auto* item = new QStandardItem(QStringLiteral("record-%1").arg(row));
                    if (qobject_cast<QTreeView*>(view)) for (int child = 1; child <= 3; ++child) item->appendRow(new QStandardItem(QStringLiteral("Nested %1.%2").arg(row).arg(child)));
                    data->setItem(row, 0, item);
                    for (int column = 1; column < data->columnCount(); ++column) data->setItem(row, column, new QStandardItem(QStringLiteral("R%1 C%2").arg(row + 1).arg(column + 1)));
                }
                if (table) for (int row = 0; row < 80; ++row) for (int column = 0; column < 8; ++column)
                    if (!data->item(row, column)) data->setItem(row, column, new QStandardItem(QStringLiteral("R%1 C%2").arg(row + 1).arg(column + 1)));
                if (table) { auto* tableView = qobject_cast<QTableView*>(view); tableView->setSortingEnabled(true); }
            }
        } else if (auto* plain = qobject_cast<QPlainTextEdit*>(control)) {
            QString text = plain->toPlainText(); for (int row = 1; row <= 80; ++row) text += QStringLiteral("\nLine %1 · 仅供回归的合成正文").arg(row);
            plain->setPlainText(text);
        } else if (auto* editor = qobject_cast<QTextEdit*>(control)) {
            QString text = editor->toHtml(); for (int row = 1; row <= 80; ++row) text += QStringLiteral("<p>Line %1 · 仅供回归的合成正文</p>").arg(row);
            editor->setHtml(text);
        } else if (auto* scroll = qobject_cast<QScrollArea*>(control)) {
            if (scroll->widget()) scroll->widget()->setMinimumSize(1000, 1600);
        }
    }

    void applyState(int stage) {
        const qreal fraction = stage * .5;
        if (auto* slider = qobject_cast<QAbstractSlider*>(liveWidget)) slider->setValue(qRound(slider->minimum() + fraction * (slider->maximum() - slider->minimum())));
        else if (auto* progress = qobject_cast<QProgressBar*>(liveWidget)) progress->setValue(qRound(progress->minimum() + fraction * (progress->maximum() - progress->minimum())));
        else if (auto* spin = qobject_cast<QSpinBox*>(liveWidget)) spin->setValue(qRound(spin->minimum() + fraction * (spin->maximum() - spin->minimum())));
        else if (auto* spin = qobject_cast<QDoubleSpinBox*>(liveWidget)) spin->setValue(spin->minimum() + fraction * (spin->maximum() - spin->minimum()));
        else if (auto* date = qobject_cast<QDateTimeEdit*>(liveWidget)) date->setDateTime(QDateTime(QDate(2026, 11, 16).addDays(stage), QTime(10 + stage, 30)));
        else if (auto* calendar = qobject_cast<QCalendarWidget*>(liveWidget)) calendar->setSelectedDate(QDate(2026, 11, 16).addDays(stage));
        else if (auto* check = qobject_cast<QCheckBox*>(liveWidget)) { check->setTristate(true); check->setCheckState(static_cast<Qt::CheckState>(stage)); }
        else if (auto* button = qobject_cast<QAbstractButton*>(liveWidget)) button->setChecked(stage > 0);
        else if (auto* combo = qobject_cast<QComboBox*>(liveWidget)) combo->setCurrentIndex(qRound(fraction * (combo->count() - 1)));
        else if (auto* lcd = qobject_cast<QLCDNumber*>(liveWidget)) lcd->display(stage * 1234);
        if (liveObject) {
            if (liveObject->metaObject()->indexOfProperty("value") >= 0) { const qreal from = liveObject->property("from").isValid() ? liveObject->property("from").toDouble() : 0; const qreal to = liveObject->property("to").isValid() ? liveObject->property("to").toDouble() : 1; liveObject->setProperty("value", from + fraction * (to - from)); }
            if (liveObject->metaObject()->indexOfProperty("checked") >= 0) liveObject->setProperty("checked", stage > 0);
            if (liveObject->metaObject()->indexOfProperty("currentIndex") >= 0) liveObject->setProperty("currentIndex", qRound(fraction * std::max(0, liveObject->property("count").toInt() - 1)));
            if (liveObject->metaObject()->indexOfProperty("running") >= 0) liveObject->setProperty("running", stage > 0);
            if (liveObject->metaObject()->indexOfProperty("size") >= 0 && liveObject->metaObject()->indexOfProperty("position") >= 0) liveObject->setProperty("position", fraction * (1 - liveObject->property("size").toDouble()));
            if (auto* first = liveObject->property("first").value<QObject*>()) first->setProperty("value", fraction * .5);
            if (auto* second = liveObject->property("second").value<QObject*>()) second->setProperty("value", .5 + fraction * .5);
        }
        QTimer::singleShot(80, this, [this] { capture(false); });
    }

    void popup(bool open) {
        if (liveObject && liveObject->metaObject()->indexOfProperty("opened") >= 0) QMetaObject::invokeMethod(liveObject, open ? "open" : "close");
        else if (auto* menu = qobject_cast<QMenu*>(liveWidget)) { if (open) menu->popup(menu->mapToGlobal(QPoint(0, menu->height()))); else menu->hide(); }
        QTimer::singleShot(100, this, [this] { capture(false); });
    }

    void capture(bool save, std::function<void(QString)> completed = {}) {
        if (busy || selected < 0 || (!liveRoot && !quickRoot)) return;
        QObject* root = liveRoot ? static_cast<QObject*>(liveRoot) : static_cast<QObject*>(quickRoot);
        const bool newRoot = privacyRoot != root;
        if (newRoot || appliedMask != mask->isChecked()) {
            Sdk::instance().setReplayTextPrivacy(root, mask->isChecked() ? ReplayTextPrivacy::maskAll : ReplayTextPrivacy::allow);
        }
        if (newRoot || appliedImages != allowImages->isChecked()) Sdk::instance().setReplayImagePrivacy(root, allowImages->isChecked() ? ReplayImagePrivacy::maskNone : ReplayImagePrivacy::maskAll);
        privacyRoot = root; appliedMask = mask->isChecked(); appliedImages = allowImages->isChecked();
        ReplayOptions options; bool truncated = false;
        const auto frames = liveRoot ? detail::collectWidgetsReplayScene(liveRoot, options, *identities, &truncated)
                                     : detail::collectQmlReplayScene(quick, options, *identities, &truncated);
        const QSize size = liveRoot ? liveRoot->size() : quick->size();
        const auto& entry = entries.at(selected);
        const QJsonObject scene{{"width", size.width()}, {"height", size.height()}, {"wireframes", frames}, {"truncated", truncated},
            {"framework", entry.family}, {"control", entry.name}, {"category", entry.category}, {"qtVersion", QT_VERSION_STR},
            {"textPrivacy", mask->isChecked() ? "mask-all" : "allow"}, {"imagePrivacy", allowImages->isChecked() ? "allow" : "mask-all"},
            {"devicePixelRatio", liveRoot ? liveRoot->devicePixelRatioF() : quick->devicePixelRatio()},
            {"capturedAt", QDateTime::currentDateTime().toString(Qt::ISODateWithMs)}};
        lastTruncated = truncated;
        QString directory;
        if (save) {
            directory = roundDir + "/evidence/" + entry.family + "-" + entry.name + "-" + QDateTime::currentDateTime().toString("HHmmsszzz"); QDir().mkpath(directory);
            lastEvidenceComplete = saveJson(directory + "/scene.json", scene);
            const QImage original = liveRoot
                ? liveRoot->grab().toImage()
                : quick->grabWindow();
            lastEvidenceComplete = original.save(directory + "/original.png") && lastEvidenceComplete;
        }
        if (!rendererReady) { statusBar()->showMessage(QStringLiteral("转换器未加载，已保留原始图元与截图")); if (completed) completed(directory); return; }
        busy = true;
        if (save) { tree->setEnabled(false); search->setEnabled(false); }
        const int current = generation;
        const int expected = frames.size();
        replay->page()->runJavaScript("window.renderScene(" + QString::fromUtf8(QJsonDocument(scene).toJson(QJsonDocument::Compact)) + ")", [this, current, directory, save, completed, truncated, expected](const QVariant& rendered) {
            if (!rendered.isValid() || rendered.toInt() != expected) {
                lastEvidenceComplete = false; busy = false; tree->setEnabled(true); search->setEnabled(true);
                statusBar()->showMessage(QStringLiteral("回放转换器执行失败，不能记录为通过"));
                if (smoke) qApp->exit(12); else if (completed) completed(directory);
                return;
            }
            QTimer::singleShot(save ? 160 : 0, this, [this, current, directory, save, completed, truncated] {
                if (save && current == generation) lastEvidenceComplete = replay->grab().save(directory + "/replay.png") && lastEvidenceComplete;
                busy = false; tree->setEnabled(true); search->setEnabled(true);
                statusBar()->showMessage(truncated ? QStringLiteral("本次采集达到预算，不能直接记录为完整通过") : save ? QStringLiteral("证据已保存：") + directory : QStringLiteral("对照已更新；请人工核对后记录结论"));
                if (completed) completed(directory);
            });
        });
    }

    void record(const QString& verdict) {
        if (selected < 0 || busy) return;
        if (verdict == QStringLiteral("通过") && !rendererReady) { QMessageBox::information(this, QStringLiteral("尚不能判定通过"), QStringLiteral("回放转换器尚未加载，请先完成对照。")); return; }
        const auto entry = entries.at(selected); const QString note = notes->text();
        capture(true, [this, entry, verdict, note](const QString& evidence) {
            const bool incomplete = lastTruncated || !lastEvidenceComplete;
            const auto finalVerdict = incomplete && verdict == QStringLiteral("通过") ? QStringLiteral("待验证") : verdict;
            records.insert(entry.key(), QJsonObject{{"family", entry.family}, {"category", entry.category}, {"control", entry.name}, {"verdict", finalVerdict}, {"note", note + (incomplete ? QStringLiteral(" [采集截断或证据未完整保存]") : QString())}, {"evidence", evidence}, {"time", QDateTime::currentDateTime().toString(Qt::ISODate)}});
            saveResults(); buildTree();
        });
    }

    void loadResults() {
        if (smoke) return;
        QFile file(outputRoot + "/latest.json"); if (!file.open(QIODevice::ReadOnly)) return;
        const auto saved = QJsonDocument::fromJson(file.readAll()).object();
        if (saved.value("qtVersion").toString() != QT_VERSION_STR || saved.value("adapterSha256").toString() != adapterHash || saved.value("rendererSha256").toString() != rendererHash) return;
        const QString savedDirectory = QDir::cleanPath(saved.value("directory").toString()).replace('\\', '/');
        const QString root = QDir::cleanPath(outputRoot).replace('\\', '/') + '/';
        if (!savedDirectory.startsWith(root, Qt::CaseInsensitive)) return;
        records = saved.value("results").toObject(); roundId = saved.value("roundId").toString(); roundDir = savedDirectory;
    }

    void newRound(bool reset) {
        if (reset) { records = {}; drafts.clear(); notes->clear(); roundId.clear(); }
        if (roundId.isEmpty()) { roundId = QDateTime::currentDateTime().toString("yyyyMMdd-HHmmsszzz"); roundDir = outputRoot + "/" + roundId; }
        QDir().mkpath(roundDir); roundLabel->setText(QStringLiteral("本轮记录：") + roundDir); saveResults();
        if (reset) buildTree();
    }

    void saveResults() {
        const QJsonObject value{{"roundId", roundId}, {"qtVersion", QT_VERSION_STR}, {"adapterSha256", adapterHash}, {"rendererSha256", rendererHash}, {"directory", roundDir}, {"automatedSmoke", smoke}, {"results", records}};
        const bool saved = saveJson(roundDir + "/results.json", value) && saveJson(outputRoot + "/latest.json", value);
        if (!saved) statusBar()->showMessage(QStringLiteral("记录未能完整保存，请检查输出目录权限"));
        QSaveFile csv(roundDir + "/results.csv");
        if (csv.open(QIODevice::WriteOnly)) {
            csv.write("\xef\xbb\xbf"); csv.write("framework,category,control,verdict,note,evidence,time\r\n");
            for (const auto& entry : entries) {
                auto record = records.value(entry.key()).toObject(); QStringList fields;
                record.insert("family", entry.family); record.insert("category", entry.category); record.insert("control", entry.name);
                if (!record.contains("verdict")) record.insert("verdict", QStringLiteral("未测"));
                for (const auto& key : QStringList{"family", "category", "control", "verdict", "note", "evidence", "time"}) { QString text = record.value(key).toString(); text.replace('"', "\"\""); fields.append('"' + text + '"'); }
                csv.write((fields.join(',') + "\r\n").toUtf8());
            }
            csv.commit();
        }
        updateResults();
    }

    void updateResults() {
        resultTable->setRowCount(entries.size()); int passed = 0, failed = 0;
        for (int row = 0; row < entries.size(); ++row) {
            const auto& entry = entries.at(row); const auto result = records.value(entry.key()).toObject();
            const auto verdict = result.value("verdict").toString(QStringLiteral("未测"));
            if (verdict == QStringLiteral("通过")) ++passed; if (verdict == QStringLiteral("异常")) ++failed;
            const QStringList values{entry.family, entry.category, entry.name, verdict, result.value("note").toString()};
            for (int column = 0; column < values.size(); ++column) resultTable->setItem(row, column, new QTableWidgetItem(values.at(column)));
        }
        summary->setText(QStringLiteral("共 %1 项\n通过 %2 · 异常 %3 · 其余待测/待验证").arg(entries.size()).arg(passed).arg(failed));
    }

    void startSmoke() {
        smokeCases = QStringList{"widgets/QCheckBox", "widgets/QTableView", "qml/Slider", "qml/ListView", "qml/Canvas", "widgets/QDialog", "qml/Image", "qml/Page", "qml/MenuBarItem", "qml/Window", "qml/ApplicationWindow", "widgets/QLabel"};
        smokeNext();
    }

    void smokeNext() {
        if (busy) { QTimer::singleShot(100, this, [this] { smokeNext(); }); return; }
        if (smokeIndex == smokeCases.size()) {
            grab().save(roundDir + "/gallery.png");
            saveJson(roundDir + "/smoke.json", {{"cases", smokeIndex}, {"catalogSize", entries.size()}, {"groups", 7}, {"rendererReady", rendererReady}, {"records", records.size()}});
            qInfo().noquote() << "GALLERY_SMOKE" << roundDir;
            QTimer::singleShot(100, this, [] { qApp->quit(); }); return;
        }
        const QString key = smokeCases.at(smokeIndex++);
        for (int index = 0; index < entries.size(); ++index) if (entries.at(index).key() == key) { selectIndex(index); break; }
        applyState((smokeIndex - 1) % 3);
        QTimer::singleShot(250, this, [this, key] { smokeCapture(key); });
    }

    void smokeCapture(const QString& key) {
        if (busy) { QTimer::singleShot(100, this, [this, key] { smokeCapture(key); }); return; }
        capture(true, [this, key](const QString& evidence) {
            if (!lastEvidenceComplete) { qApp->exit(11); return; }
            const auto& entry = entries.at(selected);
            records.insert(key, QJsonObject{{"family", entry.family}, {"category", entry.category}, {"control", entry.name},
                {"verdict", QStringLiteral("待验证")}, {"note", QStringLiteral("自动检查仅验证工具与证据导出，不代替人工结论")}, {"evidence", evidence}});
            saveResults(); QTimer::singleShot(50, this, [this] { smokeNext(); });
        });
    }
};
} // namespace

int main(int argc, char** argv) {
    QCoreApplication::setAttribute(Qt::AA_ShareOpenGLContexts);
    QApplication app(argc, argv);
    app.setApplicationName("QtControlRegression");
    const auto arguments = app.arguments();
    const auto option = [&](const QString& name) { const int index = arguments.indexOf(name); return index < 0 ? QString() : arguments.value(index + 1); };
    Gallery gallery(option("--output"), option("--renderer"), arguments.contains("--smoke"));
    gallery.show();
    return app.exec();
}
