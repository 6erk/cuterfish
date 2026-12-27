#include "HelperEngine.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QPointer>
#include <QSaveFile>
#include <QStandardPaths>
#include <QThread>

#include <algorithm>
#include <cmath>
#include <functional>

#include <poppler-qt6.h>

namespace {

constexpr int kMaxChunkChars = 950;
constexpr int kMaxFiles = 300;
constexpr int kMaxChunks = 6000;
constexpr int kMaxPagesPerPdf = 2500;
constexpr qint64 kMaxFileBytes = 60LL * 1024 * 1024;

QString cacheDir()
{
    const QString base = QStandardPaths::writableLocation(QStandardPaths::CacheLocation);
    const QString dir = QDir(base.isEmpty() ? QDir::tempPath() + QStringLiteral("/cutefish-study") : base)
                                .filePath(QStringLiteral("helper"));
    QDir().mkpath(dir);
    return dir;
}

bool isHiddenRelative(const QString &relative)
{
    const QStringList parts = relative.split(QLatin1Char('/'), Qt::SkipEmptyParts);
    for (const QString &part : parts) {
        if (part.startsWith(QLatin1Char('.')))
            return true;
    }
    return false;
}

// Break long text into passages of at most ~kMaxChunkChars, cutting at
// sentence or line ends so a passage stays readable.
QVector<QString> splitPassages(const QString &raw)
{
    QVector<QString> passages;
    QString current;
    const auto flush = [&]() {
        const QString t = current.simplified();
        if (t.size() >= 2)
            passages.push_back(t);
        current.clear();
    };
    const int n = int(raw.size());
    int i = 0;
    while (i < n) {
        int j = i;
        while (j < n) {
            const QChar c = raw.at(j);
            if (c == QLatin1Char('\n')) {
                ++j;
                break;
            }
            if (c == QLatin1Char('.') || c == QLatin1Char('!') || c == QLatin1Char('?')
                || c == QLatin1Char(';')) {
                const int next = j + 1;
                if (next >= n) {
                    j = next;
                    break;
                }
                if (raw.at(next).isSpace()) {
                    j = next;
                    break;
                }
            }
            ++j;
        }
        const QString segment = raw.mid(i, j - i);
        i = j;
        int pos = 0;
        while (segment.size() - pos > kMaxChunkChars) {
            int cut = segment.lastIndexOf(QLatin1Char(' '), pos + kMaxChunkChars);
            if (cut <= pos)
                cut = pos + kMaxChunkChars;
            current += segment.mid(pos, cut - pos);
            flush();
            pos = cut;
        }
        if (current.simplified().size() + segment.simplified().size() + 1 > kMaxChunkChars
            && !current.simplified().isEmpty())
            flush();
        if (!current.isEmpty() && !raw.at(std::max(0, i - 1)).isSpace())
            current += QLatin1Char(' ');
        current += segment;
        if (current.simplified().size() >= kMaxChunkChars)
            flush();
    }
    flush();
    return passages;
}

int wordCount(const QString &text)
{
    int count = 0;
    bool inWord = false;
    for (const QChar c : text) {
        const bool wordChar = c.isLetterOrNumber();
        if (wordChar && !inWord)
            ++count;
        inWord = wordChar;
    }
    return count;
}

int firstMatchPos(const QString &lowerText, const QStringList &terms)
{
    int best = -1;
    for (const QString &term : terms) {
        const int pos = lowerText.indexOf(term);
        if (pos >= 0 && (best < 0 || pos < best))
            best = pos;
    }
    return best;
}

} // namespace

struct HelperEngine::Job {
    quint64 generation = 0;
    QString folder;
    std::atomic<bool> cancelled {false};
    QStringList files;
    QVector<HelperChunk> chunks;
    QVector<int> wordCounts;
    int pages = 0;
    QString error;
};

