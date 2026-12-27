// Cutefish Study main window: glass navigation rail, page stack, side calculator.
#pragma once

#include <QMainWindow>
#include <QString>

class CasioCalculator;
class GlassButton;
class DashboardPage;
class HelperPanel;
class NavRail;
class NotesWidget;
class PdfEditorWidget;
class PlannerPage;
class QFrame;
class QHBoxLayout;
class QResizeEvent;
class QScrollArea;
class QSettings;
class QStackedWidget;
class ShellToggles;
class StudyStore;
class WindowButtons;

class MainWindow : public QMainWindow
{
    Q_OBJECT
public:
    enum Page { HomePage = 0, NotesPage = 1, PlannerPageIndex = 2, PdfPage = 3 };

    explicit MainWindow(const QString &dataDir = QString(), QWidget *parent = nullptr);
    ~MainWindow() override;

    // Show the window: fills the screen on a first start, restores the saved
    // size and place afterwards.
    void showWithBestSize();

    void setPage(int page);
    int currentPage() const { return m_currentPage; }

    void setCalculatorVisible(bool visible);
    bool isCalculatorVisible() const;

    // The study helper (Buffy) shares the right sideline with the calculator.
    void setHelperVisible(bool visible);
    bool isHelperVisible() const;
    HelperPanel *helperPanel() const { return m_helper; }

    bool openPdf(const QString &path);
    // Open a material at a 1-based page (used by the helper's source chips).
    bool openPdfAtPage(const QString &path, int page);
    QString dataDir() const { return m_dataDir; }
    QString vaultPath() const;

    // Accessors used by the host entry point and automated checks.
    StudyStore *store() const { return m_store; }
    DashboardPage *dashboardPage() const { return m_dashboard; }
    NotesWidget *notesWidget() const { return m_notes; }
    PlannerPage *plannerPage() const { return m_planner; }
    PdfEditorWidget *pdfEditor() const { return m_pdf; }
    CasioCalculator *calculator() const { return m_calculator; }

protected:
    void closeEvent(QCloseEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
    void changeEvent(QEvent *event) override;
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    void buildUi();
    // Re-applies the colours for the current system light/dark mode.
    void applyTheme();
    // Dock the calculator / helper at the right when the page still has room;
    // in a narrow window the panel floats over the page instead.
    void layoutSideline();
    void wireSignals();
    void installShortcuts();
    void restoreState();
    void saveState();
    void updateToggles();
    void toggleSidebar();
    void setNavVisible(bool visible);
    void toggleMaximized();
    void toggleCalculator();
    void toggleHelper();
    void openPdfDialog();
    void refreshAll();
    QString lastPdfDirectory() const;

    QString m_dataDir;
    QSettings *m_settings = nullptr;
    StudyStore *m_store = nullptr;

    QWidget *m_root = nullptr;
    QHBoxLayout *m_rootLayout = nullptr;
    NavRail *m_nav = nullptr;
    QStackedWidget *m_stack = nullptr;
    WindowButtons *m_windowButtons = nullptr;
    GlassButton *m_notesTreeButton = nullptr;
    DashboardPage *m_dashboard = nullptr;
    NotesWidget *m_notes = nullptr;
    PlannerPage *m_planner = nullptr;
    PdfEditorWidget *m_pdf = nullptr;

    // The Sidebar / Calculator / Buffy toggles live in each page's own top row.
    ShellToggles *m_dashToggles = nullptr;
    ShellToggles *m_notesToggles = nullptr;
    ShellToggles *m_plannerToggles = nullptr;
    ShellToggles *m_pdfToggles = nullptr;

    QFrame *m_calcPanel = nullptr;
    QScrollArea *m_calcScroll = nullptr;
    CasioCalculator *m_calculator = nullptr;
    HelperPanel *m_helper = nullptr;

    int m_currentPage = HomePage;
    bool m_navVisible = true;
    bool m_notesSidebarVisible = true;
    bool m_pdfSidebarVisible = true;
};
