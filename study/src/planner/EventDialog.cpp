#include "EventDialog.h"

#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDateEdit>
#include <QDir>
#include <QEvent>
#include <QFileInfo>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPlainTextEdit>
#include <QScreen>
#include <QShowEvent>
#include <QSpinBox>
#include <QStandardPaths>
#include <QTimeEdit>
#include <QVBoxLayout>
#include <QVariant>
#include <QMessageBox>

#include "PlannerStyle.h"
#include "../ui/Theme.h"

namespace {

QString kindKey(const QString &kind)
{
    const QString k = kind.trimmed().toLower();
    if (k == QStringLiteral("exam") || k == QStringLiteral("deadline") || k == QStringLiteral("task")
        || k == QStringLiteral("event"))
        return k;
    return QStringLiteral("event");
}

QLabel *fieldLabel(const QString &text)
{
    auto *label = new QLabel(text);
    label->setObjectName(QStringLiteral("eventFieldLabel"));
    label->setFont(plannerui::uiFont(11, 600));
    label->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
    return label;
}

QWidget *field(const QString &label, QWidget *input)
{
    auto *box = new QWidget;
    box->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
    auto *layout = new QVBoxLayout(box);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(5);
    layout->addWidget(fieldLabel(label));
    layout->addWidget(input);
    return box;
}

// QSS needs a file for the combo/spin arrow, so draw a tiny chevron once.
QString ensureChevronAsset()
{
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::CacheLocation)
            + QStringLiteral("/cutefish-study");
    QDir().mkpath(dir);
    const QString path = dir + QStringLiteral("/planner-chevron.png");
    if (QFileInfo::exists(path))
        return path;
    QImage image(20, 12, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    QPainter p(&image);
    p.setRenderHint(QPainter::Antialiasing, true);
    QPainterPath chevron;
    chevron.moveTo(4.0, 3.5);
    chevron.lineTo(10.0, 9.0);
    chevron.lineTo(16.0, 3.5);
    p.setPen(QPen(plannerui::muted(), 1.8, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.setBrush(Qt::NoBrush);
    p.drawPath(chevron);
    p.end();
    image.save(path, "PNG");
    return path;
}

} // namespace

EventDialog::EventDialog(QWidget *parent)
    : QDialog(parent)
{
    setWindowFlags(Qt::Dialog | Qt::FramelessWindowHint);
    setAttribute(Qt::WA_TranslucentBackground, true);
    setModal(true);
    setWindowTitle(QStringLiteral("Add exam"));
    buildUi();
    applyStyle();
    connect(Theme::notifier(), &ThemeNotifier::changed, this, &EventDialog::applyStyle);

    StudyEvent blank;
    blank.date = QDate::currentDate();
    blank.kind = QStringLiteral("exam");
    setEvent(blank);

    // Let the form keep its natural height; extra height would stretch labels.
    setFixedWidth(580);
    adjustSize();
    setFixedHeight(sizeHint().height());
}

void EventDialog::buildUi()
{
    auto *outer = new QVBoxLayout(this);
    outer->setContentsMargins(24, 24, 24, 24);
    outer->setSpacing(0);

    auto *card = new plannerui::GlassCard(this, 18);
    card->setTint(QColor(250, 252, 255, 248));
    card->setAttribute(Qt::WA_StyledBackground, false);
    m_card = card;
    outer->addWidget(card);

    auto *layout = new QVBoxLayout(card);
    layout->setContentsMargins(24, 20, 24, 20);
    layout->setSpacing(12);

    // Header (draggable).
    m_header = new QWidget(card);
    m_header->setObjectName(QStringLiteral("eventDialogHeader"));
    m_header->installEventFilter(this);
    auto *headerLayout = new QHBoxLayout(m_header);
    headerLayout->setContentsMargins(0, 0, 0, 0);
    headerLayout->setSpacing(10);
    m_heading = new QLabel(QStringLiteral("Add exam"), m_header);
    m_heading->setFont(plannerui::uiFont(20, 700));
    m_heading->setObjectName(QStringLiteral("eventHeading"));
    m_heading->installEventFilter(this);
    headerLayout->addWidget(m_heading, 1);
    auto *close = new plannerui::SoftButton(QStringLiteral("Close"), plannerui::SoftButton::Kind::Ghost, m_header);
    close->setCompact(true);
    close->setToolTip(QStringLiteral("Close without saving"));
    connect(close, &QAbstractButton::clicked, this, &QDialog::reject);
    headerLayout->addWidget(close, 0, Qt::AlignVCenter);
    layout->addWidget(m_header);

    // Title.
    m_title = new QLineEdit(card);
    m_title->setPlaceholderText(QStringLiteral("e.g. Maths mock exam"));
    m_title->setClearButtonEnabled(true);
    m_title->setAccessibleName(QStringLiteral("Title"));
    layout->addWidget(field(QStringLiteral("Title"), m_title));

    // Kind and subject.
    m_kind = new QComboBox(card);
    m_kind->addItem(QStringLiteral("Exam"), QStringLiteral("exam"));
    m_kind->addItem(QStringLiteral("Deadline"), QStringLiteral("deadline"));
    m_kind->addItem(QStringLiteral("Task"), QStringLiteral("task"));
    m_kind->addItem(QStringLiteral("Event"), QStringLiteral("event"));
    m_kind->setAccessibleName(QStringLiteral("Kind"));
    m_subject = new QLineEdit(card);
    m_subject->setPlaceholderText(QStringLiteral("Subject or course"));
    m_subject->setAccessibleName(QStringLiteral("Subject"));

    auto *row2 = new QGridLayout;
    row2->setContentsMargins(0, 0, 0, 0);
    row2->setHorizontalSpacing(12);
    row2->setVerticalSpacing(0);
    row2->addWidget(field(QStringLiteral("Kind"), m_kind), 0, 0);
    row2->addWidget(field(QStringLiteral("Subject"), m_subject), 0, 1);
    row2->setColumnStretch(0, 2);
    row2->setColumnStretch(1, 3);
    layout->addLayout(row2);

    // Date and location.
    m_date = new QDateEdit(card);
    m_date->setCalendarPopup(true);
    m_date->setDisplayFormat(QStringLiteral("ddd, d MMM yyyy"));
    m_date->setLocale(QLocale(QLocale::English, QLocale::UnitedKingdom));
    m_date->setAccessibleName(QStringLiteral("Date"));
    m_location = new QLineEdit(card);
    m_location->setPlaceholderText(QStringLiteral("Room or place"));
    m_location->setAccessibleName(QStringLiteral("Location"));

    auto *row3 = new QGridLayout;
    row3->setContentsMargins(0, 0, 0, 0);
    row3->setHorizontalSpacing(12);
    row3->setVerticalSpacing(0);
    row3->addWidget(field(QStringLiteral("Date"), m_date), 0, 0);
    row3->addWidget(field(QStringLiteral("Location"), m_location), 0, 1);
    row3->setColumnStretch(0, 3);
    row3->setColumnStretch(1, 2);
    layout->addLayout(row3);

    // All day + start + end.
    m_allDay = new QCheckBox(QStringLiteral("All day"), card);
    m_allDay->setFont(plannerui::uiFont(12, 500));
    m_start = new QTimeEdit(card);
    m_start->setDisplayFormat(QStringLiteral("HH:mm"));
    m_start->setTime(QTime(8, 0));
    m_start->setAccessibleName(QStringLiteral("Start time"));
    m_end = new QTimeEdit(card);
    m_end->setDisplayFormat(QStringLiteral("HH:mm"));
    m_end->setTime(QTime(9, 30));
    m_end->setAccessibleName(QStringLiteral("End time"));

    auto *timeWrap = new QWidget(card);
    auto *timeWrapLayout = new QHBoxLayout(timeWrap);
    timeWrapLayout->setContentsMargins(0, 0, 0, 0);
    timeWrapLayout->setSpacing(12);
    auto *startBox = field(QStringLiteral("Start"), m_start);
    auto *endBox = field(QStringLiteral("End"), m_end);
    timeWrapLayout->addWidget(startBox, 1);
    timeWrapLayout->addWidget(endBox, 1);
    auto *allDayWrap = field(QStringLiteral(" "), m_allDay);
    allDayWrap->setFixedWidth(74);
    timeWrapLayout->addWidget(allDayWrap, 0);
    layout->addWidget(timeWrap);

    // Reminder and done.
    auto *remindRow = new QWidget(card);
    auto *remindLayout = new QHBoxLayout(remindRow);
    remindLayout->setContentsMargins(0, 0, 0, 0);
    remindLayout->setSpacing(8);
    m_remind = new QCheckBox(QStringLiteral("Remind me"), card);
    m_remind->setFont(plannerui::uiFont(12, 500));
    m_remindMinutes = new QSpinBox(card);
    m_remindMinutes->setRange(0, 10080);
    m_remindMinutes->setValue(30);
    m_remindMinutes->setSuffix(QStringLiteral(" min before"));
    m_remindMinutes->setAccessibleName(QStringLiteral("Minutes before reminder"));
    m_remindMinutes->setFixedWidth(128);
    m_remindLabel = new QLabel(card);
    m_remindLabel->setFont(plannerui::uiFont(12, 500));
    m_remindLabel->setObjectName(QStringLiteral("eventFieldLabel"));
    remindLayout->addWidget(m_remind);
    remindLayout->addWidget(m_remindMinutes);
    remindLayout->addWidget(m_remindLabel);
    remindLayout->addStretch(1);
    m_done = new QCheckBox(QStringLiteral("Done"), card);
    m_done->setFont(plannerui::uiFont(12, 500));
    m_done->setToolTip(QStringLiteral("Mark this task as done"));
    remindLayout->addWidget(m_done);
    layout->addWidget(remindRow);

    // Notes.
    m_notes = new QPlainTextEdit(card);
    m_notes->setPlaceholderText(QStringLiteral("Topics, pages, room changes, anything to remember..."));
    m_notes->setFixedHeight(82);
    m_notes->setAccessibleName(QStringLiteral("Notes"));
    layout->addWidget(field(QStringLiteral("Notes"), m_notes));

    // Error line (reserved height so the layout does not jump).
    m_error = new QLabel(card);
    m_error->setFont(plannerui::uiFont(11, 500));
    m_error->setObjectName(QStringLiteral("eventError"));
    m_error->setFixedHeight(16);
    m_error->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    layout->addWidget(m_error);

    // Footer.
    auto *footer = new QHBoxLayout;
    footer->setContentsMargins(0, 0, 0, 0);
    footer->setSpacing(10);
    m_delete = new plannerui::SoftButton(QStringLiteral("Delete"), plannerui::SoftButton::Kind::Ghost, card);
    m_delete->setToolTip(QStringLiteral("Delete this entry"));
    footer->addWidget(m_delete);
    footer->addStretch(1);
    m_cancel = new plannerui::SoftButton(QStringLiteral("Cancel"), plannerui::SoftButton::Kind::Ghost, card);
    m_save = new plannerui::SoftButton(QStringLiteral("Save"), plannerui::SoftButton::Kind::Primary, card);
    footer->addWidget(m_cancel);
    footer->addWidget(m_save);
    layout->addLayout(footer);

    connect(m_cancel, &QAbstractButton::clicked, this, &QDialog::reject);
    connect(m_save, &QAbstractButton::clicked, this, &EventDialog::onSave);
    connect(m_delete, &QAbstractButton::clicked, this, [this] {
        const auto answer = QMessageBox::question(this, QStringLiteral("Delete entry"),
                                                  QStringLiteral("Delete \"%1\"? This cannot be undone.")
                                                          .arg(m_title->text().trimmed().isEmpty()
                                                                       ? QStringLiteral("this entry")
                                                                       : m_title->text().trimmed()),
                                                  QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
        if (answer != QMessageBox::Yes)
            return;
        m_deleteRequested = true;
        accept();
    });
    connect(m_title, &QLineEdit::returnPressed, this, &EventDialog::onSave);
    connect(m_title, &QLineEdit::textEdited, this, [this] { m_error->clear(); });
    connect(m_kind, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int) { updateKindUi(); });
    connect(m_allDay, &QCheckBox::toggled, this, [this](bool) { updateAllDayUi(); });
    connect(m_start, &QTimeEdit::timeChanged, this, [this](const QTime &time) {
        if (m_loading)
            return;
        if (!m_end->time().isValid() || m_end->time() <= time)
            m_end->setTime(time.addSecs(3600));
    });
    connect(m_remind, &QCheckBox::toggled, this, [this](bool) { updateReminderUi(); });
    connect(m_remindMinutes, QOverload<int>::of(&QSpinBox::valueChanged), this, [this](int) { updateReminderUi(); });
    connect(m_date, &QDateEdit::dateChanged, this, [this](const QDate &) { updateReminderUi(); });
    connect(m_start, &QTimeEdit::timeChanged, this, [this](const QTime &) { updateReminderUi(); });

    m_title->setFocus();
}

void EventDialog::applyStyle()
{
    const QString arrow = QDir::fromNativeSeparators(ensureChevronAsset());
    QString qss = QStringLiteral(R"QSS(
        QLineEdit, QComboBox, QDateEdit, QTimeEdit, QSpinBox, QPlainTextEdit {
            background: rgba(255, 255, 255, 232);
            border: 1px solid #D5DEEC;
            border-radius: 8px;
            padding: 7px 10px;
            color: #1B1F2A;
            selection-background-color: #2F7CF6;
            selection-color: #FFFFFF;
            font-size: 13px;
            min-height: 19px;
        }
        QLineEdit:focus, QComboBox:focus, QDateEdit:focus, QTimeEdit:focus, QSpinBox:focus, QPlainTextEdit:focus {
            border: 1px solid #2F7CF6;
            background: #FFFFFF;
        }
        QLineEdit:disabled, QDateEdit:disabled, QTimeEdit:disabled, QSpinBox:disabled, QPlainTextEdit:disabled {
            background: rgba(238, 243, 250, 190);
            color: #98A2B3;
        }
        QComboBox {
            padding-right: 28px;
        }
        QComboBox::drop-down, QDateEdit::drop-down {
            subcontrol-origin: padding;
            subcontrol-position: center right;
            width: 26px;
            border: none;
            background: transparent;
        }
        QComboBox::down-arrow, QDateEdit::down-arrow {
            image: url(%1);
            width: 10px;
            height: 6px;
        }
        QComboBox QAbstractItemView {
            background: #FFFFFF;
            border: 1px solid #D5DEEC;
            border-radius: 8px;
            padding: 4px;
            outline: 0;
            color: #1B1F2A;
            selection-background-color: #E8F0FE;
            selection-color: #1B1F2A;
        }
        QAbstractSpinBox::up-button, QAbstractSpinBox::down-button {
            width: 16px;
            border: none;
            background: transparent;
        }
        QPlainTextEdit {
            padding: 8px 10px;
        }
        QCheckBox {
            color: #1B1F2A;
            spacing: 7px;
            background: transparent;
        }
        QCalendarWidget QWidget {
            alternate-background-color: #F5F8FD;
            color: #1B1F2A;
        }
        QCalendarWidget QAbstractItemView:enabled {
            background: #FFFFFF;
            color: #1B1F2A;
            selection-background-color: #2F7CF6;
            selection-color: #FFFFFF;
            outline: 0;
        }
        QCalendarWidget QToolButton {
            background: transparent;
            color: #1B1F2A;
            border: none;
            border-radius: 6px;
            padding: 4px;
        }
    )QSS").arg(arrow);
    const bool dark = Theme::dark();
    if (dark) {
        qss.replace(QStringLiteral("#D5DEEC"), Theme::css(Theme::hairline()));
        qss.replace(QStringLiteral("#1B1F2A"), Theme::css(Theme::ink()));
        qss.replace(QStringLiteral("#98A2B3"), Theme::css(Theme::faint()));
        qss.replace(QStringLiteral("#F5F8FD"), Theme::css(Theme::cardAlt()));
        qss.replace(QStringLiteral("background: #FFFFFF;"), QStringLiteral("background: ") + Theme::css(Theme::card()) + QStringLiteral(";"));
        qss.replace(QStringLiteral("rgba(255, 255, 255, 232)"), QStringLiteral("rgba(255, 255, 255, 0.07)"));
        qss.replace(QStringLiteral("rgba(238, 243, 250, 190)"), QStringLiteral("rgba(255, 255, 255, 0.04)"));
        qss.replace(QStringLiteral("#E8F0FE"), Theme::css(Theme::accentSoft()));
        qss.replace(QStringLiteral("#2F7CF6"), Theme::css(Theme::accent()));
    } else {
        qss.replace(QStringLiteral("#2F7CF6"), Theme::css(Theme::accent()));
    }
    qss += QStringLiteral(
        "QLabel#eventFieldLabel { color: %1; background: transparent; }"
        "QLabel#eventHeading { color: %2; background: transparent; }"
        "QLabel#eventError { color: %3; background: transparent; }")
        .arg(Theme::css(Theme::muted()), Theme::css(Theme::ink()), Theme::css(Theme::danger()));
    setStyleSheet(qss);
    if (auto *card = static_cast<plannerui::GlassCard *>(m_card))
        card->setTint(dark ? QColor(0x26, 0x2C, 0x37, 248) : QColor(0xFA, 0xFC, 0xFF, 248));
}

void EventDialog::setEvent(const StudyEvent &e)
{
    m_loading = true;
    m_id = e.id;
    m_title->setText(e.title);
    const QString kind = kindKey(e.kind);
    const int kindIndex = m_kind->findData(kind);
    m_kind->setCurrentIndex(kindIndex >= 0 ? kindIndex : 3);
    m_subject->setText(e.subject);
    m_location->setText(e.location);
    m_date->setDate(e.date.isValid() ? e.date : QDate::currentDate());
    const bool allDay = !e.startTime.isValid();
    m_wasAllDay = allDay;
    m_allDay->setChecked(allDay);
    m_start->setTime(e.startTime.isValid() ? e.startTime : QTime(8, 0));
    m_end->setTime(e.endTime.isValid() ? e.endTime : (e.startTime.isValid() ? e.startTime.addSecs(3600) : QTime(9, 30)));
    m_notes->setPlainText(e.notes);
    m_done->setChecked(e.done);

    m_remind->setChecked(e.reminder.isValid());
    if (e.reminder.isValid()) {
        const QTime baseTime = e.startTime.isValid() ? e.startTime : QTime(9, 0);
        const qint64 mins = e.reminder.secsTo(QDateTime(e.date.isValid() ? e.date : QDate::currentDate(), baseTime)) / 60;
        m_remindMinutes->setValue(int(qBound<qint64>(qint64(0), mins, qint64(10080))));
    } else {
        m_remindMinutes->setValue(30);
    }

    m_error->clear();
    m_loading = false;
    updateKindUi();
    updateAllDayUi();
    updateReminderUi();
    m_title->selectAll();
}

StudyEvent EventDialog::event() const
{
    return collect();
}

StudyEvent EventDialog::collect() const
{
    StudyEvent e;
    e.id = m_id;
    e.title = m_title->text().trimmed();
    e.kind = kindKey(m_kind->currentData().toString());
    e.subject = m_subject->text().trimmed();
    e.location = m_location->text().trimmed();
    e.date = m_date->date();
    if (!m_allDay->isChecked()) {
        e.startTime = m_start->time();
        e.endTime = m_end->time();
    }
    e.notes = m_notes->toPlainText().trimmed();
    e.done = e.kind == QStringLiteral("task") && m_done->isChecked();
    if (m_remind->isChecked()) {
        const QTime base = e.startTime.isValid() ? e.startTime : QTime(9, 0);
        e.reminder = QDateTime(e.date, base).addSecs(-m_remindMinutes->value() * 60);
    }
    return e;
}

void EventDialog::setDefaultDate(const QDate &date)
{
    if (date.isValid())
        m_date->setDate(date);
    updateReminderUi();
}

void EventDialog::setDefaultKind(const QString &kind)
{
    const int index = m_kind->findData(kindKey(kind));
    if (index < 0)
        return;
    const bool wasLoading = m_loading;
    m_loading = true;
    m_kind->setCurrentIndex(index);
    const QString k = kindKey(kind);
    if (k == QStringLiteral("exam")) {
        m_allDay->setChecked(false);
        m_start->setTime(QTime(8, 0));
        m_end->setTime(QTime(9, 30));
    } else {
        m_allDay->setChecked(true);
        m_start->setTime(QTime(8, 0));
        m_end->setTime(QTime(9, 0));
    }
    m_loading = wasLoading;
    updateKindUi();
    updateAllDayUi();
    updateReminderUi();
}

void EventDialog::updateKindUi()
{
    const QString kind = kindKey(m_kind->currentData().toString());
    QString name = StudyStore::kindLabel(kind);
    m_heading->setText(m_id >= 0 ? QStringLiteral("Edit %1").arg(name.toLower()) : QStringLiteral("Add %1").arg(name.toLower()));
    setWindowTitle(m_heading->text());
    m_done->setVisible(kind == QStringLiteral("task"));
    if (kind != QStringLiteral("task"))
        m_done->setChecked(false);
    if (m_delete)
        m_delete->setVisible(m_id >= 0);
}

void EventDialog::updateAllDayUi()
{
    const bool allDay = m_allDay->isChecked();
    m_start->setEnabled(!allDay);
    m_end->setEnabled(!allDay);
    if (!allDay && m_end->time() <= m_start->time())
        m_end->setTime(m_start->time().addSecs(3600));
}

void EventDialog::updateReminderUi()
{
    const bool on = m_remind->isChecked();
    m_remindMinutes->setEnabled(on);
    if (!on) {
        m_remindLabel->clear();
        return;
    }
    const QDate date = m_date->date();
    const QTime base = m_allDay->isChecked() ? QTime(9, 0) : m_start->time();
    const QDateTime when(date, base);
    const QDateTime remind = when.addSecs(-m_remindMinutes->value() * 60);
    m_remindLabel->setText(QStringLiteral("· %1").arg(QLocale(QLocale::English).toString(remind, QStringLiteral("d MMM, HH:mm"))));
}

void EventDialog::showError(const QString &message)
{
    m_error->setText(message);
}

void EventDialog::onSave()
{
    const QString title = m_title->text().trimmed();
    if (title.isEmpty()) {
        showError(QStringLiteral("Give this entry a title."));
        m_title->setFocus();
        return;
    }
    if (!m_date->date().isValid()) {
        showError(QStringLiteral("Pick a valid date."));
        m_date->setFocus();
        return;
    }
    if (!m_allDay->isChecked() && m_end->time() <= m_start->time()) {
        showError(QStringLiteral("The end time must be after the start time."));
        m_end->setFocus();
        return;
    }
    if (m_notes->toPlainText().size() > 20000) {
        showError(QStringLiteral("Notes are too long. Keep them under 20,000 characters."));
        m_notes->setFocus();
        return;
    }
    m_error->clear();
    accept();
}

bool EventDialog::edit(QWidget *parent, StudyStore *store, StudyEvent *event, const QString &defaultKind,
                       const QDate &defaultDate)
{
    EventDialog dialog(parent);
    if (event && event->id >= 0) {
        dialog.setEvent(*event);
    } else {
        StudyEvent fresh;
        fresh.kind = kindKey(defaultKind);
        fresh.date = defaultDate.isValid() ? defaultDate : QDate::currentDate();
        dialog.setEvent(fresh);
        dialog.setDefaultKind(fresh.kind);
        dialog.setDefaultDate(fresh.date);
    }

    if (dialog.exec() != QDialog::Accepted)
        return false;

    if (dialog.deleteRequested()) {
        if (store && event && event->id >= 0) {
            if (!store->removeEvent(event->id)) {
                // It may have been removed already; only report a failure when
                // the entry is really still in the database.
                bool stillThere = false;
                for (const StudyEvent &e : store->events()) {
                    if (e.id == event->id) {
                        stillThere = true;
                        break;
                    }
                }
                if (stillThere) {
                    qWarning("EventDialog: could not delete event %d", event->id);
                    return false;
                }
            }
            event->id = -1;
        }
        return true;
    }

    StudyEvent result = dialog.event();
    if (!store) {
        if (event)
            *event = result;
        return true;
    }
    if (result.id >= 0) {
        if (!store->updateEvent(result))
            return false;
    } else {
        const int id = store->addEvent(result);
        if (id < 0)
            return false;
        result.id = id;
    }
    if (event)
        *event = result;
    return true;
}

void EventDialog::showEvent(QShowEvent *event)
{
    QDialog::showEvent(event);
    if (!m_centered) {
        m_centered = true;
        centerOnParent();
    }
}

void EventDialog::centerOnParent()
{
    QWidget *anchor = parentWidget();
    if (anchor)
        anchor = anchor->window();
    if (anchor && anchor->isVisible()) {
        const QPoint topLeft = anchor->geometry().center() - QPoint(width() / 2, height() / 2);
        move(topLeft);
    } else if (QScreen *screen = QGuiApplication::primaryScreen()) {
        const QRect available = screen->availableGeometry();
        move(available.center() - QPoint(width() / 2, height() / 2));
    }
}

void EventDialog::paintEvent(QPaintEvent *event)
{
    QDialog::paintEvent(event);
}

bool EventDialog::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == m_header || watched == m_heading) {
        if (event->type() == QEvent::MouseButtonPress) {
            auto *me = static_cast<QMouseEvent *>(event);
            if (me->button() == Qt::LeftButton) {
                m_dragging = true;
                m_dragOffset = me->globalPosition().toPoint() - frameGeometry().topLeft();
                return true;
            }
        } else if (event->type() == QEvent::MouseMove && m_dragging) {
            auto *me = static_cast<QMouseEvent *>(event);
            if (me->buttons() & Qt::LeftButton) {
                move(me->globalPosition().toPoint() - m_dragOffset);
                return true;
            }
        } else if (event->type() == QEvent::MouseButtonRelease) {
            m_dragging = false;
            return true;
        }
    }
    return QDialog::eventFilter(watched, event);
}