namespace {

void runIndexJob(const std::shared_ptr<HelperEngine::Job> &job,
                 const std::function<void(int, int)> &progress)
{
    const QDir root(job->folder);
    if (!root.exists()) {
        job->error = QStringLiteral("Folder not found: %1").arg(job->folder);
        return;
    }

    static const QStringList filters = {
        QStringLiteral("*.pdf"), QStringLiteral("*.md"), QStringLiteral("*.markdown"),
        QStringLiteral("*.txt"), QStringLiteral("*.tex"), QStringLiteral("*.c"),
        QStringLiteral("*.h"), QStringLiteral("*.cpp"), QStringLiteral("*.hpp"),
        QStringLiteral("*.cc"), QStringLiteral("*.py"), QStringLiteral("*.java"),
        QStringLiteral("*.html"), QStringLiteral("*.rst"),
    };
    QStringList paths;
    QDirIterator it(root.absolutePath(), filters, QDir::Files | QDir::Readable,
                    QDirIterator::Subdirectories);
    while (it.hasNext()) {
        if (job->cancelled)
            return;
        const QString path = it.next();
        const QString relative = root.relativeFilePath(path);
        if (isHiddenRelative(relative))
            continue;
        const QFileInfo info(path);
        if (info.size() <= 0 || info.size() > kMaxFileBytes)
            continue;
        paths.push_back(path);
    }
    std::sort(paths.begin(), paths.end(), [&root](const QString &a, const QString &b) {
        return root.relativeFilePath(a).localeAwareCompare(root.relativeFilePath(b)) < 0;
    });
    if (paths.size() > kMaxFiles)
        paths = paths.mid(0, kMaxFiles);

    const QString cache = cacheDir();
    const int total = int(paths.size());
    progress(0, total);

    for (int index = 0; index < total; ++index) {
        if (job->cancelled)
            return;
        const QString path = paths[index];
        const QFileInfo info(path);
        const bool isPdf = info.suffix().compare(QStringLiteral("pdf"), Qt::CaseInsensitive) == 0;
        const QString relative = root.relativeFilePath(path);

        // Cache the extracted text per file version, so later visits are instant.
        const QByteArray keySource = (info.absoluteFilePath() + QLatin1Char('|')
                                      + QString::number(info.size()) + QLatin1Char('|')
                                      + QString::number(info.lastModified().toSecsSinceEpoch()))
                                             .toUtf8();
        const QString cacheFile = QDir(cache).filePath(
                QString::fromLatin1(QCryptographicHash::hash(keySource, QCryptographicHash::Sha1).toHex())
                + QStringLiteral(".txt"));
        QString text;
        bool cached = false;
        {
            QFile cf(cacheFile);
            if (cf.exists() && cf.open(QIODevice::ReadOnly)) {
                text = QString::fromUtf8(cf.readAll());
                cached = true;
            }
        }
        if (!cached) {
            if (isPdf) {
                std::unique_ptr<Poppler::Document> doc(Poppler::Document::load(path));
                if (!doc || doc->isLocked()) {
                    job->files.push_back(relative);
                    progress(index + 1, total);
                    continue;
                }
                const int pages = std::min(doc->numPages(), kMaxPagesPerPdf);
                text.reserve(pages * 1200);
                for (int page = 0; page < pages; ++page) {
                    if (job->cancelled)
                        return;
                    std::unique_ptr<Poppler::Page> p = doc->page(page);
                    if (p)
                        text += p->text(QRectF());
                    text += QChar(QLatin1Char('\f'));
                }
            } else {
                QFile f(path);
                if (f.open(QIODevice::ReadOnly))
                    text = QString::fromUtf8(f.read(8 * 1024 * 1024));
            }
            if (!text.isEmpty()) {
                QSaveFile sf(cacheFile);
                if (sf.open(QIODevice::WriteOnly)) {
                    sf.write(text.toUtf8());
                    sf.commit();
                }
            }
        }

        const auto addPassage = [&](const QString &raw, int page) {
            for (const QString &passage : splitPassages(raw)) {
                if (job->chunks.size() >= kMaxChunks)
                    return;
                HelperChunk chunk;
                chunk.file = info.absoluteFilePath();
                chunk.displayName = info.fileName();
                chunk.relative = relative;
                chunk.page = page;
                chunk.text = passage;
                const int words = wordCount(passage);
                if (words < 3)
                    continue;
                job->chunks.push_back(chunk);
                job->wordCounts.push_back(words);
            }
        };

        if (isPdf) {
            const QStringList pages = text.split(QChar(QLatin1Char('\f')));
            job->pages += int(pages.size());
            for (int page = 0; page < pages.size(); ++page) {
                if (job->cancelled)
                    return;
                if (!pages.at(page).trimmed().isEmpty())
                    addPassage(pages.at(page), page + 1);
            }
        } else {
            addPassage(text, -1);
        }
        job->files.push_back(relative);
        progress(index + 1, total);
    }
}

} // namespace

