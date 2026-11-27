#include "control_catalog_page.hpp"
#include "photo_sources.hpp"
#include "qt_control_catalog.hpp"

#include <QQmlComponent>
#include <QQmlContext>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickWindow>
#include <algorithm>
#include <memory>

namespace {
using namespace guance::qt::coverage;

struct ControlGroup {
    QString label;
    QStringList types;
};

// Families use their own terminology. Variants such as QLineEdit-password
// inherit the group of the Qt type they exercise.
const QVector<ControlGroup>& controlGroups(bool quick) {
    static const QVector<ControlGroup> widgets = {
        {"Buttons", {"QPushButton", "QToolButton", "QCommandLinkButton", "QCheckBox", "QRadioButton", "QDialogButtonBox"}},
        {"Input Controls", {"QLineEdit", "QTextEdit", "QPlainTextEdit", "QKeySequenceEdit", "QComboBox", "QFontComboBox", "QSpinBox", "QDoubleSpinBox", "QDateEdit", "QTimeEdit", "QDateTimeEdit", "QSlider", "QScrollBar", "QDial", "QCalendarWidget"}},
        {"Display Widgets", {"QLabel", "QTextBrowser", "QLCDNumber", "QProgressBar"}},
        {"Model/View Widgets", {"QListView", "QTableView", "QTreeView", "QColumnView", "QHeaderView", "QUndoView"}},
        {"Item-Based Widgets", {"QListWidget", "QTableWidget", "QTreeWidget"}},
        {"Containers and Pages", {"QWidget", "QFrame", "QGroupBox", "QScrollArea", "QTabWidget", "QTabBar", "QToolBox", "QStackedWidget", "QSplitter", "QSplitterHandle"}},
        {"Main Windows and Toolbars", {"QMainWindow", "QDockWidget", "QMdiArea", "QMdiSubWindow", "QMenuBar", "QMenu", "QToolBar", "QStatusBar", "QSizeGrip"}},
        {"Dialogs and Wizards", {"QDialog", "QColorDialog", "QFontDialog", "QFileDialog", "QInputDialog", "QMessageBox", "QErrorMessage", "QProgressDialog", "QWizard", "QWizardPage", "QSplashScreen"}},
        {"Printing and Print Preview", {"QPrintDialog", "QPageSetupDialog", "QPrintPreviewDialog", "QPrintPreviewWidget"}},
        {"Graphics and Embedded Views", {"QGraphicsView", "QOpenGLWidget", "QRhiWidget", "QSvgWidget", "QQuickWidget", "QWebEngineView", "QFocusFrame", "QRubberBand"}}
    };
    static const QVector<ControlGroup> qml = {
        {"Buttons", {"Button", "CheckBox", "DelayButton", "RadioButton", "RoundButton", "Switch", "ToolButton"}},
        {"Containers and Navigation", {"ApplicationWindow", "Frame", "GroupBox", "Page", "Pane", "ScrollView", "SplitView", "StackView", "SwipeView", "TabBar", "TabButton", "ToolBar", "ToolSeparator"}},
        {"Delegates", {"CheckDelegate", "ItemDelegate", "RadioDelegate", "SwipeDelegate", "SwitchDelegate", "TreeViewDelegate"}},
        {"Indicators", {"BusyIndicator", "PageIndicator", "ProgressBar", "ScrollBar", "ScrollIndicator"}},
        {"Input Controls", {"ComboBox", "Dial", "RangeSlider", "Slider", "SpinBox", "TextArea", "TextField", "Tumbler"}},
        {"Menus and Popups", {"Dialog", "DialogButtonBox", "Drawer", "Menu", "MenuBar", "MenuBarItem", "MenuItem", "MenuSeparator", "Popup", "ToolTip"}},
        {"Calendar", {"DayOfWeekRow", "MonthGrid", "WeekNumberColumn"}},
        {"Item Views and Selection", {"ListView", "GridView", "PathView", "TableView", "TreeView", "VerticalHeaderView", "HorizontalHeaderView", "SelectionRectangle"}},
        {"Text", {"Label", "Text", "TextInput", "TextEdit"}},
        {"Visual Items, Positioners, and Windows", {"Item", "Rectangle", "Row", "Column", "Grid", "Flow", "Flipable", "Flickable", "Window", "WindowContainer"}},
        {"Images, Painting, and Shaders", {"Image", "BorderImage", "AnimatedImage", "AnimatedSprite", "SpriteSequence", "Canvas", "ShaderEffect", "ShaderEffectSource"}}
    };
    return quick ? qml : widgets;
}

struct Example {
    QString name;
    std::function<QWidget*()> widget;
    QString qml;
};

class CatalogPage final : public QStackedWidget {
public:
    explicit CatalogPage(QWidget* parent) : QStackedWidget(parent) {
        families = new QTabWidget;
        addWidget(families);

        QVector<Example> widgets;
        for (const auto& item : widgetCases())
            widgets.append({item.name, item.create, {}});
        // These components are covered inside composite fixtures in the regression report.
        widgets.append({"QWidget", [] {
            auto* panel = new QWidget;
            (new QVBoxLayout(panel))->addWidget(new QLabel("QWidget content", panel));
            return panel;
        }, {}});
        widgets.append({"QHeaderView", [] {
            auto* table = new QTableView;
            table->setModel(model(table));
            table->horizontalHeader()->setSectionsMovable(true);
            return table;
        }, {}});
        widgets.append({"QTabBar", [] {
            auto* bar = new QTabBar;
            bar->addTab("First tab");
            bar->addTab("Second tab");
            return bar;
        }, {}});
        addFamily("Qt Widgets", widgets, controlGroups(false));

        QVector<Example> quick;
        for (const auto& item : qmlCases())
            quick.append({item.first, {}, item.second});
        quick.append({"Image-photos", {}, "Loader { anchors.fill: parent; source: 'qrc:/qt_acceptance/PhotoExamples.qml' }"});
        quick.append({"TabButton", {}, "TabBar { TabButton { text: 'First' } TabButton { text: 'Second' } }"});
        quick.append({"MenuItem", {}, "MenuItem { text: 'Selectable item'; checkable: true }"});
        quick.append({"MenuSeparator", {}, "Column { MenuItem { text: 'Open' } MenuSeparator { width: 180 } MenuItem { text: 'Save' } }"});
        quick.append({"ToolSeparator", {}, "Row { ToolButton { text: 'Open' } ToolSeparator {} ToolButton { text: 'Save' } }"});
        addFamily("Qt Quick / QML", quick, controlGroups(true));
    }

private:
    void addFamily(const QString& title, QVector<Example> entries, const QVector<ControlGroup>& categories) {
        std::sort(entries.begin(), entries.end(), [](const Example& a, const Example& b) {
            return a.name < b.name;
        });
        auto* scroll = new QScrollArea;
        scroll->setWidgetResizable(true);
        auto* page = new QWidget;
        auto* groups = new QVBoxLayout(page);
        QMap<QString, QGridLayout*> grids;
        for (const auto& category : categories) {
            auto* group = new QGroupBox(category.label);
            auto* grid = new QGridLayout(group);
            groups->addWidget(group);
            for (const auto& type : category.types) grids.insert(type, grid);
        }
        QGridLayout* other = nullptr;
        for (const auto& entry : entries) {
            auto* grid = grids.value(entry.name.section('-', 0, 0));
            if (!grid) {
                if (!other) {
                    auto* group = new QGroupBox(QStringLiteral("Other Controls"));
                    other = new QGridLayout(group);
                    groups->addWidget(group);
                }
                grid = other;
            }
            const QString groupName = static_cast<QGroupBox*>(grid->parentWidget())->title();
            const int cell = grid->count();
            auto* button = new QPushButton(entry.name);
            grid->addWidget(button, cell / 3, cell % 3);
            connect(button, &QPushButton::clicked, this, [this, title, groupName, entry, button] {
                showExample(title + "  /  " + groupName, entry, button);
            });
        }
        groups->addStretch();
        scroll->setWidget(page);
        families->addTab(scroll, QStringLiteral("%1 (%2)").arg(title).arg(entries.size()));
    }

