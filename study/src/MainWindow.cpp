#include "MainWindow.h"

#include "Icons.h"
#include "ShellWidgets.h"
#include "Theme.h"

#include "CasioCalculator.h"
#include "DashboardPage.h"
#include "HelperPanel.h"
#include "NotesWidget.h"
#include "PdfEditorWidget.h"
#include "PlannerPage.h"
#include "StudyStore.h"

#include <QAbstractButton>
#include <QApplication>
#include <QCloseEvent>
#include <QComboBox>
#include <QEvent>
#include <QLineEdit>
#include <QMouseEvent>
#include <QScrollBar>
#include <QTextEdit>
#include <QWindow>
#include <algorithm>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFrame>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QLabel>
#include <QScreen>
#include <QMessageBox>
#include <QScrollArea>
#include <QSettings>
#include <QShortcut>
#include <QStackedWidget>
#include <QStandardPaths>
#include <QTimer>
#include <QVBoxLayout>

namespace {

QString defaultDataDir()
{
    QString base = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
    if (base.isEmpty())
        base = QDir::homePath();
    return QDir(base).filePath(QStringLiteral("Cutefish Study"));
}

QString greetingName()
{
    QString name = qEnvironmentVariable("USER");
    if (name.isEmpty())
        name = QFileInfo(QDir::homePath()).fileName();
    if (name.isEmpty())
        name = QStringLiteral("there");
    name[0] = name.at(0).toUpper();
    return name;
}

} // namespace

MainWindow::MainWindow(const QString &dataDir, QWidget *parent)
    : QMainWindow(parent)
{
    setObjectName(QStringLiteral("studyMainWindow"));
    setWindowTitle(QStringLiteral("Study"));
    setWindowIcon(appIcon());
    // No system title bar: the round Cutefish window buttons sit in the app's
    // own top-right corner, like the shell's buttons over Aeri.
    setWindowFlag(Qt::FramelessWindowHint, true);
    // Small enough to fit a half-screen tile of a 1290 px laptop screen.
    setMinimumSize(520, 540);
    resize(1360, 880);
    // Never ask for a window bigger than the screen.
    if (QScreen *screen = QGuiApplication::primaryScreen()) {
        const QSize available = screen->availableGeometry().size();
        resize(std::min(width(), available.width()), std::min(height(), available.height()));
    }

    m_dataDir = dataDir.trimmed();
    if (m_dataDir.isEmpty())
        m_dataDir = defaultDataDir();
    m_dataDir = QDir::cleanPath(m_dataDir);
    QDir().mkpath(m_dataDir);
    QDir().mkpath(QDir(m_dataDir).filePath(QStringLiteral("Notes")));
    QDir().mkpath(QDir(m_dataDir).filePath(QStringLiteral("PDFs")));

    m_settings = new QSettings(QDir(m_dataDir).filePath(QStringLiteral("settings.ini")), QSettings::IniFormat, this);

    m_store = new StudyStore(this);
    m_store->open(QDir(m_dataDir).filePath(QStringLiteral("study.db")));

    buildUi();
    wireSignals();
    installShortcuts();
    restoreState();
    refreshAll();
    updateToggles();
    applyTheme();
    connect(Theme::notifier(), &ThemeNotifier::changed, this, &MainWindow::applyTheme);
}

void MainWindow::applyTheme()
{
    if (m_root)
        m_root->setStyleSheet(QStringLiteral("QWidget#mainRoot { background: %1; }").arg(Theme::css(Theme::window())));
    if (m_stack)
        m_stack->setStyleSheet(QStringLiteral("QStackedWidget#pageStack { background: %1; border: none; }").arg(Theme::css(Theme::window())));
    if (m_calcPanel) {
        const bool dark = Theme::dark();
        const QString top = dark ? QStringLiteral("#222834") : QStringLiteral("#EDF3FB");
        const QString bottom = dark ? QStringLiteral("#1E232D") : QStringLiteral("#E2EBF8");
        const QString border = Theme::css(Theme::hairline());
        const QString title = dark ? QStringLiteral("#B4BED0") : QStringLiteral("#4A5A73");
        const QString hint = dark ? QStringLiteral("#8B95A8") : QStringLiteral("#7A879B");
        m_calcPanel->setStyleSheet(QStringLiteral(
            "QFrame#calcPanel { background: qlineargradient(x1:0, y1:0, x2:0, y2:1,"
            " stop:0 %1, stop:1 %2); border-left: 1px solid %3; }"
            "QLabel#calcPanelTitle { color: %4; background: transparent; }"
            "QLabel#calcPanelHint { color: %5; background: transparent; }")
            .arg(top, bottom, border, title, hint));
    }
    // Custom-painted widgets read the Theme colours when they repaint.
    if (m_root) {
        for (QWidget *w : m_root->findChildren<QWidget *>())
            w->update();
        m_root->update();
    }
}

