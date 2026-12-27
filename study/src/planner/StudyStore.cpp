#include "StudyStore.h"

#include <QAtomicInteger>
#include <QDir>
#include <QThread>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QSet>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QStandardPaths>
#include <QTextStream>
#include <QUuid>
#include <QVariant>

namespace {

QAtomicInteger<int> s_connectionCounter{0};

QString isoDate(const QDate &date)
{
    return date.isValid() ? date.toString(Qt::ISODate) : QString();
}

QString isoTime(const QTime &time)
{
    return time.isValid() ? time.toString(QStringLiteral("HH:mm")) : QString();
}

QString isoDateTime(const QDateTime &dt)
{
    return dt.isValid() ? dt.toString(QStringLiteral("yyyy-MM-ddTHH:mm:ss")) : QString();
}

QVariant nullableString(const QString &value)
{
    return value.trimmed().isEmpty() ? QVariant() : QVariant(value.trimmed());
}

QVariant nullableTime(const QTime &time)
{
    return time.isValid() ? QVariant(isoTime(time)) : QVariant();
}

QString normalizedKind(const QString &kind)
{
    const QString k = kind.trimmed().toLower();
    if (k == QStringLiteral("exam") || k == QStringLiteral("deadline") || k == QStringLiteral("task")
        || k == QStringLiteral("event"))
        return k;
    return QStringLiteral("event");
}

QString icsEscape(QString value)
{
    value.replace(QLatin1Char('\\'), QStringLiteral("\\\\"));
    value.replace(QLatin1Char(';'), QStringLiteral("\\;"));
    value.replace(QLatin1Char(','), QStringLiteral("\\,"));
    value.replace(QStringLiteral("\r\n"), QStringLiteral("\\n"));
    value.replace(QLatin1Char('\n'), QStringLiteral("\\n"));
    value.replace(QLatin1Char('\r'), QStringLiteral("\\n"));
    return value;
}

QString icsFold(const QString &line)
{
    // RFC 5545 asks for lines of at most 75 octets. Keep it simple and only
    // fold long plain lines at spaces so a UTF-8 sequence is never split.
    QByteArray bytes = line.toUtf8();
    if (bytes.size() <= 73)
        return line;
    QString folded;
    int currentBytes = 0;
    const QStringList words = line.split(QLatin1Char(' '));
    QString current;
    for (int i = 0; i < words.size(); ++i) {
        const QString &word = words.at(i);
        const int add = word.toUtf8().size() + (current.isEmpty() ? 0 : 1);
        if (currentBytes + add > 73 && !current.isEmpty()) {
            folded += current + QStringLiteral("\r\n ");
            current = word;
            currentBytes = word.toUtf8().size();
        } else {
            if (!current.isEmpty()) {
                current += QLatin1Char(' ');
                currentBytes += 1;
            }
            current += word;
            currentBytes += word.toUtf8().size();
        }
    }
    folded += current;
    return folded;
}

} // namespace

StudyStore::StudyStore(QObject *parent)
    : QObject(parent)
{
    m_connectionName = QStringLiteral("cutefish-study-store-%1").arg(s_connectionCounter.fetchAndAddRelaxed(1));
}

StudyStore::~StudyStore()
{
    if (QSqlDatabase::contains(m_connectionName)) {
        {
            QSqlDatabase db = QSqlDatabase::database(m_connectionName, false);
            if (db.isOpen())
                db.close();
        }
        QSqlDatabase::removeDatabase(m_connectionName);
    }
}

