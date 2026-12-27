#include "HelperPanel.h"

#include "ShellWidgets.h"
#include "StudyPlanner.h"
#include "Theme.h"
#include "ui/Icons.h"

#include <QDate>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

namespace {

QString elidedMiddle(const QString &text, int maxChars)
{
    if (text.size() <= maxChars)
        return text;
    const int head = (maxChars - 1) / 2;
    const int tail = maxChars - 1 - head;
    return text.left(head).trimmed() + QStringLiteral("\u2026") + text.right(tail);
}

QString prettyPath(const QString &folder)
{
    QString path = QDir::cleanPath(folder);
    const QString home = QDir::homePath();
    if (path == home)
        return QStringLiteral("~");
    if (path.startsWith(home + QLatin1Char('/')))
        path = QStringLiteral("~") + path.mid(home.size());
    return path;
}

} // namespace

void HelperPanel::applyTheme()
{
    const bool dark = Theme::dark();
    const QString ink = Theme::css(Theme::ink());
    const QString muted = Theme::css(Theme::muted());
    const QString hairline = Theme::css(Theme::hairline());
    const QString faint = Theme::css(Theme::faint());
    const QString accent = Theme::css(Theme::accent());
    const QString accentSoft = Theme::css(Theme::accentSoft());
    const QString card = Theme::css(Theme::card());
    const QString softInk = dark ? QStringLiteral("#9CC4FF") : QStringLiteral("#1A5FD0");
    const QString softHover = dark ? QStringLiteral("#33425C") : QStringLiteral("#D6E4FD");
    const QString panelBg = dark ? QStringLiteral("#1F242E") : QStringLiteral("#F0F2F6");
    const QString sc = dark ? QStringLiteral("rgba(220,228,240,0.30)") : QStringLiteral("rgba(107,114,133,0.32)");
    QString qss = QStringLiteral(R"QSS(
HelperPanel#helperPanel { background: %PANELBG%; border-left: 1px solid %HAIRLINE%; }
QLabel#helperTitle, QLabel#helperFolderName { color: %INK%; background: transparent; }
QLabel#helperSub, QLabel#helperFolderPath, QLabel#helperStatus, QLabel#helperHint { color: %MUTED%; background: transparent; }
QFrame#helperFolderCard { background: %CARD%; border: 1px solid %HAIRLINE%; border-radius: 14px; }
QPushButton#helperLink { background: transparent; border: none; color: %ACCENT%; font-size: 11.5px; font-weight: 600; padding: 3px 7px; border-radius: 8px; }
QPushButton#helperLink:hover { background: %ACCENTSOFT%; }
QPushButton#helperLink:disabled { color: %FAINT%; }
QPushButton#helperPlan { background: %ACCENTSOFT%; color: %SOFTINK%; border: none; border-radius: 10px; padding: 4px 10px; font-size: 11px; font-weight: 600; }
QPushButton#helperPlan:hover { background: %SOFTHOVER%; }
QScrollArea#helperScroll { background: transparent; border: none; }
QScrollArea#helperScroll > QWidget > QWidget { background: transparent; }
QLabel#helperUserBubble { background: %ACCENT%; color: #FFFFFF; border-radius: 14px; padding: 9px 12px; font-size: 13px; }
QLabel#helperBotBubble { background: %CARD%; color: %INK%; border: 1px solid %HAIRLINE%; border-radius: 14px; padding: 10px 12px; font-size: 13px; }
QLabel#helperLead { background: %ACCENTSOFT%; color: %INK%; border: 1px solid %HAIRLINE%; border-radius: 14px; padding: 10px 12px; font-size: 13px; }
QLabel#helperExcerpt { background: %CARD%; color: %INK%; border: 1px solid %HAIRLINE%; border-radius: 12px; padding: 9px 11px; font-size: 12.5px; }
QPushButton#helperSource { background: %ACCENTSOFT%; color: %SOFTINK%; border: none; border-radius: 10px; padding: 4px 10px; font-size: 11px; font-weight: 600; text-align: left; }
QPushButton#helperSource:hover { background: %SOFTHOVER%; }
QLineEdit#helperInput { background: %CARD%; border: 1px solid %HAIRLINE%; border-radius: 19px; padding: 8px 14px; color: %INK%; font-size: 13px; }
QLineEdit#helperInput:focus { border: 1px solid %ACCENT%; }
QLineEdit#helperInput:disabled { color: %FAINT%; }
QToolButton#helperSend { background: %ACCENT%; color: #FFFFFF; border: 1px solid %ACCENT%; border-radius: 18px; padding: 8px 16px; font-size: 13px; font-weight: 600; }
QToolButton#helperSend:hover { background: %ACCENT%; border-color: %ACCENT%; }
QToolButton#helperSend:pressed { background: %ACCENT%; border-color: %ACCENT%; }
QToolButton#helperSend:disabled { background: %FAINT%; border-color: %FAINT%; }
QScrollBar:vertical { background: transparent; width: 8px; margin: 2px; }
QScrollBar::handle:vertical { background: %SCROLL%; border-radius: 3px; min-height: 28px; }
QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical { height: 0; }
QScrollBar::add-page:vertical, QScrollBar::sub-page:vertical { background: transparent; }
)QSS");
    qss.replace(QStringLiteral("%PANELBG%"), panelBg);
    qss.replace(QStringLiteral("%SOFTHOVER%"), softHover);
    qss.replace(QStringLiteral("%SOFTINK%"), softInk);
    qss.replace(QStringLiteral("%ACCENTSOFT%"), accentSoft);
    qss.replace(QStringLiteral("%ACCENT%"), accent);
    qss.replace(QStringLiteral("%SCROLL%"), sc);
    qss.replace(QStringLiteral("%CARD%"), card);
    qss.replace(QStringLiteral("%HAIRLINE%"), hairline);
    qss.replace(QStringLiteral("%FAINT%"), faint);
    qss.replace(QStringLiteral("%MUTED%"), muted);
    qss.replace(QStringLiteral("%INK%"), ink);
    setStyleSheet(qss);
}