MainWindow::~MainWindow()
{
    if (m_settings)
        m_settings->sync();
}

void MainWindow::showWithBestSize()
{
    const bool hasGeometry = m_settings && m_settings->contains(QStringLiteral("geometry"));
    if (hasGeometry)
        show();
    else
        showMaximized();
}

QString MainWindow::vaultPath() const
{
    return QDir(m_dataDir).filePath(QStringLiteral("Notes"));
}

void MainWindow::buildUi()
{
    auto *root = new QWidget(this);
    root->setObjectName(QStringLiteral("mainRoot"));
    auto *rootLayout = new QHBoxLayout(root);
    rootLayout->setContentsMargins(0, 0, 0, 0);
    rootLayout->setSpacing(0);
    m_root = root;
    m_rootLayout = rootLayout;

    m_nav = new NavRail(root);
    rootLayout->addWidget(m_nav);

    auto *contentColumn = new QWidget(root);
    contentColumn->setObjectName(QStringLiteral("mainContent"));
    auto *contentLayout = new QVBoxLayout(contentColumn);
    contentLayout->setContentsMargins(0, 0, 0, 0);
    contentLayout->setSpacing(0);

    m_stack = new QStackedWidget(contentColumn);
    m_stack->setObjectName(QStringLiteral("pageStack"));
    // The pages never widen the window: with the helper open the window must
    // still fit a 1290 px laptop screen.
    m_stack->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Expanding);

    m_dashboard = new DashboardPage(m_store, m_stack);
    m_dashboard->setGreetingName(greetingName());

    m_notes = new NotesWidget(m_stack);
    m_notes->setVaultPath(vaultPath());

    m_planner = new PlannerPage(m_store, m_stack);

    m_pdf = new PdfEditorWidget(m_stack);

    m_stack->addWidget(m_dashboard);
    m_stack->addWidget(m_notes);
    m_stack->addWidget(m_planner);
    m_stack->addWidget(m_pdf);
    contentLayout->addWidget(m_stack, 1);

    // The Calculator and Buffy toggles sit in each page's own top row, so the
    // app needs no separate header bar. The sidebar toggle lives on the sidebar
    // itself (NavRail), never in these rows.
    // Every page puts its top-row controls on one 32 px band at the top of the
    // window (y = 10 .. 42). The last 96 px stay clear for the Cutefish window
    // buttons, which sit inside the page's top card at the top right.
    constexpr int kWindowButtonsReserve = 96;
    m_dashToggles = new ShellToggles(m_dashboard);
    m_dashboard->headerLayout()->addWidget(m_dashToggles, 0, Qt::AlignTop);
    m_dashboard->headerLayout()->addSpacing(kWindowButtonsReserve);
    m_notesToggles = new ShellToggles(m_notes);
    // The Notes page keeps its own tree toggle next to the shell toggles.
    m_notesTreeButton = new GlassButton(Icon::Menu, QString(), m_notes);
    m_notesTreeButton->setObjectName(QStringLiteral("notesTreeToggleButton"));
    m_notesTreeButton->setCheckable(true);
    m_notesTreeButton->setToolTip(QStringLiteral("Show or hide the notes list"));
    m_notesTreeButton->setAccessibleName(QStringLiteral("Notes list"));
    m_notes->editorHeaderLayout()->addWidget(m_notesTreeButton, 0, Qt::AlignTop);
    m_notes->editorHeaderLayout()->addWidget(m_notesToggles, 0, Qt::AlignTop);
    m_notes->editorHeaderLayout()->addSpacing(kWindowButtonsReserve);
    m_plannerToggles = new ShellToggles(m_planner);
    m_planner->headerLayout()->addWidget(m_plannerToggles, 0, Qt::AlignTop);
    m_planner->headerLayout()->addSpacing(kWindowButtonsReserve);
    m_pdfToggles = new ShellToggles(m_pdf);
    m_pdf->addToolbarWidget(m_pdfToggles);

    m_windowButtons = new WindowButtons(root);
    m_windowButtons->raise();

    rootLayout->addWidget(contentColumn, 1);

    // Right calculator sideline.
    m_calcPanel = new QFrame(root);
    m_calcPanel->setObjectName(QStringLiteral("calcPanel"));
    m_calcPanel->setFixedWidth(432);
    m_calcPanel->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Expanding);

    auto *calcLayout = new QVBoxLayout(m_calcPanel);
    calcLayout->setContentsMargins(7, 10, 7, 8);
    calcLayout->setSpacing(4);

    auto *calcHeader = new QWidget(m_calcPanel);
    calcHeader->setFixedHeight(32);
    auto *calcHeaderLayout = new QHBoxLayout(calcHeader);
    calcHeaderLayout->setContentsMargins(6, 0, 100, 0);   // room for the window buttons
    calcHeaderLayout->setSpacing(4);

    auto *calcTitle = new QLabel(QStringLiteral("CASIO fx-991DE CW"), calcHeader);
    calcTitle->setObjectName(QStringLiteral("calcPanelTitle"));
    calcTitle->setFont(Theme::font(11.5, QFont::DemiBold));
    calcHeaderLayout->addWidget(calcTitle);

    auto *calcHint = new QLabel(QStringLiteral("German menu"), calcHeader);
    calcHint->setObjectName(QStringLiteral("calcPanelHint"));
    calcHint->setFont(Theme::font(10.5));
    calcHeaderLayout->addWidget(calcHint);
    calcHeaderLayout->addStretch(1);

    auto *hideCalc = new GlassButton(Icon::Close, QString(), calcHeader);
    hideCalc->setToolTip(QStringLiteral("Hide calculator (F9)"));
    connect(hideCalc, &QAbstractButton::clicked, this, &MainWindow::toggleCalculator);
    calcHeaderLayout->addWidget(hideCalc);
    calcLayout->addWidget(calcHeader);

    m_calcScroll = new QScrollArea(m_calcPanel);
    m_calcScroll->setObjectName(QStringLiteral("calcScroll"));
    m_calcScroll->setFrameShape(QFrame::NoFrame);
    m_calcScroll->setWidgetResizable(true);
    m_calcScroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_calcScroll->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    m_calcScroll->setStyleSheet(QStringLiteral(
        "QScrollArea#calcScroll { background: transparent; border: none; }"
        "QScrollArea#calcScroll > QWidget > QWidget { background: transparent; }"));
    m_calcScroll->viewport()->setAutoFillBackground(false);
    m_calcScroll->viewport()->setStyleSheet(QStringLiteral("background: transparent;"));

    auto *calcContent = new QWidget(m_calcScroll);
    calcContent->setObjectName(QStringLiteral("calcScrollContent"));
    calcContent->setStyleSheet(QStringLiteral("QWidget#calcScrollContent { background: transparent; }"));
    auto *calcContentLayout = new QVBoxLayout(calcContent);
    calcContentLayout->setContentsMargins(0, 0, 0, 0);
    calcContentLayout->setSpacing(0);
    m_calculator = new CasioCalculator(calcContent);
    m_calculator->setObjectName(QStringLiteral("casioCalculator"));
    m_calculator->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    calcContentLayout->addWidget(m_calculator);
    m_calcScroll->setWidget(calcContent);
    calcLayout->addWidget(m_calcScroll, 1);
    m_calcPanel->setVisible(false);

    // Right study-helper sideline (shares the slot with the calculator).
    // Both panels are added to the layout on demand by layoutSideline().
    m_helper = new HelperPanel(root);
    m_helper->setStore(m_store);
    m_helper->setVisible(false);
    setCentralWidget(root);
}

