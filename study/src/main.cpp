#include "MainWindow.h"
#include "Theme.h"
#include "ui/Icons.h"

#include <QApplication>
#include <QCommandLineOption>
#include <QCommandLineParser>
#include <QDir>
#include <QFileInfo>
#include <QMessageBox>

int main(int argc, char *argv[])
{
    // The main window is frameless and draws its own Cutefish window buttons.
    // Ask the Wayland compositor for a client-side (undecorated) toplevel so no
    // system title bar is added above it.
    if (qEnvironmentVariableIsEmpty("QT_WAYLAND_DISABLE_WINDOWDECORATION"))
        qputenv("QT_WAYLAND_DISABLE_WINDOWDECORATION", "1");
    QApplication app(argc, argv);
    QApplication::setApplicationName(QStringLiteral("cutefish-study"));
    QApplication::setApplicationDisplayName(QStringLiteral("Study"));
    QApplication::setOrganizationName(QStringLiteral("Cutefish"));
    QApplication::setApplicationVersion(QStringLiteral("1.0.0"));
    QApplication::setDesktopFileName(QStringLiteral("cutefish-study"));
    Theme::apply(&app);
    // Follow the system light/dark mode (Cutefish appearance service).
    Theme::watchSystem();
    app.setWindowIcon(appIcon());

    QCommandLineParser parser;
    parser.setApplicationDescription(QStringLiteral("Study \u2014 native notes, planner, PDF studio and Casio calculator"));
    parser.addHelpOption();
    parser.addVersionOption();
    QCommandLineOption dataDirOption(QStringList {QStringLiteral("d"), QStringLiteral("data-dir")},
                                     QStringLiteral("Store notes, planner database, PDFs and settings in <dir>."),
                                     QStringLiteral("dir"));
    QCommandLineOption pageOption(QStringLiteral("page"),
                                  QStringLiteral("Start on a page: home, notes, planner or pdf."),
                                  QStringLiteral("page"));
    parser.addOption(dataDirOption);
    parser.addOption(pageOption);
    parser.addPositionalArgument(QStringLiteral("pdf"), QStringLiteral("Optional PDF file to open."), QStringLiteral("[pdf]"));
    parser.process(app);

    MainWindow window(parser.value(dataDirOption));

    const QString page = parser.value(pageOption).trimmed().toLower();
    if (page == QStringLiteral("notes")) {
        window.setPage(MainWindow::NotesPage);
    } else if (page == QStringLiteral("planner")) {
        window.setPage(MainWindow::PlannerPageIndex);
    } else if (page == QStringLiteral("pdf")) {
        window.setPage(MainWindow::PdfPage);
    } else if (page == QStringLiteral("home")) {
        window.setPage(MainWindow::HomePage);
    }

    window.showWithBestSize();

    const QStringList positional = parser.positionalArguments();
    if (!positional.isEmpty()) {
        const QString pdf = QFileInfo(positional.first()).absoluteFilePath();
        if (!window.openPdf(pdf)) {
            QMessageBox::warning(&window, QStringLiteral("Could not open PDF"),
                                 QStringLiteral("Study could not open:\n%1").arg(QDir::toNativeSeparators(pdf)));
        }
    }

    return app.exec();
}
