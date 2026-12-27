#pragma once

#include <QHash>
#include <QImage>
#include <QObject>
#include <QProcess>
#include <QQueue>
#include <QSet>
#include <QString>
#include <QTimer>

class QTemporaryDir;

// Compiles LaTeX fragments with Tectonic to a cropped standalone PDF, then
// rasterizes that PDF with Poppler Qt6 into a cached PNG. Work is queued and
// runs one process at a time so the UI never blocks and memory stays low.
class LatexRenderer : public QObject
{
    Q_OBJECT
public:
    // Logical resolution for cached preview images. Rendering at 96 dpi lets
    // Qt draw formulas at 1:1 without an unsmoothed downscale, which would
    // thin out math strokes such as +, = and square-root bars.
    static constexpr int kRenderDpi = 96;
    explicit LatexRenderer(QObject *parent = nullptr);
    ~LatexRenderer() override;

    QString cacheDirectory() const { return m_cacheDir; }
    QString keyFor(const QString &tex, bool display) const;
    QString imagePath(const QString &key) const;
    bool hasImage(const QString &key) const;
    bool isPending(const QString &key) const;
    bool isFailed(const QString &key) const;
    QString errorFor(const QString &key) const;
    bool tectonicAvailable() const;
    int pendingCount() const { return int(m_pending.size()); }

    // Invalidates the negative cache, so an edited formula can be tried again.
    void clearFailures();

public slots:
    // Starts a compile if the result is not cached, queued or known to fail.
    void request(const QString &tex, bool display);

signals:
    void rendered(const QString &key);
    void failed(const QString &key, const QString &error);
    void busyChanged(bool busy);

private slots:
    void onProcessFinished(int exitCode, QProcess::ExitStatus exitStatus);
    void onProcessError(QProcess::ProcessError error);
    void startNext();
    void onTimeout();

private:
    struct Request
    {
        QString key;
        QString tex;
        bool display = false;
    };

    void finishCurrent(bool ok, const QString &error = QString());
    bool writePng(const QString &pdfPath, const QString &pngPath, QString *error) const;
    static QString cleanError(const QString &raw);

    QString m_cacheDir;
    QString m_tectonic;
    QProcess *m_process = nullptr;
    QTimer *m_timeout = nullptr;
    QTemporaryDir *m_tempDir = nullptr;
    QQueue<Request> m_queue;
    QSet<QString> m_pending;
    QHash<QString, QString> m_failed;
    Request m_current;
    bool m_running = false;
    bool m_finishing = false;
};