void MainWindow::wireSignals()
{
    connect(m_nav, &NavRail::pageRequested, this, [this](NavRail::PageId page) {
        setPage(static_cast<int>(page));
    });
    connect(m_nav, &NavRail::calculatorRequested, this, &MainWindow::toggleCalculator);
    connect(m_nav, &NavRail::sidebarToggleRequested, this, &MainWindow::toggleSidebar);
    if (m_notesTreeButton) {
        connect(m_notesTreeButton, &QAbstractButton::clicked, this, [this] {
            m_notesSidebarVisible = !m_notesSidebarVisible;
            m_notes->setTreeVisible(m_notesSidebarVisible);
            if (m_settings)
                m_settings->setValue(QStringLiteral("notesSidebar"), m_notesSidebarVisible);
            updateToggles();
        });
    }
    if (m_windowButtons) {
        connect(m_windowButtons, &WindowButtons::minimizeRequested, this, &QWidget::showMinimized);
        connect(m_windowButtons, &WindowButtons::maximizeRequested, this, &MainWindow::toggleMaximized);
        connect(m_windowButtons, &WindowButtons::closeRequested, this, &QWidget::close);
    }
    qApp->installEventFilter(this);
    for (ShellToggles *toggles : {m_dashToggles, m_notesToggles, m_plannerToggles, m_pdfToggles}) {
        if (!toggles)
            continue;
        connect(toggles, &ShellToggles::calculatorToggleRequested, this, &MainWindow::toggleCalculator);
        connect(toggles, &ShellToggles::helperToggleRequested, this, &MainWindow::toggleHelper);
    }
    connect(m_helper, &HelperPanel::closeRequested, this, [this] { setHelperVisible(false); });
    connect(m_helper, &HelperPanel::sourceActivated, this, [this](const QString &file, int page) {
        if (!openPdfAtPage(file, page)) {
            QMessageBox::warning(this, QStringLiteral("Could not open the source"),
                                 QStringLiteral("Study could not open:\n%1").arg(QDir::toNativeSeparators(file)));
        }
    });

    connect(m_dashboard, &DashboardPage::newNoteRequested, this, [this] {
        setPage(NotesPage);
        m_notes->newNote();
    });
    connect(m_dashboard, &DashboardPage::openPdfRequested, this, &MainWindow::openPdfDialog);
    connect(m_dashboard, &DashboardPage::addExamRequested, this, [this] {
        setPage(PlannerPageIndex);
        m_planner->addEvent(QStringLiteral("exam"));
    });
    connect(m_dashboard, &DashboardPage::openPlannerRequested, this, [this] {
        setPage(PlannerPageIndex);
    });
    connect(m_dashboard, &DashboardPage::openEventRequested, this, [this](int id) {
        setPage(PlannerPageIndex);
        m_planner->editEvent(id);
    });

    connect(m_store, &StudyStore::eventsChanged, this, &MainWindow::refreshAll);
    if (m_notes) {
        connect(m_notes, &NotesWidget::baseFontSizeChanged, this, [this](int px) {
            if (m_settings)
                m_settings->setValue(QStringLiteral("notesFontSize"), px);
        });
    }
}

