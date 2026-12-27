// The "Buffy" sidebar: a chat that answers from the files in one folder.
#pragma once

#include "HelperEngine.h"

#include <QFrame>

class QLabel;
class QLayout;
class QLineEdit;
class QPushButton;
class QScrollArea;
class QToolButton;
class QVBoxLayout;
class QWidget;
class StudyStore;

class HelperPanel : public QFrame
{
    Q_OBJECT
public:
    explicit HelperPanel(QWidget *parent = nullptr);

    // Exam dates from the planner, used for study plans.
    void setStore(StudyStore *store);

    // Follow the folder of the open PDF (unless the user picked another folder).
    void setDocumentFolder(const QString &folder);
    // Switch to a folder now.
    void setFolder(const QString &folder);
    QString folder() const;
    HelperEngine *engine() const { return m_engine; }

    // Ask a question as if it was typed into the box.
    void ask(const QString &question);

signals:
    void sourceActivated(const QString &file, int page);
    void closeRequested();

private:
    void applyTheme();
    void chooseFolder();
    void showWelcome();
    void appendUser(const QString &text);
    void appendAssistant(const QString &question, const QVector<HelperHit> &hits);
    void appendNote(const QString &text);
    // A question about planning study time for the exams?
    bool looksLikePlanningQuestion(const QString &question) const;
    // Build a day-by-day study plan from the exams in the store.
    void answerPlan();
    // Add one bubble row to the feed (inserted above the trailing stretch).
    void addRow(QWidget *widget, Qt::Alignment align = Qt::Alignment());
    void addRowLayout(QLayout *layout);
    void scrollToBottom();
    void updateFolderLabels();
    void updateStatus();
    QLabel *makeBubble(const QString &objectName, QWidget *parent);

    HelperEngine *m_engine = nullptr;
    QLabel *m_folderName = nullptr;
    QLabel *m_folderPath = nullptr;
    QLabel *m_status = nullptr;
    QPushButton *m_changeButton = nullptr;
    QPushButton *m_followButton = nullptr;
    QPushButton *m_planButton = nullptr;
    StudyStore *m_store = nullptr;
    QScrollArea *m_scroll = nullptr;
    QWidget *m_feed = nullptr;
    QVBoxLayout *m_feedLayout = nullptr;
    QLineEdit *m_input = nullptr;
    QToolButton *m_send = nullptr;
    QString m_docFolder;
    QString m_welcomedFolder;
    bool m_manual = false;
};