const QStringList &HelperEngine::stopWords()
{
    static const QStringList words = QStringLiteral(
            "der die das den dem des ein eine einen einem einer eines einer "
            "und oder aber doch sondern ist sind war waren sein seid wird werden wurde wurden worden "
            "hat haben hatte hatten habe hast habt kann können konnte konnten muss müssen musste "
            "soll sollen sollte wollten will wollen wollte darf dürfen darf du dir dich er sie es wir ihr "
            "man mich mir mein meine meinen meinem meiner dein deine deinen deinem deiner sein seine seinen "
            "seinem seiner unser unsere unseren unserem unserer euer eure euren eurem "
            "mit von vom zu zum zur im in am an auf aus bei für über unter nach vor durch gegen ohne um "
            "als wie was wer wen wem wessen wo wann warum wieso weshalb welche welcher welches welchen welchem "
            "nicht kein keine keinen keinem keiner nichts mehr sehr auch noch nur schon sich selbst wenn dass "
            "dann also denn da dort hier diese dieser dieses diesen diesem diese jene jener "
            "the a an and or but is are was were be been being of to in on at for from with by as that this "
            "these those it its what which who whom how why when where do does did can could should would will "
            "you your yours i we they he she him her me my our ours not no so if then than there their about "
            "into over under between also very just only some any all each other such use used using")
            .split(QLatin1Char(' '), Qt::SkipEmptyParts);
    return words;
}

HelperEngine::HelperEngine(QObject *parent)
    : QObject(parent)
{
}

HelperEngine::~HelperEngine()
{
    if (m_job)
        m_job->cancelled = true;
}

QStringList HelperEngine::tokenize(const QString &text)
{
    static const QStringList &stop = stopWords();
    QStringList out;
    QString cur;
    const auto flush = [&]() {
        if (cur.isEmpty())
            return;
        const QString token = cur.toLower();
        cur.clear();
        if (stop.contains(token))
            return;
        if (token.size() < 2 && token.at(0).isDigit())
            return;
        out.push_back(token);
    };
    for (const QChar ch : text) {
        if (ch.isLetterOrNumber())
            cur += ch;
        else
            flush();
    }
    flush();
    return out;
}

bool HelperEngine::termMatches(const QString &token, const QString &term)
{
    if (token == term)
        return true;
    // Light stemming by prefix: "Zeiger" also finds "Zeigern", "Speicher"
    // also finds "Speicherverwaltung".
    if (term.size() >= 4 && token.startsWith(term))
        return true;
    if (token.size() >= 4 && term.startsWith(token))
        return true;
    return false;
}

void HelperEngine::setFolder(const QString &folder)
{
    const QString clean = QDir::cleanPath(folder.trimmed());
    if (clean.isEmpty())
        return;
    if (clean == m_folder && (m_ready || m_indexing))
        return;
    m_folder = clean;
    rebuild();
}