void MainWindow::installShortcuts()
{
    const auto add = [this](const QKeySequence &key, auto &&slot) {
        auto *shortcut = new QShortcut(key, this);
        shortcut->setContext(Qt::WindowShortcut);
        connect(shortcut, &QShortcut::activated, this, slot);
    };
    add(QKeySequence(QStringLiteral("Ctrl+1")), [this] { setPage(HomePage); });
    add(QKeySequence(QStringLiteral("Ctrl+2")), [this] { setPage(NotesPage); });
    add(QKeySequence(QStringLiteral("Ctrl+3")), [this] { setPage(PlannerPageIndex); });
    add(QKeySequence(QStringLiteral("Ctrl+4")), [this] { setPage(PdfPage); });
    add(QKeySequence(QStringLiteral("F8")), [this] { toggleSidebar(); });
    add(QKeySequence(QStringLiteral("F9")), [this] { toggleCalculator(); });
    add(QKeySequence(QStringLiteral("F10")), [this] { toggleHelper(); });
}

void MainWindow::restoreState()
{
    m_navVisible = m_settings->value(QStringLiteral("navRailVisible"), true).toBool();
    if (m_nav)
        m_nav->setExpanded(m_navVisible);
    m_notesSidebarVisible = m_settings->value(QStringLiteral("notesSidebar"), true).toBool();
    m_pdfSidebarVisible = m_settings->value(QStringLiteral("pdfSidebar"), true).toBool();
    if (m_notes)
        m_notes->setTreeVisible(m_notesSidebarVisible);
    if (m_pdf)
        m_pdf->setThumbnailSidebarVisible(m_pdfSidebarVisible);

    const QByteArray geometry = m_settings->value(QStringLiteral("geometry")).toByteArray();
    if (!geometry.isEmpty())
        restoreGeometry(geometry);

    if (m_notes)
        m_notes->setBaseFontSize(m_settings->value(QStringLiteral("notesFontSize"), 14).toInt());

    const bool calc = m_settings->value(QStringLiteral("calculatorVisible"), false).toBool();
    setCalculatorVisible(calc);
    setHelperVisible(m_settings->value(QStringLiteral("helperVisible"), false).toBool());

    int page = m_settings->value(QStringLiteral("currentPage"), HomePage).toInt();
    if (page < HomePage || page > PdfPage)
        page = HomePage;
    m_stack->setCurrentIndex(page);
    m_currentPage = page;
    m_nav->setCurrent(static_cast<NavRail::PageId>(page));
}