bool StudyStore::open(const QString &dbPath)
{
    if (dbPath.trimmed().isEmpty())
        return false;

    if (QSqlDatabase::contains(m_connectionName)) {
        {
            QSqlDatabase old = QSqlDatabase::database(m_connectionName, false);
            if (old.isOpen())
                old.close();
        }
        QSqlDatabase::removeDatabase(m_connectionName);
    }

    const QString absolute = QFileInfo(dbPath).absoluteFilePath();
    const QDir parent = QFileInfo(absolute).absoluteDir();
    if (!parent.exists() && !QDir().mkpath(parent.absolutePath()))
        return false;
    if (!QSqlDatabase::isDriverAvailable(QStringLiteral("QSQLITE")))
        return false;

    QSqlDatabase db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), m_connectionName);
    db.setDatabaseName(absolute);
    // Wait for a short write lock instead of failing at once when another
    // process (for example the calendar sync) is writing.
    db.setConnectOptions(QStringLiteral("QSQLITE_BUSY_TIMEOUT=5000"));
    if (!db.open()) {
        db = QSqlDatabase();
        QSqlDatabase::removeDatabase(m_connectionName);
        return false;
    }

    m_dbPath = absolute;
    if (!createSchema()) {
        db.close();
        db = QSqlDatabase();
        QSqlDatabase::removeDatabase(m_connectionName);
        m_dbPath.clear();
        return false;
    }

    QSqlQuery pragma(db);
    pragma.exec(QStringLiteral("PRAGMA journal_mode = WAL"));
    pragma.exec(QStringLiteral("PRAGMA synchronous = NORMAL"));
    pragma.exec(QStringLiteral("PRAGMA busy_timeout = 5000"));
    syncToCutefishCalendar();
    return true;
}

bool StudyStore::isOpen() const
{
    if (!QSqlDatabase::contains(m_connectionName))
        return false;
    return QSqlDatabase::database(m_connectionName, false).isOpen();
}

QString StudyStore::databasePath() const
{
    return m_dbPath;
}

bool StudyStore::createSchema()
{
    QSqlDatabase db = QSqlDatabase::database(m_connectionName, false);
    QSqlQuery q(db);
    const QString sql = QStringLiteral(
            "CREATE TABLE IF NOT EXISTS events ("
            " id INTEGER PRIMARY KEY AUTOINCREMENT,"
            " title TEXT NOT NULL,"
            " kind TEXT NOT NULL DEFAULT 'event',"
            " subject TEXT,"
            " date TEXT NOT NULL,"
            " start_time TEXT,"
            " end_time TEXT,"
            " location TEXT,"
            " notes TEXT,"
            " done INTEGER NOT NULL DEFAULT 0,"
            " reminder TEXT"
            ")");
    if (!q.exec(sql))
        return false;
    if (!q.exec(QStringLiteral("CREATE INDEX IF NOT EXISTS idx_events_date ON events(date, start_time)")))
        return false;
    return true;
}

StudyEvent StudyStore::readEvent(const QSqlQuery &q)
{
    StudyEvent e;
    e.id = q.value(QStringLiteral("id")).toInt();
    e.title = q.value(QStringLiteral("title")).toString();
    e.kind = normalizedKind(q.value(QStringLiteral("kind")).toString());
    e.subject = q.value(QStringLiteral("subject")).toString();
    e.date = QDate::fromString(q.value(QStringLiteral("date")).toString(), Qt::ISODate);
    const QString st = q.value(QStringLiteral("start_time")).toString();
    const QString et = q.value(QStringLiteral("end_time")).toString();
    e.startTime = st.isEmpty() ? QTime() : QTime::fromString(st, QStringLiteral("HH:mm"));
    e.endTime = et.isEmpty() ? QTime() : QTime::fromString(et, QStringLiteral("HH:mm"));
    e.location = q.value(QStringLiteral("location")).toString();
    e.notes = q.value(QStringLiteral("notes")).toString();
    e.done = q.value(QStringLiteral("done")).toInt() != 0;
    const QString rem = q.value(QStringLiteral("reminder")).toString();
    if (!rem.isEmpty()) {
        e.reminder = QDateTime::fromString(rem, QStringLiteral("yyyy-MM-ddTHH:mm:ss"));
        if (!e.reminder.isValid())
            e.reminder = QDateTime::fromString(rem, Qt::ISODate);
    }
    return e;
}

QList<StudyEvent> StudyStore::queryEvents(const QString &where, const QVariantList &binds) const
{
    QList<StudyEvent> result;
    if (!QSqlDatabase::contains(m_connectionName))
        return result;
    QSqlDatabase db = QSqlDatabase::database(m_connectionName, false);
    if (!db.isOpen())
        return result;

    QString sql = QStringLiteral(
            "SELECT id, title, kind, subject, date, start_time, end_time, location, notes, done, reminder "
            "FROM events");
    if (!where.isEmpty())
        sql += QStringLiteral(" WHERE ") + where;
    sql += QStringLiteral(" ORDER BY date ASC, CASE WHEN start_time IS NULL OR start_time = '' THEN 0 ELSE 1 END ASC,"
                          " COALESCE(start_time, '') ASC, id ASC");

    QSqlQuery q(db);
    if (!q.prepare(sql))
        return result;
    for (const QVariant &bind : binds)
        q.addBindValue(bind);
    if (!q.exec())
        return result;
    while (q.next())
        result.push_back(readEvent(q));
    return result;
}