HelperPanel::HelperPanel(QWidget *parent)
    : QFrame(parent)
{
    setObjectName(QStringLiteral("helperPanel"));
    setFixedWidth(360);
    setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Expanding);
    applyTheme();
    connect(Theme::notifier(), &ThemeNotifier::changed, this, [this] { applyTheme(); update(); });

    auto *rootLayout = new QVBoxLayout(this);
    rootLayout->setContentsMargins(0, 0, 0, 0);
    rootLayout->setSpacing(0);

    // ---- Header ------------------------------------------------------------
    auto *header = new QWidget(this);
    auto *headerLayout = new QHBoxLayout(header);
    headerLayout->setContentsMargins(18, 10, 100, 10);   // top row line + room for the window buttons
    headerLayout->setSpacing(8);
    auto *titleColumn = new QVBoxLayout;
    titleColumn->setContentsMargins(0, 0, 0, 0);
    titleColumn->setSpacing(1);
    auto *title = new QLabel(QStringLiteral("Buffy"), header);
    title->setObjectName(QStringLiteral("helperTitle"));
    title->setFont(Theme::font(18, QFont::DemiBold));
    auto *subtitle = new QLabel(QStringLiteral("Answers from your files"), header);
    subtitle->setObjectName(QStringLiteral("helperSub"));
    subtitle->setFont(Theme::font(11));
    auto *titleRow = new QHBoxLayout;
    titleRow->setContentsMargins(0, 0, 0, 0);
    titleRow->setSpacing(8);
    titleRow->addWidget(title);
    titleRow->addStretch(1);
    m_planButton = new QPushButton(QStringLiteral("Study plan"), header);
    m_planButton->setObjectName(QStringLiteral("helperPlan"));
    m_planButton->setCursor(Qt::PointingHandCursor);
    m_planButton->setToolTip(QStringLiteral("Make a day-by-day study plan from your exam dates"));
    connect(m_planButton, &QPushButton::clicked, this, [this] {
        ask(QStringLiteral("Plan my study for the exams"));
    });
    titleRow->addWidget(m_planButton);
    titleColumn->addLayout(titleRow);
    titleColumn->addWidget(subtitle);
    headerLayout->addLayout(titleColumn, 1);
    auto *closeButton = new GlassButton(Icon::Close, QString(), header);
    closeButton->setObjectName(QStringLiteral("helperCloseButton"));
    closeButton->setToolTip(QStringLiteral("Hide the study helper (F10)"));
    connect(closeButton, &QAbstractButton::clicked, this, &HelperPanel::closeRequested);
    headerLayout->addWidget(closeButton, 0, Qt::AlignTop);
    rootLayout->addWidget(header);

    // ---- Folder card -------------------------------------------------------
    auto *folderWrap = new QWidget(this);
    auto *folderWrapLayout = new QVBoxLayout(folderWrap);
    folderWrapLayout->setContentsMargins(14, 0, 14, 8);
    folderWrapLayout->setSpacing(0);
    auto *folderCard = new QFrame(folderWrap);
    folderCard->setObjectName(QStringLiteral("helperFolderCard"));
    auto *folderLayout = new QVBoxLayout(folderCard);
    folderLayout->setContentsMargins(12, 10, 10, 10);
    folderLayout->setSpacing(5);
    auto *folderRow = new QHBoxLayout;
    folderRow->setSpacing(8);
    auto *folderIcon = new QLabel(folderCard);
    folderIcon->setPixmap(makeIcon(Icon::Folder, Theme::accent()).pixmap(18, 18));
    folderIcon->setFixedSize(20, 20);
    folderRow->addWidget(folderIcon, 0, Qt::AlignTop);
    auto *nameColumn = new QVBoxLayout;
    nameColumn->setSpacing(1);
    m_folderName = new QLabel(QStringLiteral("No folder"), folderCard);
    m_folderName->setObjectName(QStringLiteral("helperFolderName"));
    m_folderName->setFont(Theme::font(13, QFont::DemiBold));
    m_folderPath = new QLabel(folderCard);
    m_folderPath->setObjectName(QStringLiteral("helperFolderPath"));
    m_folderPath->setFont(Theme::font(10.5));
    m_folderPath->setToolTip(QStringLiteral("The folder the helper reads"));
    nameColumn->addWidget(m_folderName);
    nameColumn->addWidget(m_folderPath);
    folderRow->addLayout(nameColumn, 1);
    auto *buttonColumn = new QVBoxLayout;
    buttonColumn->setSpacing(0);
    m_changeButton = new QPushButton(QStringLiteral("Change\u2026"), folderCard);
    m_changeButton->setObjectName(QStringLiteral("helperLink"));
    m_changeButton->setCursor(Qt::PointingHandCursor);
    m_changeButton->setToolTip(QStringLiteral("Choose the folder with your study materials"));
    connect(m_changeButton, &QPushButton::clicked, this, &HelperPanel::chooseFolder);
    buttonColumn->addWidget(m_changeButton, 0, Qt::AlignRight);
    m_followButton = new QPushButton(QStringLiteral("Use PDF folder"), folderCard);
    m_followButton->setObjectName(QStringLiteral("helperLink"));
    m_followButton->setCursor(Qt::PointingHandCursor);
    m_followButton->setToolTip(QStringLiteral("Read the folder of the PDF that is open"));
    connect(m_followButton, &QPushButton::clicked, this, [this] {
        m_manual = false;
        if (!m_docFolder.isEmpty())
            setFolder(m_docFolder);
    });
    buttonColumn->addWidget(m_followButton, 0, Qt::AlignRight);
    folderRow->addLayout(buttonColumn);
    folderLayout->addLayout(folderRow);
    m_status = new QLabel(folderCard);
    m_status->setObjectName(QStringLiteral("helperStatus"));
    m_status->setFont(Theme::font(11));
    m_status->setText(QStringLiteral("No folder yet"));
    folderLayout->addWidget(m_status);
    folderWrapLayout->addWidget(folderCard);
    rootLayout->addWidget(folderWrap);

    // ---- Chat feed ---------------------------------------------------------
    m_scroll = new QScrollArea(this);
    m_scroll->setObjectName(QStringLiteral("helperScroll"));
    m_scroll->setFrameShape(QFrame::NoFrame);
    m_scroll->setWidgetResizable(true);
    m_scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_scroll->viewport()->setAutoFillBackground(false);
    m_feed = new QWidget(m_scroll);
    m_feed->setObjectName(QStringLiteral("helperFeed"));
    m_feedLayout = new QVBoxLayout(m_feed);
    m_feedLayout->setContentsMargins(14, 4, 14, 10);
    m_feedLayout->setSpacing(8);
    m_feedLayout->addStretch(1);
    m_scroll->setWidget(m_feed);
    rootLayout->addWidget(m_scroll, 1);

    // ---- Question box ------------------------------------------------------
    auto *inputRow = new QWidget(this);
    auto *inputLayout = new QHBoxLayout(inputRow);
    inputLayout->setContentsMargins(14, 8, 14, 14);
    inputLayout->setSpacing(6);
    m_input = new QLineEdit(inputRow);
    m_input->setObjectName(QStringLiteral("helperInput"));
    m_input->setPlaceholderText(QStringLiteral("Ask about the materials in this folder\u2026"));
    m_input->setClearButtonEnabled(true);
    m_input->setMinimumHeight(38);
    connect(m_input, &QLineEdit::returnPressed, this, [this] {
        const QString text = m_input->text().trimmed();
        if (!text.isEmpty()) {
            m_input->clear();
            ask(text);
        }
    });
    inputLayout->addWidget(m_input, 1);
    m_send = new QToolButton(inputRow);
    m_send->setObjectName(QStringLiteral("helperSend"));
    m_send->setText(QStringLiteral("Ask"));
    m_send->setCursor(Qt::PointingHandCursor);
    m_send->setToolTip(QStringLiteral("Ask the study helper"));
    connect(m_send, &QToolButton::clicked, this, [this] {
        const QString text = m_input->text().trimmed();
        if (!text.isEmpty()) {
            m_input->clear();
            ask(text);
        }
    });
    inputLayout->addWidget(m_send);
    rootLayout->addWidget(inputRow);

    // ---- Engine ------------------------------------------------------------
    m_engine = new HelperEngine(this);
    connect(m_engine, &HelperEngine::indexingStarted, this, [this](const QString &) {
        updateFolderLabels();
        updateStatus();
    });
    connect(m_engine, &HelperEngine::indexingProgress, this, [this](int done, int total) {
        m_status->setText(QStringLiteral("Reading the folder\u2026 %1 / %2 files").arg(done).arg(total));
    });
    connect(m_engine, &HelperEngine::indexingFinished, this, [this](bool ok, const QString &message) {
        updateFolderLabels();
        updateStatus();
        if (ok) {
            if (m_welcomedFolder != m_engine->folder())
                showWelcome();
        } else {
            appendNote(message);
        }
    });

    updateFolderLabels();
}