void MainWindow::saveState()
{
    if (!m_settings)
        return;
    m_settings->setValue(QStringLiteral("geometry"), saveGeometry());
    m_settings->setValue(QStringLiteral("currentPage"), m_currentPage);
    m_settings->setValue(QStringLiteral("calculatorVisible"), isCalculatorVisible());
    m_settings->setValue(QStringLiteral("helperVisible"), isHelperVisible());
    m_settings->setValue(QStringLiteral("navRailVisible"), m_navVisible);
    m_settings->setValue(QStringLiteral("notesSidebar"), m_notesSidebarVisible);
    m_settings->setValue(QStringLiteral("pdfSidebar"), m_pdfSidebarVisible);
    m_settings->sync();
}

void MainWindow::setPage(int page)
{
    if (!m_stack)
        return;
    page = qBound(static_cast<int>(HomePage), page, static_cast<int>(PdfPage));
    if (m_currentPage == NotesPage && page != NotesPage)
        m_notes->maybeSave();
    if (m_currentPage == PdfPage && page != PdfPage && m_pdf->hasDocument())
        m_pdf->maybeSaveAnnotations();

    m_currentPage = page;
    m_stack->setCurrentIndex(page);
    m_nav->setCurrent(static_cast<NavRail::PageId>(page));

    if (page == HomePage)
        m_dashboard->refresh();
    else if (page == PlannerPageIndex)
        m_planner->refresh();
    else if (page == NotesPage)
        m_notes->setTreeVisible(m_notesSidebarVisible);
    else if (page == PdfPage)
        m_pdf->setThumbnailSidebarVisible(m_pdfSidebarVisible);

    if (m_settings)
        m_settings->setValue(QStringLiteral("currentPage"), m_currentPage);
    layoutSideline();
    updateToggles();
}

void MainWindow::setCalculatorVisible(bool visible)
{
    if (!m_calcPanel)
        return;
    // The calculator and the study helper share the right sideline.
    if (visible && isHelperVisible())
        setHelperVisible(false);
    if (m_calcPanel->isHidden() == visible)
        m_calcPanel->setVisible(visible);
    if (m_nav)
        m_nav->setCalculatorOn(visible);
    if (m_settings)
        m_settings->setValue(QStringLiteral("calculatorVisible"), visible);
    layoutSideline();
    updateToggles();
}

bool MainWindow::isCalculatorVisible() const
{
    return m_calcPanel && !m_calcPanel->isHidden();
}

void MainWindow::toggleCalculator()
{
    setCalculatorVisible(m_calcPanel && m_calcPanel->isHidden());
}

void MainWindow::setHelperVisible(bool visible)
{
    if (!m_helper)
        return;
    if (visible && isCalculatorVisible())
        setCalculatorVisible(false);
    if (m_helper->isHidden() == visible)
        m_helper->setVisible(visible);
    if (visible && m_helper->folder().isEmpty())
        m_helper->setDocumentFolder(lastPdfDirectory());
    if (m_settings)
        m_settings->setValue(QStringLiteral("helperVisible"), visible);
    layoutSideline();
    updateToggles();
}

