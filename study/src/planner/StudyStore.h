// SQLite storage for exams, deadlines, tasks and events in Cutefish Study.
#ifndef CUTEFISH_STUDY_STUDY_STORE_H
#define CUTEFISH_STUDY_STUDY_STORE_H

#include <QColor>
#include <QDate>
#include <QDateTime>
#include <QList>
#include <QObject>
#include <QString>
#include <QTime>
#include <QVariantList>

struct StudyEvent {
    int id = -1;
    QString title;
    QString kind = QStringLiteral("event"); // "exam", "deadline", "task", "event"
    QString subject;
    QDate date;
    QTime startTime;     // invalid when all-day
    QTime endTime;
    QString location;
    QString notes;
    bool done = false;
    QDateTime reminder;  // invalid when unset
};

class StudyStore : public QObject
{
    Q_OBJECT
public:
    explicit StudyStore(QObject *parent = nullptr);
    ~StudyStore() override;

    Q_DISABLE_COPY_MOVE(StudyStore)

    bool open(const QString &dbPath);
    bool isOpen() const;
    QString databasePath() const;

    QList<StudyEvent> events() const;
    QList<StudyEvent> eventsForDate(const QDate &date) const;
    QList<StudyEvent> eventsInRange(const QDate &from, const QDate &to) const;

    int addEvent(const StudyEvent &event);     // returns new id or -1
    bool updateEvent(const StudyEvent &event);
    bool removeEvent(int id);
    bool setDone(int id, bool done);

    bool exportIcs(const QString &path) const;
    // One-way sync of all events into the Cutefish Calendar app's data
    // directory (one .ics file per event in a dedicated calendar).
    bool syncToCutefishCalendar() const;

    static QColor kindColor(const QString &kind);
    static QString kindLabel(const QString &kind);

signals:
    void eventsChanged();

private:
    bool createSchema();
    QString eventIcs(const StudyEvent &e, const QString &stamp) const;
    QList<StudyEvent> queryEvents(const QString &where, const QVariantList &binds) const;
    static StudyEvent readEvent(const class QSqlQuery &query);

    QString m_connectionName;
    QString m_dbPath;
};

#endif