QLabel *HelperPanel::makeBubble(const QString &objectName, QWidget *parent)
{
    auto *label = new QLabel(parent);
    label->setObjectName(objectName);
    label->setWordWrap(true);
    label->setTextFormat(Qt::RichText);
    label->setTextInteractionFlags(Qt::TextSelectableByMouse);
    const bool small = objectName == QLatin1String("helperExcerpt")
            || objectName == QLatin1String("helperHint");
    label->setFont(Theme::font(small ? 12.5 : 13));
    // A wrapped bubble must never push the chat wider than the panel.
    label->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    return label;
}

void HelperPanel::addRow(QWidget *widget, Qt::Alignment align)
{
    if (!m_feedLayout || !widget)
        return;
    m_feedLayout->insertWidget(m_feedLayout->count() - 1, widget, 0, align);
    scrollToBottom();
}

void HelperPanel::addRowLayout(QLayout *layout)
{
    if (!m_feedLayout || !layout)
        return;
    m_feedLayout->insertLayout(m_feedLayout->count() - 1, layout);
    scrollToBottom();
}

void HelperPanel::scrollToBottom()
{
    QTimer::singleShot(0, this, [this] {
        if (m_scroll && m_scroll->verticalScrollBar())
            m_scroll->verticalScrollBar()->setValue(m_scroll->verticalScrollBar()->maximum());
    });
}