void HelperEngine::rebuild()
{
    if (m_job)
        m_job->cancelled = true;
    ++m_generation;
    m_files.clear();
    m_chunks.clear();
    m_wordCounts.clear();
    m_pages = 0;
    m_avgWords = 1.0;
    m_lastError.clear();
    m_ready = false;
    m_indexing = true;

    auto job = std::make_shared<Job>();
    job->generation = m_generation;
    job->folder = m_folder;
    m_job = job;
    emit indexingStarted(m_folder);

    if (m_folder.isEmpty() || !QDir(m_folder).exists()) {
        m_indexing = false;
        m_lastError = m_folder.isEmpty() ? QStringLiteral("No folder selected.")
                                         : QStringLiteral("Folder not found: %1").arg(m_folder);
        emit indexingFinished(false, m_lastError);
        return;
    }

    QPointer<HelperEngine> guard(this);
    QThread *thread = QThread::create([guard, job]() {
        runIndexJob(job, [guard, job](int done, int total) {
            HelperEngine *self = guard.data();
            if (!self || job->cancelled)
                return;
            QMetaObject::invokeMethod(self, [self, job, done, total] {
                if (job->generation == self->m_generation)
                    emit self->indexingProgress(done, total);
            }, Qt::QueuedConnection);
        });
        if (job->cancelled)
            return;
        HelperEngine *self = guard.data();
        if (!self)
            return;
        QMetaObject::invokeMethod(self, [self, job] { self->applyResult(job); }, Qt::QueuedConnection);
    });
    connect(thread, &QThread::finished, thread, &QObject::deleteLater);
    thread->start();
}

void HelperEngine::applyResult(const std::shared_ptr<Job> &job)
{
    if (job->generation != m_generation)
        return;
    m_job.reset();
    m_indexing = false;
    if (!job->error.isEmpty()) {
        m_ready = false;
        m_lastError = job->error;
        emit indexingFinished(false, job->error);
        return;
    }
    m_files = job->files;
    m_chunks = job->chunks;
    m_wordCounts = job->wordCounts;
    m_pages = job->pages;
    double sum = 0.0;
    for (int words : m_wordCounts)
        sum += words;
    m_avgWords = m_wordCounts.isEmpty() ? 1.0 : std::max(1.0, sum / m_wordCounts.size());
    m_ready = true;
    emit indexingFinished(true, summary());
}

QString HelperEngine::summary() const
{
    if (m_files.isEmpty())
        return m_folder.isEmpty() ? QStringLiteral("No folder selected")
                                  : QStringLiteral("No readable files in this folder");
    const int others = fileCount() - 0;
    QString text = QStringLiteral("%1 file%2").arg(others).arg(others == 1 ? QString() : QStringLiteral("s"));
    if (m_pages > 0)
        text += QStringLiteral(" \u00B7 %1 page%2").arg(m_pages).arg(m_pages == 1 ? QString() : QStringLiteral("s"));
    text += QStringLiteral(" \u00B7 %1 passages").arg(chunkCount());
    return text;
}

