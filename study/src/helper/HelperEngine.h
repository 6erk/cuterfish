// Study helper engine: reads the materials in one folder (PDFs, Markdown,
// text, LaTeX, source code) and finds the passages that answer a question.
// Everything runs on the laptop, with no network and no account.
#pragma once

#include <QObject>
#include <QString>
#include <QStringList>
#include <QVector>

#include <atomic>
#include <memory>

struct HelperChunk {
    QString file;         // absolute file path
    QString displayName;  // file name, e.g. EIP_07.pdf
    QString relative;     // path relative to the folder
    int page = -1;        // 1-based page for PDFs, -1 for other files
    QString text;         // cleaned passage text
};

struct HelperHit {
    int chunk = -1;
    double score = 0.0;
    QString snippet;      // excerpt around the best match (plain text)
    QStringList terms;    // question terms that occur in the passage
};

class HelperEngine : public QObject
{
    Q_OBJECT
public:
    struct Job;

    explicit HelperEngine(QObject *parent = nullptr);
    ~HelperEngine() override;

    void setFolder(const QString &folder);
    void rebuild();
    QString folder() const { return m_folder; }
    bool isIndexing() const { return m_indexing; }
    bool isReady() const { return m_ready; }
    int chunkCount() const { return int(m_chunks.size()); }
    int fileCount() const { return int(m_files.size()); }
    int pageCount() const { return m_pages; }
    QStringList files() const { return m_files; }
    const HelperChunk &chunkAt(int index) const { return m_chunks.at(index); }
    QString summary() const;
    QString lastError() const { return m_lastError; }

    // Rank the passages for a free-text question.
    QVector<HelperHit> ask(const QString &question, int maxHits = 4) const;
    // One-sentence answer cut from the best passages; empty when nothing fits.
    QString leadAnswer(const QString &question, const QVector<HelperHit> &hits) const;

    static QStringList tokenize(const QString &text);
    static bool termMatches(const QString &token, const QString &term);
    // HTML for a label: escaped text with the question's terms in bold.
    static QString highlightHtml(const QString &text, const QString &question);
    // HTML for a source excerpt: closest windows around the terms, bold terms.
    static QString excerptHtml(const QString &text, const QString &question, int maxChars = 420);

    static const QStringList &stopWords();

signals:
    void indexingStarted(const QString &folder);
    void indexingProgress(int done, int total);
    void indexingFinished(bool ok, const QString &message);

private:
    friend struct HelperJobRunner;
    void applyResult(const std::shared_ptr<Job> &job);

    QString m_folder;
    QStringList m_files;
    QVector<HelperChunk> m_chunks;
    QVector<int> m_wordCounts;
    double m_avgWords = 1.0;
    int m_pages = 0;
    bool m_indexing = false;
    bool m_ready = false;
    QString m_lastError;
    quint64 m_generation = 0;
    std::shared_ptr<Job> m_job;
};