void HelperPanel::appendUser(const QString &text)
{
    // A row with a leading stretch keeps the bubble on the right and lets the
    // layout give it the full height of wrapped lines.
    auto *row = new QWidget(m_feed);
    auto *layout = new QHBoxLayout(row);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    layout->addStretch(1);
    auto *bubble = new QLabel(text, row);
    bubble->setObjectName(QStringLiteral("helperUserBubble"));
    bubble->setWordWrap(true);
    bubble->setTextFormat(Qt::PlainText);
    bubble->setTextInteractionFlags(Qt::TextSelectableByMouse);
    bubble->setFont(Theme::font(13));
    bubble->setMaximumWidth(270);
    bubble->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Preferred);
    layout->addWidget(bubble);
    addRow(row);
}

void HelperPanel::appendNote(const QString &text)
{
    auto *bubble = makeBubble(QStringLiteral("helperBotBubble"), m_feed);
    bubble->setTextFormat(Qt::PlainText);
    bubble->setText(text);
    addRow(bubble);
}

void HelperPanel::showWelcome()
{
    m_welcomedFolder = m_engine->folder();
    auto *bubble = makeBubble(QStringLiteral("helperBotBubble"), m_feed);
    bubble->setText(QStringLiteral(
            "Hi, I am Buffy, your study helper. I read the files in this folder and answer with the "
            "passages that fit your question.<br><br>"
            "Click a source under an answer to open it at that page. Press <b>Study plan</b> "
            "and I will build a day-by-day plan from your exam dates."));
    addRow(bubble);
    if (m_engine->isReady()) {
        auto *hint = new QLabel(m_engine->summary(), m_feed);
        hint->setObjectName(QStringLiteral("helperHint"));
        hint->setFont(Theme::font(11.5));
        hint->setWordWrap(true);
        hint->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
        addRow(hint);
    }
}