QVector<HelperHit> HelperEngine::ask(const QString &question, int maxHits) const
{
    QVector<HelperHit> hits;
    const QStringList rawTerms = tokenize(question);
    if (rawTerms.isEmpty() || m_chunks.isEmpty())
        return hits;
    QStringList terms;
    for (const QString &t : rawTerms) {
        if (!terms.contains(t))
            terms.push_back(t);
    }
    const int n = int(m_chunks.size());
    const int termCount = int(terms.size());
    QVector<int> df(termCount, 0);
    struct Posting { int chunk; int term; int tf; };
    QVector<Posting> postings;
    postings.reserve(n * 2);
    QVector<int> lengths(n, 1);

    for (int ci = 0; ci < n; ++ci) {
        const QStringList toks = tokenize(m_chunks.at(ci).text);
        lengths[ci] = std::max(1, int(toks.size()));
        QVector<int> tf(termCount, 0);
        for (const QString &tok : toks) {
            for (int ti = 0; ti < termCount; ++ti) {
                const QString &term = terms.at(ti);
                if (tok == term)
                    tf[ti] += 2;
                else if ((term.size() >= 4 && tok.startsWith(term))
                         || (tok.size() >= 4 && term.startsWith(tok)))
                    tf[ti] += 1;
            }
        }
        for (int ti = 0; ti < termCount; ++ti) {
            if (tf.at(ti) > 0) {
                ++df[ti];
                postings.push_back({ci, ti, tf.at(ti)});
            }
        }
    }

    QVector<double> idf(termCount, 0.0);
    for (int ti = 0; ti < termCount; ++ti) {
        const double d = df.at(ti);
        idf[ti] = std::log(1.0 + (n - d + 0.5) / (d + 0.5));
    }

    const double k1 = 1.2;
    const double b = 0.75;
    QVector<double> scores(n, 0.0);
    for (const Posting &p : postings) {
        const double dl = lengths.at(p.chunk);
        const double norm = k1 * (1.0 - b + b * dl / m_avgWords);
        const double tf = p.tf * 0.5;   // weighted counts: exact 1.0, prefix 0.5
        scores[p.chunk] += idf.at(p.term) * (tf * (k1 + 1.0)) / (tf + norm);
    }

    // Exact phrase bonus.
    const QString phrase = question.simplified().toLower();
    if (phrase.size() >= 4) {
        double maxIdf = 0.0;
        for (double v : idf)
            maxIdf = std::max(maxIdf, v);
        const double bonus = 0.6 * std::max(1.0, maxIdf);
        for (int ci = 0; ci < n; ++ci) {
            if (scores.at(ci) > 0.0 && m_chunks.at(ci).text.toLower().contains(phrase))
                scores[ci] += bonus;
        }
    }

    QVector<int> order;
    for (int ci = 0; ci < n; ++ci) {
        if (scores.at(ci) > 0.0)
            order.push_back(ci);
    }
    if (order.isEmpty())
        return hits;
    std::partial_sort(order.begin(), order.begin() + std::min<int>(maxHits * 3, int(order.size())), order.end(),
                      [&scores](int a, int b) { return scores.at(a) > scores.at(b); });
    const double best = scores.at(order.first());
    const double cutoff = best * 0.38;

    for (int ci : order) {
        if (hits.size() >= maxHits)
            break;
        if (scores.at(ci) < cutoff && !hits.isEmpty())
            break;
        const HelperChunk &chunk = m_chunks.at(ci);
        const QString lower = chunk.text.toLower();
        const int pos = firstMatchPos(lower, terms);
        QString snippet;
        if (chunk.text.size() <= 360) {
            snippet = chunk.text;
        } else {
            const int startRaw = std::max(0, (pos < 0 ? 0 : pos) - 110);
            int start = startRaw;
            while (start > 0 && chunk.text.at(start) != QLatin1Char(' '))
                --start;
            int end = std::min(int(chunk.text.size()), start + 360);
            while (end < chunk.text.size() && chunk.text.at(end) != QLatin1Char(' '))
                ++end;
            snippet = chunk.text.mid(start, end - start).trimmed();
            if (start > 0)
                snippet.prepend(QStringLiteral("\u2026 "));
            if (end < chunk.text.size())
                snippet.append(QStringLiteral(" \u2026"));
        }
        HelperHit hit;
        hit.chunk = ci;
        hit.score = scores.at(ci);
        hit.snippet = snippet;
        for (const QString &term : terms) {
            for (const QString &tok : tokenize(chunk.text)) {
                if (termMatches(tok, term)) {
                    hit.terms.push_back(term);
                    break;
                }
            }
        }
        hits.push_back(hit);
    }
    return hits;
}