bool MainWindow::isHelperVisible() const
{
    return m_helper && !m_helper->isHidden();
}

void MainWindow::toggleHelper()
{
    setHelperVisible(m_helper && m_helper->isHidden());
}

void MainWindow::setNavVisible(bool visible)
{
    if (!m_nav || m_navVisible == visible)
        return;
    m_navVisible = visible;
    // The rail always stays: collapsed it is a slim strip that keeps the
    // sidebar toggle button itself, expanded it shows the pages.
    m_nav->setExpanded(visible);
    if (m_settings)
        m_settings->setValue(QStringLiteral("navRailVisible"), visible);
    layoutSideline();
    updateToggles();
}

// The sidebar toggle (F8) hides and shows the app's navigation sidebar on
// every page; the page lists have their own toggles (Pages / notes list).
void MainWindow::toggleSidebar()
{
    setNavVisible(!m_navVisible);
}

void MainWindow::toggleMaximized()
{
    if (isMaximized())
        showNormal();
    else
        showMaximized();
}

void MainWindow::resizeEvent(QResizeEvent *event)
{
    QMainWindow::resizeEvent(event);
    // Cutefish window controls: 22 px plates on the centre line of the top
    // control row (y = 26). They sit inside the page's rounded top card (which
    // ends 10 px from the window edge), 18 px from the right edge, so they
    // never stick out of the card.
    if (m_windowButtons)
        m_windowButtons->move(width() - 18 - m_windowButtons->width(), 15);
    if (m_windowButtons)
        m_windowButtons->raise();
    layoutSideline();
}

void MainWindow::changeEvent(QEvent *event)
{
    QMainWindow::changeEvent(event);
    if (event && event->type() == QEvent::WindowStateChange && m_windowButtons)
        m_windowButtons->setMaximized(isMaximized());
}

// Drag the window by its top strip and double-click it to maximize, as on a
// title bar, but the strip is the page's own top row.
bool MainWindow::eventFilter(QObject *watched, QEvent *event)
{
    if (event && (event->type() == QEvent::MouseButtonPress || event->type() == QEvent::MouseButtonDblClick)) {
        auto *me = static_cast<QMouseEvent *>(event);
        if (me->button() == Qt::LeftButton && isActiveWindow() && !QApplication::activePopupWidget()
            && qobject_cast<QWidget *>(watched)) {
            const QPoint local = mapFromGlobal(me->globalPosition().toPoint());
            if (local.y() >= 0 && local.y() < 46 && isVisible() && !isMaximized()) {
                const QPoint inWindow = local;
                if (inWindow.x() < width() - 96) {
                    QWidget *child = childAt(local);
                    bool interactive = false;
                    for (QWidget *w = child; w && w != this; w = w->parentWidget()) {
                        if (qobject_cast<QAbstractButton *>(w) || qobject_cast<QLineEdit *>(w)
                            || qobject_cast<QAbstractSlider *>(w) || qobject_cast<QScrollBar *>(w)
                            || qobject_cast<QComboBox *>(w) || qobject_cast<QTextEdit *>(w)) {
                            interactive = true;
                            break;
                        }
                    }
                    if (!interactive) {
                        if (event->type() == QEvent::MouseButtonDblClick) {
                            toggleMaximized();
                            return true;
                        }
                        if (QWindow *handle = windowHandle()) {
                            if (handle->startSystemMove()) {
                                me->accept();
                                return true;
                            }
                        }
                    }
                }
            }
        }
    }
    return QMainWindow::eventFilter(watched, event);
}

void MainWindow::layoutSideline()
{
    if (!m_root || !m_rootLayout)
        return;
    QWidget *panel = isCalculatorVisible() ? m_calcPanel : (isHelperVisible() ? m_helper : nullptr);
    int pageNeed = 600;
    switch (m_currentPage) {
    case PdfPage:
        pageNeed = 660;
        break;
    case PlannerPageIndex:
        pageNeed = 800;
        break;
    case NotesPage:
        pageNeed = 640;
        break;
    default:
        pageNeed = 560;
        break;
    }
    const int navWidth = m_nav ? m_nav->width() : 0;
    const bool dock = panel && (width() - navWidth - panel->width() >= pageNeed);
    QWidget *const panels[] = {m_calcPanel, m_helper};
    for (QWidget *p : panels) {
        if (!p)
            continue;
        const bool inLayout = m_rootLayout->indexOf(p) >= 0;
        if (p == panel && dock) {
            if (!inLayout) {
                p->setParent(m_root);
                m_rootLayout->addWidget(p);
            }
            p->show();
        } else if (p == panel) {
            // Too narrow to dock: the panel floats over the right side of the page.
            if (inLayout)
                m_rootLayout->removeWidget(p);
            if (p->parentWidget() != m_root)
                p->setParent(m_root);
            p->setGeometry(width() - p->width(), 0, p->width(), height());
            p->raise();
            p->show();
        }
    }
}