void HelperPanel::appendAssistant(const QString &question, const QVector<HelperHit> &hits)
{
    if (hits.isEmpty()) {
        auto *bubble = makeBubble(QStringLiteral("helperBotBubble"), m_feed);
        bubble->setText(QStringLiteral("I found nothing about \u201C%1\u201D in the files in this folder (%2). "
                                       "Try other words, or open a PDF from the folder you mean.")
                                .arg(question.toHtmlEscaped(), prettyPath(m_engine->folder()).toHtmlEscaped()));
        addRow(bubble);
        return;
    }

    const QString lead = m_engine->leadAnswer(question, hits);
    if (!lead.isEmpty()) {
        auto *label = makeBubble(QStringLiteral("helperLead"), m_feed);
        label->setText(QStringLiteral("<b>Short answer</b><br>%1").arg(HelperEngine::highlightHtml(lead, question)));
        addRow(label);
    }

    auto *hint = new QLabel(hits.size() == 1 ? QStringLiteral("Best match in your materials:")
                                             : QStringLiteral("Best matches in your materials:"),
                            m_feed);
    hint->setObjectName(QStringLiteral("helperHint"));
    hint->setFont(Theme::font(11.5));
    addRow(hint);

    for (const HelperHit &hit : hits) {
        if (hit.chunk < 0 || hit.chunk >= m_engine->chunkCount())
            continue;
        const HelperChunk &chunk = m_engine->chunkAt(hit.chunk);
        auto *excerpt = makeBubble(QStringLiteral("helperExcerpt"), m_feed);
        excerpt->setText(HelperEngine::excerptHtml(chunk.text, question, 440));
        addRow(excerpt);

        auto *chipRow = new QHBoxLayout;
        chipRow->setContentsMargins(0, 0, 0, 0);
        chipRow->setSpacing(0);
        QString chipText = elidedMiddle(chunk.displayName, 28);
        if (chunk.page >= 1)
            chipText += QStringLiteral(" \u00B7 p. %1").arg(chunk.page);
        auto *chip = new QPushButton(chipText, m_feed);
        chip->setObjectName(QStringLiteral("helperSource"));
        chip->setCursor(Qt::PointingHandCursor);
        chip->setToolTip(chunk.relative + (chunk.page >= 1 ? QStringLiteral(" \u2014 page %1").arg(chunk.page) : QString()));
        chip->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
        const QString file = chunk.file;
        const int page = chunk.page;
        connect(chip, &QPushButton::clicked, this, [this, file, page] { emit sourceActivated(file, page); });
        chipRow->addWidget(chip, 0, Qt::AlignLeft);
        chipRow->addStretch(1);
        addRowLayout(chipRow);
    }
}

void HelperPanel::setFolder(const QString &folder)
{
    if (folder.trimmed().isEmpty())
        return;
    m_welcomedFolder.clear();
    m_engine->setFolder(folder);
    updateFolderLabels();
}

void HelperPanel::setDocumentFolder(const QString &folder)
{
    m_docFolder = QDir::cleanPath(folder.trimmed());
    if (!m_manual && !m_docFolder.isEmpty() && m_docFolder != m_engine->folder())
        setFolder(m_docFolder);
    updateFolderLabels();
}