QList<StudyEvent> StudyStore::events() const
{
    return queryEvents(QString(), {});
}

QList<StudyEvent> StudyStore::eventsForDate(const QDate &date) const
{
    if (!date.isValid())
        return {};
    return queryEvents(QStringLiteral("date = ?"), {isoDate(date)});
}

QList<StudyEvent> StudyStore::eventsInRange(const QDate &from, const QDate &to) const
{
    if (!from.isValid() || !to.isValid() || to < from)
        return {};
    return queryEvents(QStringLiteral("date >= ? AND date <= ?"), {isoDate(from), isoDate(to)});
}

int StudyStore::addEvent(const StudyEvent &event)
{
    if (!isOpen() || event.title.trimmed().isEmpty() || !event.date.isValid())
        return -1;
    QSqlDatabase db = QSqlDatabase::database(m_connectionName, false);
    QSqlQuery q(db);
    q.prepare(QStringLiteral(
            "INSERT INTO events (title, kind, subject, date, start_time, end_time, location, notes, done, reminder)"
            " VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?)"));
    q.addBindValue(event.title.trimmed());
    q.addBindValue(normalizedKind(event.kind));
    q.addBindValue(nullableString(event.subject));
    q.addBindValue(isoDate(event.date));
    q.addBindValue(nullableTime(event.startTime));
    q.addBindValue(nullableTime(event.endTime));
    q.addBindValue(nullableString(event.location));
    q.addBindValue(event.notes.trimmed().isEmpty() ? QVariant() : QVariant(event.notes.trimmed()));
    q.addBindValue(event.done ? 1 : 0);
    q.addBindValue(event.reminder.isValid() ? QVariant(isoDateTime(event.reminder)) : QVariant());
    if (!q.exec()) {
        qWarning("StudyStore: cannot add event: %s", qPrintable(q.lastError().text()));
        return -1;
    }
    const int id = q.lastInsertId().toInt();
    syncToCutefishCalendar();
    emit eventsChanged();
    return id;
}

bool StudyStore::updateEvent(const StudyEvent &event)
{
    if (!isOpen() || event.id < 0 || event.title.trimmed().isEmpty() || !event.date.isValid())
        return false;
    QSqlDatabase db = QSqlDatabase::database(m_connectionName, false);
    QSqlQuery q(db);
    q.prepare(QStringLiteral(
            "UPDATE events SET title = ?, kind = ?, subject = ?, date = ?, start_time = ?, end_time = ?,"
            " location = ?, notes = ?, done = ?, reminder = ? WHERE id = ?"));
    q.addBindValue(event.title.trimmed());
    q.addBindValue(normalizedKind(event.kind));
    q.addBindValue(nullableString(event.subject));
    q.addBindValue(isoDate(event.date));
    q.addBindValue(nullableTime(event.startTime));
    q.addBindValue(nullableTime(event.endTime));
    q.addBindValue(nullableString(event.location));
    q.addBindValue(event.notes.trimmed().isEmpty() ? QVariant() : QVariant(event.notes.trimmed()));
    q.addBindValue(event.done ? 1 : 0);
    q.addBindValue(event.reminder.isValid() ? QVariant(isoDateTime(event.reminder)) : QVariant());
    q.addBindValue(event.id);
    if (!q.exec()) {
        qWarning("StudyStore: cannot update event: %s", qPrintable(q.lastError().text()));
        return false;
    }
    const bool changed = q.numRowsAffected() > 0;
    if (changed) {
        syncToCutefishCalendar();
        emit eventsChanged();
    }
    return changed;
}

