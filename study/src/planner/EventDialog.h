// Add/edit dialog for an exam, deadline, task or event.
#ifndef CUTEFISH_STUDY_EVENT_DIALOG_H
#define CUTEFISH_STUDY_EVENT_DIALOG_H

#include <QDialog>
#include <QPoint>

#include "StudyStore.h"

class QCheckBox;
class QComboBox;
class QDateEdit;
class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QSpinBox;
class QTimeEdit;

namespace plannerui {
class SoftButton;
}

class EventDialog : public QDialog
{
    Q_OBJECT
public:
    explicit EventDialog(QWidget *parent = nullptr);

    void setEvent(const StudyEvent &event);
    StudyEvent event() const;

    void setDefaultDate(const QDate &date);
    void setDefaultKind(const QString &kind);

    // True after the user chose Delete and confirmed it. edit() then removes the
    // stored row and clears the event id.
    bool deleteRequested() const { return m_deleteRequested; }

    // Opens the dialog and stores the result. Pass an event with id < 0 to add.
    static bool edit(QWidget *parent, StudyStore *store, StudyEvent *event,
                     const QString &defaultKind = QStringLiteral("exam"),
                     const QDate &defaultDate = QDate::currentDate());

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;
    void showEvent(QShowEvent *event) override;
    void paintEvent(QPaintEvent *event) override;

private:
    void buildUi();
    void applyStyle();
    void updateKindUi();
    void updateAllDayUi();
    void updateReminderUi();
    void showError(const QString &message);
    void onSave();
    void centerOnParent();
    StudyEvent collect() const;

    int m_id = -1;
    bool m_loading = false;
    bool m_wasAllDay = false;
    bool m_centered = false;
    QPoint m_dragOffset;
    bool m_dragging = false;
    bool m_deleteRequested = false;

    QWidget *m_card = nullptr;
    QWidget *m_header = nullptr;
    QLabel *m_heading = nullptr;
    QLineEdit *m_title = nullptr;
    QComboBox *m_kind = nullptr;
    QLineEdit *m_subject = nullptr;
    QDateEdit *m_date = nullptr;
    QLineEdit *m_location = nullptr;
    QCheckBox *m_allDay = nullptr;
    QTimeEdit *m_start = nullptr;
    QTimeEdit *m_end = nullptr;
    QCheckBox *m_remind = nullptr;
    QSpinBox *m_remindMinutes = nullptr;
    QLabel *m_remindLabel = nullptr;
    QCheckBox *m_done = nullptr;
    QPlainTextEdit *m_notes = nullptr;
    QLabel *m_error = nullptr;
    plannerui::SoftButton *m_delete = nullptr;
    plannerui::SoftButton *m_cancel = nullptr;
    plannerui::SoftButton *m_save = nullptr;
};

#endif