QString HelperPanel::folder() const
{
    return m_engine ? m_engine->folder() : QString();
}

void HelperPanel::chooseFolder()
{
    const QString start = m_engine->folder().isEmpty() ? m_docFolder : m_engine->folder();
    const QString picked = QFileDialog::getExistingDirectory(this, QStringLiteral("Folder with your study materials"),
                                                              start);
    if (picked.isEmpty())
        return;
    m_manual = true;
    setFolder(picked);
}

void HelperPanel::ask(const QString &rawQuestion)
{
    const QString question = rawQuestion.trimmed();
    if (question.isEmpty())
        return;
    appendUser(question);
    if (looksLikePlanningQuestion(question)) {
        answerPlan();
        return;
    }
    if (!m_engine->isReady()) {
        if (m_engine->isIndexing())
            appendNote(QStringLiteral("I am still reading the files in this folder. Ask again in a moment."));
        else if (!m_engine->lastError().isEmpty())
            appendNote(m_engine->lastError());
        else
            appendNote(QStringLiteral("There is no folder with readable materials yet. Open a PDF or press "
                                      "Change\u2026 to pick a folder."));
        return;
    }
    appendAssistant(question, m_engine->ask(question, 4));
}

void HelperPanel::setStore(StudyStore *store)
{
    m_store = store;
}

bool HelperPanel::looksLikePlanningQuestion(const QString &raw) const
{
    const QString q = raw.toLower().simplified();
    if (q.isEmpty())
        return false;
    static const QStringList phrases = {
        // English
        QStringLiteral("study plan"), QStringLiteral("learning plan"), QStringLiteral("revision plan"),
        QStringLiteral("exam plan"), QStringLiteral("plan my study"), QStringLiteral("plan my exam"),
        QStringLiteral("plan my exams"), QStringLiteral("plan for my exam"), QStringLiteral("plan for the exam"),
        QStringLiteral("plan for my exams"), QStringLiteral("plan my learning"), QStringLiteral("make a plan"),
        QStringLiteral("make me a plan"), QStringLiteral("create a plan"), QStringLiteral("study schedule"),
        QStringLiteral("revision schedule"), QStringLiteral("exam schedule"),
        QStringLiteral("how much do i need to study"), QStringLiteral("how much do i need to learn"),
        QStringLiteral("how much should i study"), QStringLiteral("how many hours"), QStringLiteral("how much time"),
        QStringLiteral("how long should i study"), QStringLiteral("how should i study"),
        QStringLiteral("what do i need to study"), QStringLiteral("what should i study"),
        QStringLiteral("what do i need to learn"), QStringLiteral("what should i learn"),
        QStringLiteral("when should i study"), QStringLiteral("when should i start studying"),
        QStringLiteral("when should i start learning"), QStringLiteral("help me plan"),
        // German
        QStringLiteral("lernplan"), QStringLiteral("studienplan"), QStringLiteral("zeitplan"),
        QStringLiteral("plan zum lernen"), QStringLiteral("plane mein"), QStringLiteral("plane meine"),
        QStringLiteral("plan f\u00FCr die pr\u00FCfung"), QStringLiteral("plan f\u00FCr die klausur"),
        QStringLiteral("plan f\u00FCr meine"), QStringLiteral("wann soll ich lernen"),
        QStringLiteral("wann muss ich lernen"), QStringLiteral("wann mit dem lernen"),
        QStringLiteral("wie viel muss ich lernen"), QStringLiteral("wie viel soll ich lernen"),
        QStringLiteral("wie viel muss ich studieren"), QStringLiteral("wie viel zeit"),
        QStringLiteral("wie viele stunden"), QStringLiteral("was muss ich lernen"),
        QStringLiteral("was soll ich lernen"), QStringLiteral("was muss ich wiederholen"),
        QStringLiteral("was soll ich wiederholen"), QStringLiteral("wie sollte ich lernen"),
        QStringLiteral("hilf mir beim planen"), QStringLiteral("lernen f\u00FCr die pr\u00FCfung"),
        QStringLiteral("lernen f\u00FCr die klausur"), QStringLiteral("pr\u00FCfung planen"),
        QStringLiteral("klausur planen"),
    };
    for (const QString &phrase : phrases) {
        if (q.contains(phrase))
            return true;
    }
    // "Plan" or "schedule" together with a study word.
    if (q.contains(QStringLiteral("plan")) || q.contains(QStringLiteral("schedule"))) {
        static const QStringList studyWords = {
            QStringLiteral("lern"), QStringLiteral("stud"), QStringLiteral("exam"),
            QStringLiteral("pr\u00FCf"), QStringLiteral("pruf"), QStringLiteral("klausur"),
            QStringLiteral("test"), QStringLiteral("vorlesung"), QStringLiteral("\u00FCbung"),
        };
        for (const QString &word : studyWords) {
            if (q.contains(word))
                return true;
        }
    }
    return false;
}

