#pragma once

// Shared synthetic fixtures for automatic comparisons and manual regression.
#include <QtWidgets>
#include <QStandardItemModel>
#include <functional>
#include <vector>
#include <QTemporaryDir>
#if defined(GUANCE_COVERAGE_PRINT)
#include <QtPrintSupport>
#endif
#if defined(GUANCE_COVERAGE_SVG)
#include <QSvgWidget>
#endif
#if defined(GUANCE_COVERAGE_QUICK_WIDGET)
#include <QQuickWidget>
#endif
#if defined(GUANCE_COVERAGE_WEB)
#include <QWebEngineView>
#endif
#if defined(GUANCE_COVERAGE_GL)
#include <QOpenGLWidget>
#endif
#if defined(GUANCE_COVERAGE_VIDEO)
#include <QVideoWidget>
#include <QMediaPlayer>
#endif
#if defined(GUANCE_COVERAGE_RHI)
#include <QRhiWidget>
#include <rhi/qrhi.h>
#endif

namespace guance::qt::coverage {

inline QPixmap grabVideoClient(QWidget* client) {
    auto* screen = client->screen();
    const QPoint origin = client->mapToGlobal(QPoint()) - screen->geometry().topLeft();
    return screen->grabWindow(0, origin.x(), origin.y(), client->width(), client->height());
}

inline QString categoryFor(QString name) {
    if (name.startsWith('Q')) name.remove(0, 1);
    name = name.section('-', 0, 0);
    if (QStringList{"CommandLinkButton", "PushButton", "ToolButton", "CheckBox", "RadioButton", "Button", "RoundButton", "Switch", "DialogButtonBox", "ItemDelegate", "CheckDelegate", "RadioDelegate", "SwitchDelegate", "SwipeDelegate", "DelayButton"}.contains(name)) return QStringLiteral("01 按钮与选择");
    if (QStringList{"KeySequenceEdit", "TextInput", "Label", "LineEdit", "TextEdit", "PlainTextEdit", "TextBrowser", "Text", "TextField", "TextArea"}.contains(name)) return QStringLiteral("02 文本与输入");
    if (QStringList{"FontComboBox", "DayOfWeekRow", "MonthGrid", "WeekNumberColumn", "ComboBox", "SpinBox", "DoubleSpinBox", "DateEdit", "TimeEdit", "DateTimeEdit", "ProgressBar", "Slider", "RangeSlider", "ScrollBar", "ScrollIndicator", "Dial", "LCDNumber", "CalendarWidget", "BusyIndicator", "Tumbler", "PageIndicator"}.contains(name)) return QStringLiteral("03 数值、日期与进度");
    if (QStringList{"ColumnView", "UndoView", "HorizontalHeaderView", "VerticalHeaderView", "TreeViewDelegate", "SelectionRectangle", "PathView", "ListWidget", "ListView", "TableWidget", "TableView", "TreeWidget", "TreeView", "GridView"}.contains(name)) return QStringLiteral("04 列表、表格与树");
    if (QStringList{"MainWindow", "DockWidget", "MdiArea", "MdiSubWindow", "SplitterHandle", "SizeGrip", "Window", "ApplicationWindow", "WindowContainer", "Item", "Row", "Column", "Grid", "Flow", "Flipable", "Flickable", "Page", "SplitView", "GroupBox", "TabWidget", "ToolBox", "ScrollArea", "Splitter", "StackedWidget", "Frame", "Pane", "TabBar", "StackView", "SwipeView", "ScrollView"}.contains(name)) return QStringLiteral("05 容器与导航");
    if (QStringList{"ColorDialog", "FontDialog", "FileDialog", "InputDialog", "MessageBox", "ErrorMessage", "ProgressDialog", "PrintDialog", "PageSetupDialog", "PrintPreviewDialog", "PrintPreviewWidget", "Wizard", "WizardPage", "SplashScreen", "MenuBarItem", "Drawer", "MenuBar", "Menu", "StatusBar", "ToolBar", "Popup", "Dialog", "ToolTip"}.contains(name)) return QStringLiteral("06 菜单、弹窗与状态");
    return QStringLiteral("07 自绘与扩展");
}

inline QStringList manualSteps(const QString& name) {
    const QString group = categoryFor(name).left(2);
    if (group == "01") return {QStringLiteral("鼠标点击与空格/回车操作，核对文字和焦点"), QStringLiteral("切换选中、未选中、部分选中及禁用状态"), QStringLiteral("捕获当前状态，核对回放中的标记和文字位置")};
    if (group == "02") return {QStringLiteral("输入合成测试文字，测试中文、英文、换行和长内容"), QStringLiteral("选择、编辑、内部滚动；密码框应保持遮罩"), QStringLiteral("开启/关闭隐私遮罩，捕获并核对正文与裁剪")};
    if (group == "03") return {QStringLiteral("测试最小值、中间值、最大值；日期/时间分别切换"), QStringLiteral("使用拖动、滚轮、键盘或上方状态按钮改变数值"), QStringLiteral("捕获并核对数值、填充比例、滑块位置和边界")};
    if (group == "04") return {QStringLiteral("逐项选择，测试键盘导航、展开/折叠及滚动"), QStringLiteral("调整列宽、选择单元格，检查表头、正文和选中状态"), QStringLiteral("捕获并核对可见内容、树缩进、裁剪和隐私遮罩")};
    if (group == "05") return {QStringLiteral("切换标签或页面，拖动分隔条并调整窗口尺寸"), QStringLiteral("测试滚动与容器裁剪，检查隐藏页是否仍被采集"), QStringLiteral("捕获并核对页签、容器内容和绘制顺序")};
    if (group == "06") return {QStringLiteral("打开、关闭菜单或弹窗，测试鼠标与键盘操作"), QStringLiteral("核对菜单文字、分隔线、选中及禁用状态"), QStringLiteral("捕获并核对弹出内容、关闭后的清理和边界")};
    return {QStringLiteral("核对实际绘制与回放，记录缺失内容"), QStringLiteral("分别检查内容变化、缩放和隐私策略"), QStringLiteral("未完整映射时记录为异常或待验证，附截图和说明")};
}

inline QString limitationFor(const QString& name) {
    if (name == "QGraphicsView") return QStringLiteral("已知缺口：自绘场景尚未完整映射，请核对场景中的图形与文字。");
    if (name == "Canvas") return QStringLiteral("勾选“允许图片”并允许文字后核对画布内容；开启遮罩后核对占位。");
    if (name == "BusyIndicator") return QStringLiteral("已知缺口：忙碌动画尚未完整还原，重点核对旋转环与方块异常。");
    if (name.contains("rich") || name == "QTextEdit" || name == "QTextBrowser") return QStringLiteral("正文已映射；富文本字号、粗体、斜体、段落和内部滚动仍需专项核对。");
    if (name == "QLCDNumber") return QStringLiteral("数值已有语义显示；七段外观与特殊字符串仍有差异。");
    return QStringLiteral("核对正文、状态、裁剪与主题差异。文字标记通过不代表控件已完整验收。");
}

struct Case {
    QString name;
    std::function<QWidget*()> create;
    QStringList expected;
};

// All file dialogs and media fixtures use generated public data, never user files.
inline QString fixtureFile(const QString& name) {
    static QTemporaryDir directory;
    static const bool initialized = [] {
        QImage atlas(120, 60, QImage::Format_RGB32); atlas.fill(QColor("#246ac6"));
        QPainter painter(&atlas); painter.fillRect(60, 0, 60, 60, QColor("#d75a26")); painter.end();
        atlas.save(directory.path() + "/atlas.png");
        const auto write = [](const QString& name, const QByteArray& bytes) { QFile f(directory.path()+"/"+name); if(f.open(QIODevice::WriteOnly)) f.write(bytes); };
        write("image.gif", QByteArray::fromBase64("R0lGODlhAQABAIAAAP8AAAAAACH5BAAAAAAALAAAAAABAAEAAAICRAEAOw=="));
        write("shape.svg", "<svg xmlns='http://www.w3.org/2000/svg' width='160' height='100'><rect width='160' height='100' fill='#246ac6'/><circle cx='80' cy='50' r='30' fill='#ffc840'/></svg>");
        write("quick.qml", "import QtQuick 2.15\nRectangle { color: '#cde4ff'; Text { anchors.centerIn: parent; text: 'Quick widget content' } }");
        write("sample.txt", "Synthetic fixture file\n");
        // A tiny uncompressed AVI needs no downloaded media or external encoder.
        const auto words=[](std::initializer_list<quint32> values) { QByteArray a; QDataStream s(&a,QIODevice::WriteOnly); s.setByteOrder(QDataStream::LittleEndian); for(auto v:values)s<<v; return a; };
        const auto chunk=[&](const QByteArray& tag,const QByteArray& payload) { return tag+words({quint32(payload.size())})+payload+(payload.size()%2?QByteArray(1,'\0'):QByteArray()); };
        const quint32 frameBytes=160*120*3;
        QByteArray pixels(frameBytes,'\0');
        for(int y=0;y<120;++y)for(int x=0;x<160;++x){ const QColor c(x<80?"#246ac6":"#d75a26"); int at=(y*160+x)*3; pixels[at]=char(c.blue()); pixels[at+1]=char(c.green()); pixels[at+2]=char(c.red()); }
        QByteArray strh("vidsDIB ",8); strh+=words({0,0,0,1,10,0,30,frameBytes,0xffffffff,0});
        QByteArray rectBytes; QDataStream rectStream(&rectBytes,QIODevice::WriteOnly); rectStream.setByteOrder(QDataStream::LittleEndian); rectStream<<quint16(0)<<quint16(0)<<quint16(160)<<quint16(120); strh+=rectBytes;
        QByteArray strf=words({40,160,120}); QByteArray planes; QDataStream ps(&planes,QIODevice::WriteOnly); ps.setByteOrder(QDataStream::LittleEndian); ps<<quint16(1)<<quint16(24); strf+=planes+words({0,frameBytes,0,0,0,0});
        QByteArray hdrl=chunk("avih",words({100000,frameBytes*10,0,0x10,30,0,1,frameBytes,160,120,0,0,0,0}))+chunk("LIST",QByteArray("strl")+chunk("strh",strh)+chunk("strf",strf));
        QByteArray movi("movi"),index;
        for(int i=0;i<30;++i){index+=QByteArray("00db")+words({0x10,quint32(movi.size()),frameBytes}); movi+=chunk("00db",pixels);}
        write("video.avi",chunk("RIFF",QByteArray("AVI ")+chunk("LIST",QByteArray("hdrl")+hdrl)+chunk("LIST",movi)+chunk("idx1",index)));
        return true;
    }();
    Q_UNUSED(initialized);
    return directory.path() + "/" + name;
}

#if defined(GUANCE_COVERAGE_GL)
class CoverageOpenGLWidget : public QOpenGLWidget {
    void paintGL() override { QPainter p(this); p.fillRect(rect(), QColor("#246ac6")); p.setPen(Qt::white); p.drawText(rect(), Qt::AlignCenter, "OpenGL content"); }
};
#endif
#if defined(GUANCE_COVERAGE_RHI)
class CoverageRhiWidget : public QRhiWidget {
    void render(QRhiCommandBuffer* cb) override { cb->beginPass(renderTarget(), QColor("#246ac6"), {1.0f, 0}); cb->endPass(); }
};
#endif

#if defined(GUANCE_COVERAGE_PRINT)
inline QPrinter* fixturePrinter() { static QPrinter printer(QPrinter::ScreenResolution); printer.setOutputFormat(QPrinter::PdfFormat); printer.setOutputFileName(fixtureFile("preview.pdf")); return &printer; }
inline void paintPrintFixture(QPrinter* printer) { QPainter p(printer); p.setPen(Qt::black); p.setFont(QFont("Arial", 24)); p.drawText(60, 120, "Print preview content"); p.fillRect(60, 160, 180, 80, QColor("#246ac6")); }
#endif

inline QStandardItemModel* model(QObject* parent) {
    auto* result = new QStandardItemModel(4, 2, parent);
    result->setHorizontalHeaderLabels({"Name", "Status"});
    for (int row = 0; row < 4; ++row) {
        result->setItem(row, 0, new QStandardItem(QStringLiteral("record-%1").arg(row)));
        result->setItem(row, 1, new QStandardItem("Ready"));
    }
    return result;
}

inline std::vector<Case> widgetCases() {
    return {
        {"QLabel", [] { return new QLabel("Label text"); }, {"Label text"}},
        {"QLabel-rich", [] { return new QLabel("<b>Rich text</b> &amp; <i>format</i>"); }, {"Rich text"}},
        {"QPushButton", [] { return new QPushButton("Push button"); }, {"Push button"}},
        {"QToolButton", [] { auto* c = new QToolButton; c->setText("Tool button"); return c; }, {"Tool button"}},
        {"QCheckBox", [] { auto* c = new QCheckBox("Checked option"); c->setChecked(true); return c; }, {"Checked option"}},
        {"QCheckBox-partial", [] { auto* c = new QCheckBox("Partial option"); c->setTristate(); c->setCheckState(Qt::PartiallyChecked); return c; }, {"Partial option"}},
        {"QRadioButton", [] { auto* c = new QRadioButton("Selected option"); c->setChecked(true); return c; }, {"Selected option"}},
        {"QLineEdit", [] { return new QLineEdit("Input text"); }, {"Input text"}},
        {"QLineEdit-password", [] { auto* c = new QLineEdit("PRIVATE-PASSWORD"); c->setEchoMode(QLineEdit::Password); return c; }, {}},
        {"QTextEdit", [] { auto* c = new QTextEdit; c->setHtml("<b>Editor text</b><p>Second line</p>"); return c; }, {"Editor text", "Second line"}},
        {"QPlainTextEdit", [] { return new QPlainTextEdit("Plain text\nSecond line"); }, {"Plain text"}},
        {"QTextBrowser", [] { auto* c = new QTextBrowser; c->setHtml("<h3>Browser heading</h3><p>Body text</p>"); return c; }, {"Browser heading", "Body text"}},
        {"QComboBox", [] { auto* c = new QComboBox; c->addItems({"Selected item", "Other item"}); return c; }, {"Selected item"}},
        {"QComboBox-editable", [] { auto* c = new QComboBox; c->setEditable(true); c->addItem("Editable item"); return c; }, {"Editable item"}},
        {"QSpinBox", [] { auto* c = new QSpinBox; c->setValue(42); return c; }, {"42"}},
        {"QDoubleSpinBox", [] { auto* c = new QDoubleSpinBox; c->setValue(12.5); return c; }, {"12.50"}},
        {"QDateEdit", [] { auto* c = new QDateEdit(QDate(2026, 11, 16)); c->setDisplayFormat("yyyy-MM-dd"); return c; }, {"2026-11-16"}},
        {"QTimeEdit", [] { auto* c = new QTimeEdit(QTime(10, 30)); c->setDisplayFormat("HH:mm"); return c; }, {"10:30"}},
        {"QDateTimeEdit", [] { auto* c = new QDateTimeEdit(QDateTime(QDate(2026, 11, 16), QTime(10, 30))); c->setDisplayFormat("yyyy-MM-dd HH:mm"); return c; }, {"2026-11-16"}},
        {"QProgressBar", [] { auto* c = new QProgressBar; c->setValue(65); return c; }, {"65%"}},
        {"QSlider", [] { auto* c = new QSlider(Qt::Horizontal); c->setValue(65); return c; }, {}},
        {"QScrollBar", [] { auto* c = new QScrollBar(Qt::Horizontal); c->setValue(40); return c; }, {}},
        {"QDial", [] { auto* c = new QDial; c->setValue(65); return c; }, {}},
        {"QLCDNumber", [] { auto* c = new QLCDNumber; c->display(1234); return c; }, {"1234"}},
        {"QGroupBox", [] { auto* c = new QGroupBox("Group title"); auto* l = new QVBoxLayout(c); l->addWidget(new QLabel("Group content")); return c; }, {"Group title", "Group content"}},
        {"QTabWidget", [] { auto* c = new QTabWidget; c->addTab(new QLabel("Tab content"), "First tab"); c->addTab(new QLabel("Other content"), "Second tab"); return c; }, {"First tab", "Second tab", "Tab content"}},
        {"QToolBox", [] { auto* c = new QToolBox; c->addItem(new QLabel("Toolbox content"), "Section one"); c->addItem(new QLabel("Other"), "Section two"); return c; }, {"Section one", "Section two", "Toolbox content"}},
        {"QMenuBar", [] { auto* c = new QMenuBar; c->addMenu("File"); c->addMenu("Edit"); return c; }, {"File", "Edit"}},
        {"QMenu", [] { auto* c = new QMenu; c->addAction("Open file"); auto* a = c->addAction("Enabled option"); a->setCheckable(true); a->setChecked(true); c->addSeparator(); c->addAction("Close"); return c; }, {"Open file", "Enabled option", "Close"}},
        {"QListWidget", [] { auto* c = new QListWidget; c->addItems({"List alpha", "List beta", "List gamma"}); c->setCurrentRow(1); return c; }, {"List alpha", "List beta", "List gamma"}},
        {"QListView", [] { auto* c = new QListView; c->setModel(model(c)); return c; }, {"record-0", "record-1"}},
        {"QListView-icons", [] { auto* c = new QListView; c->setViewMode(QListView::IconMode); c->setModel(model(c)); c->setGridSize(QSize(100, 50)); return c; }, {"record-0", "record-1"}},
        {"QTableWidget", [] { auto* c = new QTableWidget(3, 2); c->setHorizontalHeaderLabels({"Name", "Status"}); for (int i = 0; i < 3; ++i) { c->setItem(i, 0, new QTableWidgetItem(QString("cell-%1").arg(i))); c->setItem(i, 1, new QTableWidgetItem("Ready")); } return c; }, {"Name", "Status", "cell-0", "Ready"}},
        {"QTableView", [] { auto* c = new QTableView; c->setModel(model(c)); return c; }, {"Name", "Status", "record-0", "Ready"}},
        {"QTreeWidget", [] { auto* c = new QTreeWidget; c->setHeaderLabels({"Tree name"}); auto* p = new QTreeWidgetItem(c, {"Parent item"}); new QTreeWidgetItem(p, {"Child item"}); p->setExpanded(true); return c; }, {"Tree name", "Parent item", "Child item"}},
        {"QTreeView", [] { auto* c = new QTreeView; auto* m = model(c); m->item(0)->appendRow(new QStandardItem("Nested child")); c->setModel(m); c->expandAll(); return c; }, {"Name", "record-0", "Nested child"}},
        {"QCalendarWidget", [] { auto* c = new QCalendarWidget; c->setSelectedDate(QDate(2026, 11, 16)); return c; }, {"16"}},
        {"QDialogButtonBox", [] { return new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel); }, {"OK", "Cancel"}},
        {"QStatusBar", [] { auto* c = new QStatusBar; c->showMessage("Status ready"); return c; }, {"Status ready"}},
        {"QScrollArea", [] { auto* c = new QScrollArea; auto* l = new QLabel("Scrollable content"); l->setMinimumSize(500, 400); c->setWidget(l); return c; }, {"Scrollable content"}},
        {"QSplitter", [] { auto* c = new QSplitter; c->addWidget(new QLabel("Left pane")); c->addWidget(new QLabel("Right pane")); return c; }, {"Left pane", "Right pane"}},
        {"QStackedWidget", [] { auto* c = new QStackedWidget; c->addWidget(new QLabel("Active page")); c->addWidget(new QLabel("Hidden page")); return c; }, {"Active page"}},
        {"QFrame", [] { auto* c = new QFrame; c->setFrameStyle(QFrame::Box | QFrame::Plain); return c; }, {}},
        {"QGraphicsView", [] { auto* c = new QGraphicsView; auto* s = new QGraphicsScene(c); s->addText("Graphics text"); c->setScene(s); return c; }, {"Graphics text"}},
        {"QCommandLinkButton", [] { return new QCommandLinkButton("Next action", "Action description"); }, {"Next action", "Action description"}},
        {"QFontComboBox", [] { auto* c=new QFontComboBox; c->setCurrentFont(QFont("Arial")); return c; }, {"Arial"}},
        {"QKeySequenceEdit", [] { return new QKeySequenceEdit(QKeySequence("Ctrl+Shift+K")); }, {"Ctrl+Shift+K"}},
        {"QColumnView", [] { auto* c=new QColumnView; auto* m=model(c); m->item(0)->appendRow(new QStandardItem("Child column")); c->setModel(m); c->setCurrentIndex(m->index(0,0)); return c; }, {"record-0", "Child column"}},
        {"QUndoView", [] { auto* c=new QUndoView; auto* s=new QUndoStack(c); s->push(new QUndoCommand("Add rectangle")); s->push(new QUndoCommand("Change color")); c->setStack(s); return c; }, {"Add rectangle", "Change color"}},
        {"QDialog", [] { auto* c=new QDialog; auto* l=new QVBoxLayout(c); l->addWidget(new QLabel("Dialog content")); l->addWidget(new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel)); return c; }, {"Dialog content", "OK", "Cancel"}},
        {"QColorDialog", [] { auto* c=new QColorDialog(QColor("#246ac6")); c->setOption(QColorDialog::DontUseNativeDialog); return c; }, {}},
        {"QFontDialog", [] { auto* c=new QFontDialog(QFont("Arial",12)); c->setOption(QFontDialog::DontUseNativeDialog); return c; }, {"Arial"}},
        {"QFileDialog", [] { auto* c=new QFileDialog; c->setOption(QFileDialog::DontUseNativeDialog); c->setDirectory(QFileInfo(fixtureFile("sample.txt")).absolutePath()); c->setNameFilter("Fixture files (*.txt)"); c->selectFile("sample.txt"); c->setViewMode(QFileDialog::List); return c; }, {"sample.txt"}},
        {"QInputDialog", [] { auto* c=new QInputDialog; c->setLabelText("Enter fixture name"); c->setTextValue("Sample input"); return c; }, {"Enter fixture name", "Sample input"}},
        {"QMessageBox", [] { return new QMessageBox(QMessageBox::Information,"Fixture message","Message content",QMessageBox::Ok|QMessageBox::Cancel); }, {"Message content", "OK", "Cancel"}},
        {"QErrorMessage", [] { auto* c=new QErrorMessage; c->showMessage("Synthetic error details"); c->hide(); return c; }, {"Synthetic error details"}},
        {"QProgressDialog", [] { auto* c=new QProgressDialog("Processing fixture", "Cancel",0,100); c->setMinimumDuration(0); c->setValue(45); return c; }, {"Processing fixture", "45%"}},
        {"QWizardPage", [] { auto* c=new QWizardPage; c->setTitle("Page title"); auto* l=new QVBoxLayout(c); l->addWidget(new QLabel("Wizard page content")); return c; }, {"Wizard page content"}},
        {"QWizard", [] { auto* c=new QWizard; auto* p=new QWizardPage; p->setTitle("Setup step"); p->setSubTitle("Choose fixture options"); auto* l=new QVBoxLayout(p); l->addWidget(new QCheckBox("Enable option")); c->addPage(p); c->addPage(new QWizardPage); return c; }, {"Setup step", "Enable option"}},
        {"QMainWindow", [] { auto* c=new QMainWindow; c->setCentralWidget(new QLabel("Central workspace")); c->menuBar()->addMenu("File"); c->statusBar()->showMessage("Ready"); return c; }, {"Central workspace", "File", "Ready"}},
        {"QDockWidget", [] { auto* c=new QDockWidget("Dock title"); c->setWidget(new QLabel("Dock content")); return c; }, {"Dock title", "Dock content"}},
        {"QMdiArea", [] { auto* c=new QMdiArea; auto* sub=c->addSubWindow(new QLabel("Document content")); sub->setWindowTitle("Document one"); sub->resize(230,120); sub->show(); return c; }, {"Document content"}},
        {"QMdiSubWindow", [] { auto* c=new QMdiSubWindow; c->setWindowTitle("Subwindow title"); c->setWidget(new QLabel("Subwindow content")); return c; }, {"Subwindow content"}},
        {"QToolBar", [] { auto* c=new QToolBar; c->addAction("Open"); c->addSeparator(); c->addAction("Save"); return c; }, {"Open", "Save"}},
        {"QSplitterHandle", [] { auto* c=new QSplitter; c->setHandleWidth(12); c->addWidget(new QLabel("Left pane")); c->addWidget(new QLabel("Right pane")); auto* h=c->handle(1); h->setAutoFillBackground(true); auto p=h->palette(); p.setColor(QPalette::Window,QColor("#246ac6")); h->setPalette(p); return c; }, {}},
        {"QSizeGrip", [] { auto* c=new QSizeGrip(nullptr); c->setFixedSize(40,40); return c; }, {}},
        {"QRubberBand", [] { return new QRubberBand(QRubberBand::Rectangle); }, {}},
        {"QFocusFrame", [] { auto* c=new QWidget; auto* input=new QLineEdit("Focus target",c); input->setGeometry(40,65,220,40); auto* f=new QFocusFrame(c); f->setWidget(input); input->setFocus(); return c; }, {}},
        {"QSplashScreen", [] { QPixmap p(320,160); p.fill(QColor("#246ac6")); auto* c=new QSplashScreen(p); c->showMessage("Loading fixture",Qt::AlignCenter,Qt::white); return c; }, {"Loading fixture"}},
#if defined(GUANCE_COVERAGE_PRINT)
        {"QPrintDialog", [] { auto* c=new QPrintDialog(fixturePrinter()); return c; }, {}},
        {"QPageSetupDialog", [] { return new QPageSetupDialog(fixturePrinter()); }, {}},
        {"QPrintPreviewWidget", [] { auto* c=new QPrintPreviewWidget(fixturePrinter()); QObject::connect(c,&QPrintPreviewWidget::paintRequested,c,paintPrintFixture); QTimer::singleShot(0,c,[c]{c->updatePreview(); c->fitInView();}); return c; }, {"Print preview content"}},
        {"QPrintPreviewDialog", [] { auto* c=new QPrintPreviewDialog(fixturePrinter()); QObject::connect(c,&QPrintPreviewDialog::paintRequested,c,paintPrintFixture); return c; }, {"Print preview content"}},
#endif
#if defined(GUANCE_COVERAGE_SVG)
        {"QSvgWidget", [] { return new QSvgWidget(fixtureFile("shape.svg")); }, {}},
#endif
#if defined(GUANCE_COVERAGE_QUICK_WIDGET)
        {"QQuickWidget", [] { auto* c=new QQuickWidget; c->setResizeMode(QQuickWidget::SizeRootObjectToView); c->setSource(QUrl::fromLocalFile(fixtureFile("quick.qml"))); return c; }, {"Quick widget content"}},
#endif
#if defined(GUANCE_COVERAGE_WEB)
        {"QWebEngineView", [] { auto* c=new QWebEngineView; c->setHtml("<html><body style='background:#cde4ff'><h2>Offline web content</h2><button>Web action</button></body></html>"); return c; }, {"Offline web content"}},
#endif
#if defined(GUANCE_COVERAGE_GL)
        {"QOpenGLWidget", [] { return new CoverageOpenGLWidget; }, {"OpenGL content"}},
#endif
#if defined(GUANCE_COVERAGE_RHI)
        {"QRhiWidget", [] { return new CoverageRhiWidget; }, {}},
#endif
#if defined(GUANCE_COVERAGE_VIDEO)
        {"QVideoWidget", [] {
            auto* video = new QVideoWidget;
            auto* player = new QMediaPlayer(video);
            player->setVideoOutput(video);
            const auto source = QUrl::fromLocalFile(fixtureFile("video.avi"));
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
            player->setSource(source);
#else
            player->setMedia(source);
#endif
            player->play();
            return video;
        }, {}},
#endif
    };
}

