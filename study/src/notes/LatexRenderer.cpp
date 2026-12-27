#include "LatexRenderer.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QTemporaryDir>

#include <poppler-qt6.h>

#include <memory>

namespace {
constexpr int kRenderDpi = LatexRenderer::kRenderDpi;
constexpr int kCompileTimeoutMs = 90000;

QString stripAnsi(QString text)
{
    static const QRegularExpression ansi(QStringLiteral("\x1b\\[[0-9;]*[A-Za-z]"));
    text.remove(ansi);
    return text;
}

// Look for Tectonic in PATH first, then in the usual package locations. The
// app can be started by the desktop session with a short PATH, so a missing
// PATH entry must not make LaTeX look uninstalled.
QString findTectonic()
{
    QString found = QStandardPaths::findExecutable(QStringLiteral("tectonic"));
    if (!found.isEmpty())
        return found;
    for (const QString &candidate : {QStringLiteral("/usr/bin/tectonic"),
                                     QStringLiteral("/usr/local/bin/tectonic"),
                                     QStringLiteral("/bin/tectonic"),
                                     QStringLiteral("/opt/tectonic/tectonic")}) {
        if (QFileInfo(candidate).isExecutable())
            return candidate;
    }
    return QString();
}
} // namespace

LatexRenderer::LatexRenderer(QObject *parent)
    : QObject(parent)
    , m_cacheDir(QDir::homePath() + QStringLiteral("/.cache/cutefish-study/latex"))
    , m_tectonic(findTectonic())
{
    QDir().mkpath(m_cacheDir);
    m_process = new QProcess(this);
    m_process->setProcessChannelMode(QProcess::MergedChannels);
    connect(m_process, &QProcess::finished, this, &LatexRenderer::onProcessFinished);
    connect(m_process, &QProcess::errorOccurred, this, &LatexRenderer::onProcessError);

    m_timeout = new QTimer(this);
    m_timeout->setSingleShot(true);
    connect(m_timeout, &QTimer::timeout, this, &LatexRenderer::onTimeout);
}

LatexRenderer::~LatexRenderer()
{
    m_timeout->stop();
    if (m_process && m_process->state() != QProcess::NotRunning) {
        m_process->disconnect(this);
        m_process->kill();
        m_process->waitForFinished(1500);
    }
    delete m_tempDir;
    m_tempDir = nullptr;
}

QString LatexRenderer::keyFor(const QString &tex, bool display) const
{
    const QByteArray data = QByteArray(display ? "D:" : "I:") + QByteArray::number(kRenderDpi)
            + QByteArray("\n") + tex.trimmed().toUtf8();
    return QString::fromLatin1(QCryptographicHash::hash(data, QCryptographicHash::Sha256).toHex());
}

QString LatexRenderer::imagePath(const QString &key) const
{
    return m_cacheDir + QLatin1Char('/') + key + QStringLiteral(".png");
}

bool LatexRenderer::hasImage(const QString &key) const
{
    const QFileInfo info(imagePath(key));
    return info.exists() && info.size() > 0;
}

bool LatexRenderer::isPending(const QString &key) const
{
    return m_pending.contains(key);
}

bool LatexRenderer::isFailed(const QString &key) const
{
    return m_failed.contains(key);
}

QString LatexRenderer::errorFor(const QString &key) const
{
    return m_failed.value(key);
}

bool LatexRenderer::tectonicAvailable() const
{
    return !m_tectonic.isEmpty();
}

void LatexRenderer::clearFailures()
{
    m_failed.clear();
}

void LatexRenderer::request(const QString &tex, bool display)
{
    const QString trimmed = tex.trimmed();
    if (trimmed.isEmpty())
        return;
    const QString key = keyFor(trimmed, display);
    if (hasImage(key)) {
        emit rendered(key);
        return;
    }
    if (m_pending.contains(key) || m_failed.contains(key))
        return;

    if (m_tectonic.isEmpty())
        m_tectonic = findTectonic();
    if (m_tectonic.isEmpty()) {
        const QString error = tr("Tectonic is not installed. Install the tectonic package.");
        m_failed.insert(key, error);
        emit failed(key, error);
        return;
    }

    m_pending.insert(key);
    m_queue.enqueue(Request {key, trimmed, display});
    emit busyChanged(true);
    QTimer::singleShot(0, this, &LatexRenderer::startNext);
}

void LatexRenderer::startNext()
{
    if (m_running)
        return;
    if (m_queue.isEmpty()) {
        emit busyChanged(false);
        return;
    }

    m_current = m_queue.dequeue();
    m_running = true;
    m_finishing = false;

    delete m_tempDir;
    m_tempDir = new QTemporaryDir(m_cacheDir + QStringLiteral("/tmp-XXXXXX"));
    if (!m_tempDir->isValid()) {
        finishCurrent(false, tr("Could not create a temporary folder for LaTeX."));
        return;
    }

    const QString texPath = m_tempDir->path() + QStringLiteral("/formula.tex");
    QFile file(texPath);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        finishCurrent(false, tr("Could not write the LaTeX file."));
        return;
    }

    const QString body = m_current.display
            ? QStringLiteral("$\\displaystyle ") + m_current.tex + QStringLiteral("$")
            : QStringLiteral("$") + m_current.tex + QStringLiteral("$");
    const QString document = QStringLiteral(
            "\\documentclass[border=2pt]{standalone}\n"
            "\\usepackage{amsmath,amssymb}\n"
            "\\begin{document}\n")
            + body + QStringLiteral("\n\\end{document}\n");
    file.write(document.toUtf8());
    file.close();

    m_process->setWorkingDirectory(m_tempDir->path());
    m_process->start(m_tectonic, {QStringLiteral("-X"), QStringLiteral("compile"), QStringLiteral("formula.tex")});
    m_timeout->start(kCompileTimeoutMs);
}