void HelperPanel::answerPlan()
{
    if (!m_store) {
        appendNote(QStringLiteral("I cannot see your planner yet. Restart Study and ask me again."));
        return;
    }
    const QDate today = QDate::currentDate();
    const StudyPlan plan = StudyPlanner::build(m_engine, m_store->events(), today);
    if (!plan.hasExams()) {
        appendNote(QStringLiteral("No exams are planned yet. Add your exams with their dates in the Planner "
                                  "(or press \u201CAdd exam\u201D on Home), then ask me again and I will make a "
                                  "day-by-day study plan."));
        return;
    }

    auto *intro = makeBubble(QStringLiteral("helperLead"), m_feed);
    QString introHtml = QStringLiteral("<b>Study plan from %1</b><br>%2 exam%3 coming up \u00B7 about %4 in total.<br>"
                                       "<span style=\"color:#667085\">Guideline: at most %5 per exam on a day and "
                                       "%6 in total per day. The day before an exam is for review.</span>")
                                 .arg(StudyPlanner::prettyDate(today).toHtmlEscaped())
                                 .arg(plan.exams.size())
                                 .arg(plan.exams.size() == 1 ? QString() : QStringLiteral("s"))
                                 .arg(StudyPlanner::hoursText(plan.totalHours))
                                 .arg(StudyPlanner::hoursText(StudyPlanner::kMaxHoursPerExamPerDay))
                                 .arg(StudyPlanner::hoursText(StudyPlanner::kMaxHoursPerDay));
    if (!m_engine->isReady() || m_engine->chunkCount() == 0) {
        introHtml += QStringLiteral("<br><span style=\"color:#667085\">Open the PDFs or pick the materials "
                                    "folder and I will add the pages to read.</span>");
    }
    intro->setText(introHtml);
    addRow(intro);

    for (const StudyPlanExam &exam : plan.exams) {
        auto *bubble = makeBubble(QStringLiteral("helperBotBubble"), m_feed);
        bubble->setText(StudyPlanner::examHtml(exam, today));
        addRow(bubble);
    }

    auto *hint = new QLabel(QStringLiteral("Guidelines from your exam dates. Change a date in the Planner and ask again."),
                            m_feed);
    hint->setObjectName(QStringLiteral("helperHint"));
    hint->setFont(Theme::font(11.5));
    hint->setWordWrap(true);
    hint->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    addRow(hint);
}

void HelperPanel::updateFolderLabels()
{
    const QString folder = m_engine ? m_engine->folder() : QString();
    if (folder.isEmpty()) {
        m_folderName->setText(QStringLiteral("No folder yet"));
        m_folderPath->setText(QStringLiteral("Open a PDF or press Change\u2026"));
        m_folderPath->setToolTip(QString());
    } else {
        const QFileInfo info(folder);
        m_folderName->setText(info.fileName().isEmpty() ? folder : info.fileName());
        const QString pretty = prettyPath(folder);
        m_folderPath->setText(elidedMiddle(pretty, 40));
        m_folderPath->setToolTip(pretty);
    }
    if (m_followButton) {
        const bool offerFollow = m_manual && !m_docFolder.isEmpty() && m_docFolder != folder;
        m_followButton->setVisible(offerFollow);
    }
}

void HelperPanel::updateStatus()
{
    if (!m_engine) {
        m_status->setText(QStringLiteral("Not ready"));
        return;
    }
    if (m_engine->isIndexing()) {
        m_status->setText(QStringLiteral("Reading the folder\u2026"));
    } else if (m_engine->isReady()) {
        m_status->setText(m_engine->summary());
    } else if (!m_engine->lastError().isEmpty()) {
        m_status->setText(m_engine->lastError());
    } else {
        m_status->setText(QStringLiteral("Ready"));
    }
}