bool StudyStore::removeEvent(int id)
{
    if (!isOpen() || id < 0)
        return false;
    QSqlDatabase db = QSqlDatabase::database(m_connectionName, false);
    if (!db.isOpen())
        return false;
    for (int attempt = 0; attempt < 5; ++attempt) {
        QSqlQuery q(db);
        q.prepare(QStringLiteral("DELETE FROM events WHERE id = ?"));
        q.addBindValue(id);
        if (q.exec()) {
            const bool removed = q.numRowsAffected() > 0;
            if (removed) {
                syncToCutefishCalendar();
                emit eventsChanged();
            }
            return removed;
        }
        const QString reason = q.lastError().text();
        const QString lower = reason.toLower();
        const bool busy = lower.contains(QStringLiteral("locked")) || lower.contains(QStringLiteral("busy"));
        if (!busy || attempt == 4) {
            qWarning("StudyStore: cannot delete event %d: %s", id, qPrintable(reason));
            return false;
        }
        QThread::msleep(60);
    }
    return false;
}

bool StudyStore::setDone(int id, bool done)
{
    if (!isOpen() || id < 0)
        return false;
    QSqlDatabase db = QSqlDatabase::database(m_connectionName, false);
    QSqlQuery q(db);
    q.prepare(QStringLiteral("UPDATE events SET done = ? WHERE id = ?"));
    q.addBindValue(done ? 1 : 0);
    q.addBindValue(id);
    if (!q.exec())
        return false;
    const bool changed = q.numRowsAffected() > 0;
    if (changed) {
        syncToCutefishCalendar();
        emit eventsChanged();
    }
    return changed;
}

bool StudyStore::exportIcs(const QString &path) const
{
    if (path.trimmed().isEmpty() || !isOpen())
        return false;
    const QString absolute = QFileInfo(path).absoluteFilePath();
    const QDir parent = QFileInfo(absolute).absoluteDir();
    if (!parent.exists() && !QDir().mkpath(parent.absolutePath()))
        return false;
    QFile file(absolute);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text))
        return false;

    QTextStream out(&file);
    out.setEncoding(QStringConverter::Utf8);
    auto line = [&out](const QString &value) { out << icsFold(value) << "\r\n"; };

    line(QStringLiteral("BEGIN:VCALENDAR"));
    line(QStringLiteral("VERSION:2.0"));
    line(QStringLiteral("PRODID:-//Cutefish Study//Planner//EN"));
    line(QStringLiteral("CALSCALE:GREGORIAN"));
    line(QStringLiteral("METHOD:PUBLISH"));
    line(QStringLiteral("X-WR-CALNAME:Cutefish Study"));

    const QDateTime now = QDateTime::currentDateTimeUtc();
    const QString stamp = now.toString(QStringLiteral("yyyyMMdd'T'HHmmss'Z'"));
    for (const StudyEvent &e : events()) {
        line(QStringLiteral("BEGIN:VEVENT"));
        line(QStringLiteral("UID:cutefish-study-%1@localhost").arg(e.id));
        line(QStringLiteral("DTSTAMP:%1").arg(stamp));
        if (e.startTime.isValid()) {
            const QTime end = e.endTime.isValid() && e.endTime > e.startTime
                    ? e.endTime
                    : e.startTime.addSecs(3600);
            line(QStringLiteral("DTSTART:%1T%2").arg(e.date.toString(QStringLiteral("yyyyMMdd")),
                                                       e.startTime.toString(QStringLiteral("HHmmss"))));
            line(QStringLiteral("DTEND:%1T%2").arg(e.date.toString(QStringLiteral("yyyyMMdd")),
                                                     end.toString(QStringLiteral("HHmmss"))));
        } else {
            const QDate next = e.date.addDays(1);
            line(QStringLiteral("DTSTART;VALUE=DATE:%1").arg(e.date.toString(QStringLiteral("yyyyMMdd"))));
            line(QStringLiteral("DTEND;VALUE=DATE:%1").arg(next.toString(QStringLiteral("yyyyMMdd"))));
        }
        line(QStringLiteral("SUMMARY:%1").arg(icsEscape(e.title)));
        line(QStringLiteral("CATEGORIES:%1").arg(icsEscape(kindLabel(e.kind))));
        if (!e.subject.trimmed().isEmpty())
            line(QStringLiteral("DESCRIPTION:%1").arg(icsEscape(
                    QStringLiteral("Subject: %1").arg(e.subject.trimmed()) + (e.notes.trimmed().isEmpty()
                                                                                   ? QString()
                                                                                   : QStringLiteral("\n") + e.notes))));
        else if (!e.notes.trimmed().isEmpty())
            line(QStringLiteral("DESCRIPTION:%1").arg(icsEscape(e.notes)));
        if (!e.location.trimmed().isEmpty())
            line(QStringLiteral("LOCATION:%1").arg(icsEscape(e.location.trimmed())));
        if (e.reminder.isValid()) {
            const qint64 minutes = qMax<qint64>(0, e.reminder.secsTo(e.startTime.isValid()
                                                                              ? QDateTime(e.date, e.startTime)
                                                                              : QDateTime(e.date, QTime(9, 0))) / 60);
            line(QStringLiteral("BEGIN:VALARM"));
            line(QStringLiteral("ACTION:DISPLAY"));
            line(QStringLiteral("TRIGGER:-PT%1M").arg(minutes));
            line(QStringLiteral("DESCRIPTION:%1").arg(icsEscape(e.title)));
            line(QStringLiteral("END:VALARM"));
        }
        line(QStringLiteral("END:VEVENT"));
    }
    line(QStringLiteral("END:VCALENDAR"));
    out.flush();
    const bool ok = file.error() == QFileDevice::NoError;
    file.close();
    return ok;
}