    void showExample(const QString& path, const Example& entry, QPushButton* source) {
        auto* detail = new QWidget;
        auto* layout = new QVBoxLayout(detail);
        auto* header = new QHBoxLayout;
        auto* back = new QPushButton(QStringLiteral("Back to Catalog"));
        header->addWidget(back);
        header->addWidget(new QLabel(path + "  /  " + entry.name));
        header->addStretch();
        layout->addLayout(header);
        addWidget(detail);
        setCurrentWidget(detail);
        back->setFocus();
        connect(back, &QPushButton::clicked, this, [this, detail, source] {
            setCurrentWidget(families);
            removeWidget(detail);
            detail->deleteLater();
            source->setFocus();
        });

        if (!entry.widget) {
            showQuick(entry, layout);
        } else if (entry.name == "QPrintDialog" || entry.name == "QPageSetupDialog") {
            auto* open = new QPushButton(QStringLiteral("Open System Dialog"));
            layout->addWidget(open, 0, Qt::AlignLeft);
            connect(open, &QPushButton::clicked, detail, [detail, create = entry.widget] {
                std::unique_ptr<QWidget> dialog(create());
                dialog->setParent(detail, Qt::Dialog);
                static_cast<QDialog*>(dialog.get())->exec();
            });
            layout->addStretch();
        } else {
            auto* widget = entry.widget();
            widget->setParent(detail, Qt::Widget);
            if (auto* band = qobject_cast<QRubberBand*>(widget)) {
                // An overlay normally gets its selection bounds from its parent.
                band->setFixedSize(180, 90);
            } else if (qobject_cast<QStatusBar*>(widget)) {
                widget->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
            } else if (qobject_cast<QSplitter*>(widget) || qobject_cast<QMainWindow*>(widget)) {
                // Simple label fixtures alone give these workspaces a one-line size hint.
                widget->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
            }
            const auto expand = widget->sizePolicy().expandingDirections();
            if (expand.testFlag(Qt::Vertical) ||
                (widget->sizeHint().isEmpty() && widget->maximumHeight() == QWIDGETSIZE_MAX)) {
                layout->addWidget(widget, 1);
            } else {
                const Qt::Alignment alignment = expand.testFlag(Qt::Horizontal) ? Qt::Alignment{} : Qt::AlignLeft;
                layout->addWidget(widget, 0, alignment);
                layout->addStretch(1);
            }
            widget->show();
        }
    }