inline const std::vector<std::pair<QString, QString>>& qmlCases() {
    static const std::vector<std::pair<QString, QString>> cases = {
        {"Text", "Text { text: 'Plain text' }"},
        {"Text-rich", "Text { text: '<b>Rich text</b> &amp; format'; textFormat: Text.RichText }"},
        {"Rectangle", "Rectangle { width: 240; height: 80; color: '#d3e7ff'; radius: 8; border.width: 2; border.color: 'blue' }"},
        {"Button", "Button { text: 'Push button' }"},
        {"RoundButton", "RoundButton { text: '+' }"},
        {"ToolButton", "ToolButton { text: 'Tool button' }"},
        {"CheckBox", "CheckBox { text: 'Checked option'; checked: true }"},
        {"RadioButton", "RadioButton { text: 'Selected option'; checked: true }"},
        {"Switch", "Switch { text: 'Switch on'; checked: true }"},
        {"TextField", "TextField { text: 'Input text'; width: 260 }"},
        {"TextArea", "TextArea { text: 'Editor text\\nSecond line'; width: 260; height: 100 }"},
        {"Label", "Label { text: 'Label text' }"},
        {"ComboBox", "ComboBox { model: ['Selected item', 'Other item']; width: 240 }"},
        {"SpinBox", "SpinBox { value: 42 }"},
        {"Slider", "Slider { value: 0.65; width: 260 }"},
        {"RangeSlider", "RangeSlider { first.value: 0.25; second.value: 0.75; width: 260 }"},
        {"ProgressBar", "ProgressBar { value: 0.65; width: 260 }"},
        {"BusyIndicator", "BusyIndicator { objectName: 'fixtureBusyIndicator'; running: true }"},
        {"Dial", "Dial { value: 0.65; width: 120; height: 120 }"},
        {"ScrollBar", "ScrollBar { orientation: Qt.Horizontal; size: 0.3; position: 0.4; width: 260; active: true }"},
        {"ScrollIndicator", "ScrollIndicator { orientation: Qt.Horizontal; size: 0.3; position: 0.4; width: 260; active: true }"},
        {"PageIndicator", "PageIndicator { count: 5; currentIndex: 2 }"},
        {"GroupBox", "GroupBox { title: 'Group title'; Label { text: 'Group content' } }"},
        {"Frame", "Frame { Label { text: 'Frame content' } }"},
        {"Pane", "Pane { Label { text: 'Pane content' } }"},
        {"TabBar", "TabBar { width: 260; TabButton { text: 'First tab' } TabButton { text: 'Second tab' } }"},
        {"ToolBar", "ToolBar { Row { ToolButton { text: 'Open' } ToolSeparator {} ToolButton { text: 'Save' } } }"},
        {"DialogButtonBox", "DialogButtonBox { standardButtons: Dialog.Ok | Dialog.Cancel }"},
        {"ItemDelegate", "ItemDelegate { text: 'Item row'; highlighted: true; width: 240 }"},
        {"CheckDelegate", "CheckDelegate { text: 'Checked row'; checked: true; width: 240 }"},
        {"RadioDelegate", "RadioDelegate { text: 'Selected row'; checked: true; width: 240 }"},
        {"SwitchDelegate", "SwitchDelegate { text: 'Enabled row'; checked: true; width: 240 }"},
        {"SwipeDelegate", "SwipeDelegate { text: 'Swipe row'; width: 240 }"},
        {"DelayButton", "DelayButton { text: 'Hold action'; progress: 0.65 }"},
        {"Tumbler", "Tumbler { model: ['One', 'Two', 'Three']; width: 160; height: 160 }"},
        {"ListView", "ListView { width: 260; height: 140; model: ['Row alpha', 'Row beta', 'Row gamma']; delegate: Text { text: modelData; height: 35 } }"},
        {"GridView", "GridView { width: 260; height: 140; cellWidth: 120; cellHeight: 50; model: ['Alpha', 'Beta', 'Gamma']; delegate: Text { text: modelData } }"},
        {"StackView", "StackView { width: 260; height: 140; initialItem: Label { text: 'Stack page' } }"},
        {"SwipeView", "SwipeView { width: 260; height: 140; Label { text: 'Swipe page' } Label { text: 'Other page' } }"},
        {"ScrollView", "ScrollView { width: 260; height: 140; Label { text: 'Scrollable text'; width: 450; height: 300 } }"},
        {"Menu", "Menu { parent: host; MenuItem { text: 'Open file' } MenuSeparator {} MenuItem { text: 'Save file' } }"},
        {"Popup", "Popup { parent: host; width: 240; height: 100; Label { text: 'Popup content' } }"},
        {"Dialog", "Dialog { parent: host; title: 'Dialog title'; width: 280; height: 160; standardButtons: Dialog.Ok | Dialog.Cancel; Label { text: 'Dialog content' } }"},
        {"ToolTip", "ToolTip { parent: host; text: 'Tooltip text' }"},
        {"Canvas", "Canvas { width: 240; height: 80; onPaint: { var c = getContext('2d'); c.fillStyle = 'blue'; c.fillRect(10, 10, 100, 40); } }"},
        {"Item", "Item { width: 250; height: 100; Rectangle { width: 180; height: 70; color: '#246ac6'; Text { anchors.centerIn: parent; text: 'Item content'; color: 'white' } } }"},
        {"Row", "Row { spacing: 12; Rectangle { width: 100; height: 70; color: '#cde4ff'; Text { text: 'Row one' } } Rectangle { width: 100; height: 70; color: '#ffd8c5'; Text { text: 'Row two' } } }"},
        {"Column", "Column { spacing: 12; Text { text: 'Column one' } Text { text: 'Column two' } }"},
        {"Grid", "Grid { columns: 2; spacing: 15; Text { text: 'Grid one' } Text { text: 'Grid two' } Text { text: 'Grid three' } Text { text: 'Grid four' } }"},
        {"Flow", "Flow { width: 190; spacing: 15; Text { text: 'Flow alpha' } Text { text: 'Flow beta' } Text { text: 'Flow gamma' } }"},
        {"Flickable", "Flickable { width: 260; height: 140; contentWidth: 500; contentHeight: 300; clip: true; Text { text: 'Flickable content'; x: 12; y: 20 } }"},
        {"Flipable", "Flipable { width: 260; height: 140; front: Rectangle { color: '#cde4ff'; anchors.fill: parent; Text { text: 'Front face' } } back: Text { text: 'Back face' } }"},
        {"Page", "Page { width: 280; height: 150; header: Label { text: 'Page heading' } Label { text: 'Page content'; y: 35 } footer: Label { text: 'Page footer' } }"},
        {"Drawer", "Drawer { parent: host; width: 230; height: 170; modal: false; dim: false; Label { text: 'Drawer content'; anchors.centerIn: parent } }"},
        {"SplitView", "SplitView { width: 300; height: 140; Rectangle { SplitView.preferredWidth: 140; color: '#cde4ff'; Text { text: 'Left section' } } Rectangle { SplitView.fillWidth: true; color: '#ffd8c5'; Text { text: 'Right section' } } }"},
        {"MenuBar", "MenuBar { width: 300; Menu { title: 'File'; MenuItem { text: 'Open' } } Menu { title: 'Edit'; MenuItem { text: 'Copy' } } }"},
        {"MenuBarItem", "MenuBarItem { menu: Menu { title: 'File menu'; MenuItem { text: 'Open' } } }"},
        {"TextEdit", "TextEdit { width: 280; height: 120; text: 'Editable paragraph\\nSecond line'; font.pixelSize: 20 }"},
        {"TextInput", "TextInput { width: 280; text: 'Editable input'; font.pixelSize: 20 }"},
        {"PathView", "PathView { width: 280; height: 140; model: ['Alpha','Beta','Gamma']; delegate: Text { text: modelData; font.pixelSize: 18 } path: Path { startX: 30; startY: 60; PathLine { x: 250; y: 60 } } }"},
        {"TableView", "TableView { width: 300; height: 150; model: fixtureTableModel; delegate: Rectangle { implicitWidth: 130; implicitHeight: 34; border.width: 1; color: '#cde4ff'; Text { text: display; anchors.centerIn: parent } } }"},
        {"HorizontalHeaderView", "HorizontalHeaderView { width: 300; height: 45; model: fixtureTableModel }"},
        {"VerticalHeaderView", "VerticalHeaderView { width: 90; height: 150; model: fixtureTableModel }"},
        {"Image", "Image { width: 240; height: 120; source: '" + QUrl::fromLocalFile(fixtureFile("atlas.png")).toString() + "' }"},
        {"BorderImage", "BorderImage { width: 240; height: 120; border { left: 10; top: 10; right: 10; bottom: 10 } source: '" + QUrl::fromLocalFile(fixtureFile("atlas.png")).toString() + "' }"},
        {"AnimatedImage", "AnimatedImage { width: 100; height: 100; source: '" + QUrl::fromLocalFile(fixtureFile("image.gif")).toString() + "' }"},
        {"AnimatedSprite", "AnimatedSprite { width: 120; height: 120; frameWidth: 60; frameHeight: 60; frameCount: 2; frameDuration: 1000; running: false; currentFrame: 1; source: '" + QUrl::fromLocalFile(fixtureFile("atlas.png")).toString() + "' }"},
        {"SpriteSequence", "SpriteSequence { width: 120; height: 120; running: false; Sprite { name: 'fixture'; frameCount: 2; frameWidth: 60; frameHeight: 60; frameDuration: 1000; source: '" + QUrl::fromLocalFile(fixtureFile("atlas.png")).toString() + "' } }"},
        {"ShaderEffectSource", "Item { width: 280; height: 140; Rectangle { id: sourceRect; width: 110; height: 90; color: '#246ac6'; Text { text: 'Texture'; color: 'white' } } ShaderEffectSource { x: 140; width: 110; height: 90; sourceItem: sourceRect; hideSource: true; live: true } }"},
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
        {"ShaderEffect", "ShaderEffect { width: 220; height: 100; property variant source: Image { visible: false; source: '" + QUrl::fromLocalFile(fixtureFile("atlas.png")).toString() + "' } fragmentShader: 'qrc:/qt-project.org/scenegraph/shaders_ng/shadereffect.frag.qsb' }"},
        {"DayOfWeekRow", "DayOfWeekRow { width: 300; locale: Qt.locale('en_US') }"},
        {"WeekNumberColumn", "WeekNumberColumn { width: 70; height: 150; month: 10; year: 2026; locale: Qt.locale('en_US') }"},
        {"MonthGrid", "MonthGrid { width: 300; height: 150; month: 10; year: 2026; locale: Qt.locale('en_US') }"},
        {"TreeView", "TreeView { width: 300; height: 150; model: fixtureTreeModel; delegate: TreeViewDelegate {} Component.onCompleted: expand(0) }"},
        {"TreeViewDelegate", "TreeView { width: 300; height: 150; model: fixtureTreeModel; delegate: TreeViewDelegate {} Component.onCompleted: expand(0) }"},
        {"SelectionRectangle", "Item { TableView { id: selectionTable; width: 300; height: 150; model: fixtureTableModel; selectionModel: fixtureSelectionModel; delegate: Rectangle { required property bool selected; required property string display; implicitWidth: 130; implicitHeight: 40; color: selected ? '#85baff' : '#eeeeee'; Text { text: parent.display } } } SelectionRectangle { target: selectionTable; selectionMode: SelectionRectangle.Drag; topLeftHandle: Rectangle { width: 16; height: 16; color: 'blue' } bottomRightHandle: Rectangle { width: 16; height: 16; color: 'blue' } } }"},
        {"WindowContainer", "WindowContainer { width: 260; height: 130; window: Window { visible: true; width: 260; height: 130; color: '#cde4ff'; Text { text: 'Embedded window'; anchors.centerIn: parent } } }"},
#else
        {"DayOfWeekRow", "Calendar.DayOfWeekRow { width: 300; locale: Qt.locale('en_US') }"},
        {"WeekNumberColumn", "Calendar.WeekNumberColumn { width: 70; height: 168; month: 10; year: 2026; locale: Qt.locale('en_US') }"},
        {"MonthGrid", "Calendar.MonthGrid { width: 300; height: 168; month: 10; year: 2026; locale: Qt.locale('en_US') }"},
        {"TreeView", "Legacy.TreeView { width: 300; height: 168; model: fixtureTreeModel; Legacy.TableViewColumn { role: 'display'; title: 'Name'; width: 230 } Component.onCompleted: expand(fixtureTreeModel.index(0, 0)) }"},
        {"ShaderEffect", "ShaderEffect { width: 220; height: 100; fragmentShader: 'uniform lowp float qt_Opacity; void main() { gl_FragColor = vec4(0.14, 0.42, 0.78, 1.0) * qt_Opacity; }' }"},
#endif
        {"Window", "Window { width: 380; height: 220; color: '#cde4ff'; Text { text: 'Window content'; anchors.centerIn: parent } }"},
        {"ApplicationWindow", "ApplicationWindow { width: 380; height: 220; header: ToolBar { Label { text: 'Application header' } } Label { text: 'Application content'; anchors.centerIn: parent } footer: Label { text: 'Application footer' } }"},
    };
    return cases;
}

inline QString qmlFixtureDocument(const QString& name, const QString& body, int width=380, int height=220) {
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
    const QString imports="import QtQuick\nimport QtQuick.Controls\nimport QtQuick.Window\n";
#else
    QString imports="import QtQuick 2.15\nimport QtQuick.Controls 2.15\nimport QtQuick.Window 2.15\n";
    if (name == "DayOfWeekRow" || name == "MonthGrid" || name == "WeekNumberColumn")
        imports += "import Qt.labs.calendar 1.0 as Calendar\n";
    if (name == "TreeView") imports += "import QtQuick.Controls 1.4 as Legacy\n";
#endif
    if(name=="Window" || name=="ApplicationWindow") return imports+body;
    return imports+QString("Rectangle { width: %1; height: %2; color: 'white'; Item { id: host; objectName: 'galleryHost'; x: 24; y: 24; width: %3; height: %4; ").arg(width).arg(height).arg(width-48).arg(height-48)+body+" } }";
}

} // namespace guance::qt::coverage