QString StudyStore::eventIcs(const StudyEvent &e, const QString &stamp) const
{
    QStringList lines;
    lines << QStringLiteral("BEGIN:VCALENDAR")
          << QStringLiteral("VERSION:2.0")
          << QStringLiteral("PRODID:-//Cutefish Study//EN")
          << QStringLiteral("BEGIN:VEVENT")
          << QStringLiteral("UID:cutefish-study-%1@cutefish-study").arg(e.id)
          << QStringLiteral("DTSTAMP:%1").arg(stamp);
    if (e.startTime.isValid()) {
        const QTime end = e.endTime.isValid() && e.endTime > e.startTime
                ? e.endTime
                : e.startTime.addSecs(3600);
        lines << QStringLiteral("DTSTART:%1T%2").arg(e.date.toString(QStringLiteral("yyyyMMdd")),
                                                    e.startTime.toString(QStringLiteral("HHmmss")))
              << QStringLiteral("DTEND:%1T%2").arg(e.date.toString(QStringLiteral("yyyyMMdd")),
                                                  end.toString(QStringLiteral("HHmmss")));
    } else {
        lines << QStringLiteral("DTSTART;VALUE=DATE:%1").arg(e.date.toString(QStringLiteral("yyyyMMdd")))
              << QStringLiteral("DTEND;VALUE=DATE:%1").arg(e.date.addDays(1).toString(QStringLiteral("yyyyMMdd")));
    }
    const QString title = (e.done ? QStringLiteral("\u2713 ") : QString()) + e.title.trimmed();
    lines << QStringLiteral("SUMMARY:%1").arg(icsEscape(title))
          << QStringLiteral("CATEGORIES:%1").arg(icsEscape(kindLabel(e.kind)));
    QString description;
    if (!e.subject.trimmed().isEmpty())
        description += QStringLiteral("Subject: %1").arg(e.subject.trimmed());
    const QString status = QStringLiteral("Kind: %1%2").arg(e.kind, e.done ? QStringLiteral(" (done)") : QString());
    description += (description.isEmpty() ? QString() : QStringLiteral("\n")) + status;
    if (!e.notes.trimmed().isEmpty())
        description += QStringLiteral("\n") + e.notes.trimmed();
    lines << QStringLiteral("DESCRIPTION:%1").arg(icsEscape(description));
    if (!e.location.trimmed().isEmpty())
        lines << QStringLiteral("LOCATION:%1").arg(icsEscape(e.location.trimmed()));
    if (e.reminder.isValid()) {
        const qint64 minutes = qMax<qint64>(0, e.reminder.secsTo(e.startTime.isValid()
                                                                          ? QDateTime(e.date, e.startTime)
                                                                          : QDateTime(e.date, QTime(9, 0))) / 60);
        lines << QStringLiteral("BEGIN:VALARM")
              << QStringLiteral("ACTION:DISPLAY")
              << QStringLiteral("DESCRIPTION:%1").arg(icsEscape(title))
              << QStringLiteral("TRIGGER:-PT%1M").arg(minutes)
              << QStringLiteral("END:VALARM");
    }
    lines << QStringLiteral("END:VEVENT") << QStringLiteral("END:VCALENDAR");
    QString out;
    for (const QString &line : lines)
        out += icsFold(line) + QStringLiteral("\r\n");
    return out;
}