void LatexRenderer::onTimeout()
{
    if (!m_running || m_finishing)
        return;
    if (m_process->state() != QProcess::NotRunning)
        m_process->kill();
    finishCurrent(false, tr("LaTeX took too long to compile."));
}

void LatexRenderer::onProcessError(QProcess::ProcessError error)
{
    if (!m_running || m_finishing)
        return;
    if (error == QProcess::FailedToStart) {
        finishCurrent(false, tr("Could not start Tectonic. Check that it is installed."));
    } else if (error == QProcess::Crashed) {
        finishCurrent(false, cleanError(QString::fromLocal8Bit(m_process->readAll())));
    }
}

void LatexRenderer::onProcessFinished(int exitCode, QProcess::ExitStatus exitStatus)
{
    if (!m_running || m_finishing)
        return;
    const QString output = cleanError(QString::fromLocal8Bit(m_process->readAll()));
    if (exitStatus != QProcess::NormalExit || exitCode != 0) {
        finishCurrent(false, output.isEmpty() ? tr("Tectonic could not compile this formula.") : output);
        return;
    }

    const QString pdfPath = m_tempDir->path() + QStringLiteral("/formula.pdf");
    if (!QFileInfo::exists(pdfPath)) {
        finishCurrent(false, tr("Tectonic did not produce a PDF."));
        return;
    }

    const QString target = imagePath(m_current.key);
    QString error;
    if (!writePng(pdfPath, target, &error)) {
        finishCurrent(false, error.isEmpty() ? tr("Could not render the LaTeX preview.") : error);
        return;
    }
    finishCurrent(true);
}

bool LatexRenderer::writePng(const QString &pdfPath, const QString &pngPath, QString *error) const
{
    std::unique_ptr<Poppler::Document> document(Poppler::Document::load(pdfPath));
    if (!document || document->isLocked()) {
        if (error)
            *error = tr("Could not open the rendered LaTeX PDF.");
        return false;
    }
    document->setRenderHint(Poppler::Document::TextAntialiasing, true);
    document->setRenderHint(Poppler::Document::Antialiasing, true);
    std::unique_ptr<Poppler::Page> page(document->page(0));
    if (!page) {
        if (error)
            *error = tr("The rendered LaTeX PDF has no page.");
        return false;
    }

    const QImage image = page->renderToImage(kRenderDpi, kRenderDpi);
    if (image.isNull()) {
        if (error)
            *error = tr("Poppler could not render the LaTeX preview.");
        return false;
    }

    QDir().mkpath(QFileInfo(pngPath).absolutePath());
    const QString part = pngPath + QStringLiteral(".part");
    if (!image.save(part, "PNG")) {
        if (error)
            *error = tr("Could not save the LaTeX preview image.");
        return false;
    }
    QFile::remove(pngPath);
    if (!QFile::rename(part, pngPath)) {
        QFile::remove(part);
        if (error)
            *error = tr("Could not store the LaTeX preview image.");
        return false;
    }
    return true;
}

QString LatexRenderer::cleanError(const QString &raw)
{
    QString text = stripAnsi(raw);
    text.replace(QLatin1Char('\r'), QLatin1Char('\n'));
    const QStringList lines = text.split(QLatin1Char('\n'), Qt::SkipEmptyParts);
    QStringList kept;
    static const QRegularExpression useful(QStringLiteral("^\\s*(!|l\\.\\d+|error:|.*Undefined control sequence.*|.*Missing.*|.*Runaway.*)"),
                                           QRegularExpression::CaseInsensitiveOption);
    for (const QString &line : lines) {
        const QString trimmed = line.trimmed();
        if (trimmed.isEmpty())
            continue;
        if (useful.match(trimmed).hasMatch() || kept.size() < 2)
            kept.append(trimmed);
        if (kept.size() >= 4)
            break;
    }
    QString result = kept.join(QStringLiteral(" · "));
    if (result.isEmpty())
        result = lines.isEmpty() ? QString() : lines.last().trimmed();
    if (result.size() > 260)
        result = result.left(257) + QStringLiteral("…");
    return result;
}

void LatexRenderer::finishCurrent(bool ok, const QString &error)
{
    if (!m_running || m_finishing)
        return;
    m_finishing = true;
    m_timeout->stop();
    m_pending.remove(m_current.key);
    const QString key = m_current.key;
    const QString message = error.trimmed();
    if (ok) {
        m_failed.remove(key);
    } else {
        m_failed.insert(key, message.isEmpty() ? tr("LaTeX error") : message);
    }
    if (m_tempDir) {
        delete m_tempDir;
        m_tempDir = nullptr;
    }
    m_running = false;

    if (ok)
        emit rendered(key);
    else
        emit failed(key, m_failed.value(key));

    if (m_queue.isEmpty())
        emit busyChanged(false);
    QTimer::singleShot(0, this, &LatexRenderer::startNext);
    m_finishing = false;
}