    void showQuick(const Example& entry, QVBoxLayout* layout) {
        if (!engine) {
            engine = new QQmlEngine(this);
            setAcceptancePhotoSources(engine->rootContext());
            auto* table = model(engine);
            auto* tree = model(engine);
            tree->item(0)->appendRow(new QStandardItem("Tree child"));
            engine->rootContext()->setContextProperty("fixtureTableModel", table);
            engine->rootContext()->setContextProperty("fixtureTreeModel", tree);
            engine->rootContext()->setContextProperty("fixtureSelectionModel", new QItemSelectionModel(table, engine));
        }
        QQmlComponent component(engine);
        component.setData(qmlFixtureDocument(entry.name, entry.qml, 480, 320).toUtf8(),
                          QUrl("qrc:/acceptance/control/" + entry.name + ".qml"));
        QObject* root = component.create();
        if (!root) {
            auto* error = new QLabel(component.errorString());
            error->setWordWrap(true);
            layout->addWidget(error);
            layout->addStretch(1);
            return;
        }
        auto* window = qobject_cast<QQuickWindow*>(root);
        if (!window) {
            window = new QQuickWindow;
            auto* item = qobject_cast<QQuickItem*>(root);
            item->setParent(window->contentItem());
            item->setParentItem(window->contentItem());
        }
        auto* container = QWidget::createWindowContainer(window);
        container->setMinimumSize(380, 220);
        layout->addWidget(container, 1);

        if (QStringList{"Menu", "Popup", "Dialog", "ToolTip", "Drawer"}.contains(entry.name)) {
            for (auto* popup : root->findChildren<QObject*>()) {
                if (popup->metaObject()->indexOfProperty("opened") < 0) continue;
                auto* open = new QPushButton(QStringLiteral("Open Popup"));
                layout->addWidget(open);
                connect(open, &QPushButton::clicked, popup, [popup] { QMetaObject::invokeMethod(popup, "open"); });
                QTimer::singleShot(0, open, &QPushButton::click);
                break;
            }
        }
    }

    QTabWidget* families;
    QQmlEngine* engine = nullptr;
};
} // namespace

QWidget* createControlCatalogPage(QWidget* parent) {
    return new CatalogPage(parent);
}