bool StudyStore::syncToCutefishCalendar() const
{
    if (!isOpen())
        return false;
    // Tests isolate their data with XDG_DATA_HOME, so this never touches the
    // real calendar there either.
    const QString dataHome = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
    if (dataHome.isEmpty())
        return false;
    const QString dirPath = dataHome + QStringLiteral("/cutefish-calendar/calendars/cutefish-study");
    QDir dir(dirPath);
    if (!dir.exists() && !QDir().mkpath(dirPath)) {
        qWarning("StudyStore: cannot create calendar folder %s", qPrintable(dirPath));
        return false;
    }
    const auto ensureFile = [&dir](const QString &name, const QByteArray &content) {
        QFile existing(dir.filePath(name));
        if (existing.exists() && existing.open(QIODevice::ReadOnly)) {
            const QByteArray current = existing.readAll();
            existing.close();
            if (current == content)
                return;
        }
        QSaveFile out(dir.filePath(name));
        if (!out.open(QIODevice::WriteOnly) || out.write(content) != content.size() || !out.commit()) {
            out.cancelWriting();
            qWarning("StudyStore: cannot write calendar file %s", qPrintable(dir.filePath(name)));
        }
    };
    {
        QFile nameFile(QDir(dirPath).filePath(QStringLiteral("displayname")));
        bool legacy = false;
        if (nameFile.open(QIODevice::ReadOnly)) {
            legacy = nameFile.readAll().trimmed() == QByteArray("Cutefish Study");
            nameFile.close();
        }
        if (legacy) {
            QSaveFile out(QDir(dirPath).filePath(QStringLiteral("displayname")));
            if (out.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
                out.write(QByteArray("Study\n"));
                out.commit();
            }
        } else {
            ensureFile(QStringLiteral("displayname"), QByteArray("Study\n"));
        }
    }
    ensureFile(QStringLiteral("color"), QByteArray("#3385FF\n"));

    const QList<StudyEvent> all = events();
    const QString stamp = QDateTime::currentDateTimeUtc().toString(QStringLiteral("yyyyMMdd'T'HHmmss'Z'"));
    QSet<QString> wanted;
    bool ok = true;
    for (const StudyEvent &e : all) {
        const QString name = QStringLiteral("cutefish-study-%1.ics").arg(e.id);
        wanted.insert(name);
        const QByteArray content = eventIcs(e, stamp).toUtf8();
        QFile existing(dir.filePath(name));
        if (existing.exists() && existing.open(QIODevice::ReadOnly)) {
            const QByteArray current = existing.readAll();
            existing.close();
            if (current == content)
                continue;
        }
        QSaveFile out(dir.filePath(name));
        if (!out.open(QIODevice::WriteOnly) || out.write(content) != content.size() || !out.commit()) {
            out.cancelWriting();
            qWarning("StudyStore: cannot write calendar event %s", qPrintable(dir.filePath(name)));
            ok = false;
        }
    }
    const QStringList files = dir.entryList({QStringLiteral("cutefish-study-*.ics")}, QDir::Files);
    for (const QString &name : files) {
        if (wanted.contains(name))
            continue;
        if (!QFile::remove(dir.filePath(name)) && QFile::exists(dir.filePath(name))) {
            qWarning("StudyStore: cannot remove old calendar event %s", qPrintable(name));
            ok = false;
        }
    }
    return ok;
}

QColor StudyStore::kindColor(const QString &kind)
{
    const QString k = normalizedKind(kind);
    if (k == QStringLiteral("exam"))
        return QColor(0xE0, 0x5B, 0x5B);
    if (k == QStringLiteral("deadline"))
        return QColor(0xE4, 0x9A, 0x21);
    if (k == QStringLiteral("task"))
        return QColor(0x2F, 0x7C, 0xF6);
    return QColor(0x2E, 0x9E, 0x6B);
}

QString StudyStore::kindLabel(const QString &kind)
{
    const QString k = normalizedKind(kind);
    if (k == QStringLiteral("exam"))
        return QStringLiteral("Exam");
    if (k == QStringLiteral("deadline"))
        return QStringLiteral("Deadline");
    if (k == QStringLiteral("task"))
        return QStringLiteral("Task");
    return QStringLiteral("Event");
}