QString HelperEngine::leadAnswer(const QString &question, const QVector<HelperHit> &hits) const
{
    const QStringList rawTerms = tokenize(question);
    if (rawTerms.isEmpty() || hits.isEmpty())
        return {};
    QStringList terms;
    for (const QString &t : rawTerms) {
        if (!terms.contains(t))
            terms.push_back(t);
    }
    QString best;
    int bestScore = 0;
    double bestDensity = 0.0;
    const int consider = std::min<int>(int(hits.size()), 2);
    for (int hi = 0; hi < consider; ++hi) {
        const int ci = hits.at(hi).chunk;
        if (ci < 0 || ci >= m_chunks.size())
            continue;
        const QString &text = m_chunks.at(ci).text;
        int pos = 0;
        const int n = int(text.size());
        while (pos < n) {
            int end = pos;
            while (end < n) {
                const QChar c = text.at(end);
                if (c == QLatin1Char('.') || c == QLatin1Char('!') || c == QLatin1Char('?')
                    || c == QLatin1Char(';') || c == QLatin1Char(':')) {
                    ++end;
                    if (end >= n || text.at(end).isSpace())
                        break;
                } else {
                    ++end;
                }
            }
            const QString sentence = text.mid(pos, end - pos).trimmed();
            pos = end + 1;
            if (sentence.size() < 25 || sentence.size() > 420)
                continue;
            const QStringList toks = tokenize(sentence);
            if (toks.isEmpty())
                continue;
            int distinct = 0;
            int exact = 0;
            for (const QString &term : terms) {
                bool found = false;
                bool isExact = false;
                for (const QString &tok : toks) {
                    if (termMatches(tok, term)) {
                        found = true;
                        if (tok == term)
                            isExact = true;
                    }
                }
                if (found) {
                    ++distinct;
                    if (isExact)
                        ++exact;
                }
            }
            if (distinct == 0)
                continue;
            const int score = distinct * 10 + exact * 2 - hi * 3 - (sentence.size() > 300 ? 2 : 0);
            const double density = double(distinct) / double(toks.size());
            if (score > bestScore || (score == bestScore && density > bestDensity)) {
                bestScore = score;
                best = sentence;
                bestDensity = density;
            }
        }
    }
    if (best.isEmpty())
        return {};
    // A lead answer must cover at least two question terms (or the only term).
    int matched = 0;
    const QStringList bestToks = tokenize(best);
    for (const QString &term : terms) {
        for (const QString &tok : bestToks) {
            if (termMatches(tok, term)) {
                ++matched;
                break;
            }
        }
    }
    if (matched < std::min<int>(2, int(terms.size())))
        return {};
    if (best.size() > 360)
        best = best.left(357).trimmed() + QStringLiteral("\u2026");
    return best;
}

QString HelperEngine::highlightHtml(const QString &text, const QString &question)
{
    const QStringList terms = tokenize(question);
    QString html;
    html.reserve(text.size() + 32);
    QString cur;
    const auto flush = [&]() {
        if (cur.isEmpty())
            return;
        bool hit = false;
        const QString lower = cur.toLower();
        for (const QString &term : terms) {
            if (termMatches(lower, term)) {
                hit = true;
                break;
            }
        }
        const QString escaped = cur.toHtmlEscaped();
        html += hit ? QStringLiteral("<b>%1</b>").arg(escaped) : escaped;
        cur.clear();
    };
    for (const QChar ch : text) {
        if (ch.isLetterOrNumber())
            cur += ch;
        else {
            flush();
            html += QString(ch).toHtmlEscaped();
        }
    }
    flush();
    return html;
}

QString HelperEngine::excerptHtml(const QString &text, const QString &question, int maxChars)
{
    if (text.size() <= maxChars)
        return highlightHtml(text, question);
    const QStringList terms = tokenize(question);
    const int pos = firstMatchPos(text.toLower(), terms);
    int start = std::max(0, (pos < 0 ? 0 : pos) - maxChars / 3);
    int end = std::min(int(text.size()), start + maxChars);
    if (start > 0) {
        const int space = text.indexOf(QLatin1Char(' '), start);
        if (space >= 0 && space < start + 24)
            start = space + 1;
    }
    if (end < text.size()) {
        const int space = text.lastIndexOf(QLatin1Char(' '), end);
        if (space > start + 40)
            end = space;
    }
    QString window = text.mid(start, end - start).trimmed();
    if (start > 0)
        window.prepend(QStringLiteral("\u2026 "));
    if (end < text.size())
        window.append(QStringLiteral(" \u2026"));
    return highlightHtml(window, question);
}