void MainWindow::updateToggles()
{
    const bool calc = isCalculatorVisible();
    const bool helper = isHelperVisible();
    if (m_dashToggles)
        m_dashToggles->setState(calc, helper);
    if (m_plannerToggles)
        m_plannerToggles->setState(calc, helper);
    if (m_notesToggles)
        m_notesToggles->setState(calc, helper);
    if (m_pdfToggles)
        m_pdfToggles->setState(calc, helper);
    if (m_notesTreeButton)
        m_notesTreeButton->setChecked(m_notesSidebarVisible);
}

QString MainWindow::lastPdfDirectory() const
{
    const QString saved = m_settings ? m_settings->value(QStringLiteral("lastPdfDir")).toString() : QString();
    if (!saved.isEmpty() && QDir(saved).exists())
        return saved;
    const QString pdfDir = QDir(m_dataDir).filePath(QStringLiteral("PDFs"));
    return QDir(pdfDir).exists() ? pdfDir : m_dataDir;
}

void MainWindow::openPdfDialog()
{
    const QString path = QFileDialog::getOpenFileName(this, QStringLiteral("Open PDF"), lastPdfDirectory(),
                                                      QStringLiteral("PDF documents (*.pdf);;All files (*)"));
    if (path.isEmpty())
        return;
    if (!openPdf(path)) {
        QMessageBox::warning(this, QStringLiteral("Could not open PDF"),
                             QStringLiteral("Study could not open:\n%1").arg(QDir::toNativeSeparators(path)));
    }
}

bool MainWindow::openPdf(const QString &path)
{
    if (!m_pdf || path.isEmpty())
        return false;
    const QString absolute = QFileInfo(path).absoluteFilePath();
    if (m_pdf->hasDocument())
        m_pdf->maybeSaveAnnotations();
    if (!m_pdf->openPdf(absolute))
        return false;
    m_pdf->setThumbnailSidebarVisible(m_pdfSidebarVisible);
    m_settings->setValue(QStringLiteral("lastPdfDir"), QFileInfo(absolute).absolutePath());
    if (m_helper)
        m_helper->setDocumentFolder(QFileInfo(absolute).absolutePath());
    setPage(PdfPage);
    return true;
}

bool MainWindow::openPdfAtPage(const QString &path, int page)
{
    if (!m_pdf || path.trimmed().isEmpty())
        return false;
    const QString absolute = QFileInfo(path).absoluteFilePath();
    if (!m_pdf->hasDocument() || m_pdf->filePath() != absolute) {
        if (!openPdf(absolute))
            return false;
    } else if (m_currentPage != PdfPage) {
        setPage(PdfPage);
    }
    if (page >= 1)
        m_pdf->goToPage(page - 1);
    return true;
}

void MainWindow::refreshAll()
{
    if (m_dashboard)
        m_dashboard->refresh();
    if (m_planner)
        m_planner->refresh();
}

void MainWindow::closeEvent(QCloseEvent *event)
{
    if (m_notes) {
        if (!m_notes->maybeSave()) {
            QMessageBox::warning(this, QStringLiteral("Note not saved"),
                                 QStringLiteral("The current note could not be saved. Check that the notes folder is writable."));
        }
    }
    if (m_pdf && m_pdf->hasDocument()) {
        if (!m_pdf->maybeSaveAnnotations()) {
            QMessageBox::warning(this, QStringLiteral("Annotations not saved"),
                                 QStringLiteral("PDF annotations could not be written next to the file. "
                                                "Use Save As in PDF Studio to keep a copy."));
        }
    }
    saveState();
    event->accept();
}
