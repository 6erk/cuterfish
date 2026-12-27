# Cutefish Study — module interfaces

Cutefish Study is one native Qt 6 Widgets app in C++20. No Electron, no WebEngine,
no QML runtime. It targets a Surface Laptop 2 (low RAM, dual core) on Cutefish 1.0
Wayland (CachyOS/Arch). The look is Cutefish 1.0: light cool surfaces, blue accent,
rounded glass cards, 8/10/12/14 px radii, Inter font, calm spacing.

Global palette (see `src/ui/Theme.h` in the main app):

- ink `#1B1F2A`, muted `#667085`, faint `#98A2B3`
- accent `#2F7CF6`, accent hover `#2569D9`, accent soft `#E8F0FE`
- window `#EEF3FA`, card `#FFFFFF` (88% opaque in real use), sidebar `#E6EDF7`
- hairline `#D5DEEC`, success `#2E9E6B`, warning `#E49A21`, danger `#D9534F`
- fonts: Inter (fallback Noto Sans, DejaVu Sans), base 13 px, headings 20/28 px

Every module is a `QWidget` embedded in the main window. Do not create a
`QMainWindow`, do not call `show()` on a top-level window from a module, do not
install a global application stylesheet. Use Qt object names / local styles
sparingly and prefer painting for bespoke controls. All modules must compile with
Qt 6.12 on Arch (`Qt6::Widgets`, plus the libraries listed per module), and with
`-Wall -Wextra` cleanly.

Build/test environment: see `.toolchain/arch/README-BUILD.md` in the workspace root.
The workspace is not visible inside the chroot; copy your module and test files to
`.toolchain/arch/root/work/<name>/`, build there with CMake/Ninja, and copy
screenshots back to the workspace. Use `QT_QPA_PLATFORM=offscreen` for GUI tests.

## Notes module (`src/notes/`, owner: notes agent)

Public header `src/notes/NotesWidget.h`:

```cpp
class NotesWidget : public QWidget {
    Q_OBJECT
public:
    explicit NotesWidget(QWidget *parent = nullptr);

    void setVaultPath(const QString &path);  // create dirs; seed welcome note when empty
    QString vaultPath() const;
    QString currentNoteTitle() const;
    bool maybeSave();                        // flush pending edits, return false only on failure

    void setTreeVisible(bool visible);       // the note list/tree column
    bool isTreeVisible() const;

public slots:
    void newNote();
    void openNoteByTitle(const QString &title); // for home page links
    void focusSearch();

signals:
    void titleChanged(const QString &title);
    void statusMessage(const QString &message);
};
```

Requirements:

- Local Markdown vault on disk (`*.md`, folders allowed), autosave, search, recent
  notes, folders, rename/delete via context menu, backlinks at the bottom of the
  preview/panel. Obsidian-like but built in: no plugin system.
- Markdown editor with a compact glass toolbar: bold, italic, headings, lists,
  checkbox, quote, inline math, display math, and a "Math" palette with fractions,
  powers, roots, integrals, sums, limits, derivatives, matrices, cases and Greek.
  Keyboard shortcuts: Ctrl+B, Ctrl+I, Ctrl+E (inline math), Ctrl+Shift+E (display
  math), Ctrl+S, Ctrl+N, Ctrl+K, Ctrl+P quick open.
- Live preview next to the editor when width allows, with a source/preview toggle
  when narrow. Use `QTextDocument::setMarkdown` for text and insert rendered math
  images into it. `[[Note title]]` links must open the note on click.
- LaTeX via Tectonic (`tectonic -X compile`, package `tectonic`), cached under
  `~/.cache/cutefish-study/latex/<sha256>.png`; render each formula as a cropped
  standalone PDF and rasterize with Poppler Qt6 (or `pdftoppm`) at about 200 dpi.
  Never block the UI while Tectonic runs; compile one formula at a time in a queue
  and refresh the preview when it finishes. Inline `$...$` and display `$$...$$`.
  Show a clear placeholder while a formula is compiling and a small error marker
  for invalid LaTeX. Tectonic must be found on PATH.
- Export current note to a real PDF through Tectonic (Markdown -> simple LaTeX
  document with amsmath, geometry, hyperref, longtable if needed; keep math as
  LaTeX). Also offer Export LaTeX (`.tex`). Use a save dialog.
- Seed one genuinely useful welcome note when the vault is empty: how to write
  math, shortcuts, and a worked example. No lorem ipsum.
- The module must be self-contained; expose no other required public API.

## PDF module (`src/pdf/`, owner: PDF agent)

Public header `src/pdf/PdfEditorWidget.h`:

```cpp
class PdfEditorWidget : public QWidget {
    Q_OBJECT
public:
    explicit PdfEditorWidget(QWidget *parent = nullptr);
    ~PdfEditorWidget() override;

    bool openPdf(const QString &path);
    bool save();                    // overwrite current file (keep .bak once) or export
    bool saveAs(const QString &path);
    QString filePath() const;
    QString displayName() const;
    bool hasDocument() const;

    void setThumbnailSidebarVisible(bool visible);
    bool isThumbnailSidebarVisible() const;
    void addToolbarWidget(QWidget *widget);   // e.g. the ShellToggles pills
    bool maybeSaveAnnotations();    // flush sidecar JSON; return false only on failure

signals:
    void documentTitleChanged(const QString &title);
    void statusMessage(const QString &message);
};
```

Requirements:

- Native PDF annotator/organizer, not a text-layout editor. Libraries: Poppler Qt6
  (`poppler-qt6`) for rendering, text boxes (`page->textList()`), search and page
  sizes; Cairo PDF surface for transparent annotation overlay/underlay PDFs;
  `qpdf` CLI for page assembly, rotation flatten, overlay/underlay. No Python.
- Viewer canvas with smooth zoom, fit width, thumbnails sidebar, page navigation,
  search, rotate, delete, move up/down, extract selected pages, insert/merge another
  PDF, undo/redo. Keep a per-document sidecar JSON next to the PDF
  (`<file>.cfstudy.json`) for editable annotations/page order/rotation; allow
  reopening. Save overwrites the PDF through qpdf (make a `.bak` of the original on
  the first save) and a complete annotated copy is also available with Save As.
- Annotation tools: highlight (dragged over text uses Poppler text-box word quads,
  merged per line; free rectangle if no text), underline, strikeout, sticky note,
  text box, freehand ink, rectangle, ellipse, signature (draw in a dialog, place on
  page), image stamp optional. Color palette and stroke width. Select tool moves
  annotations, Delete removes, undo/redo. Highlighter MUST be rendered as an
  **underlay** below the original page content so text stays crisp and readable
  (qpdf `--underlay`), never as an opaque cover. Other annotations are overlays.
- Form filling is done with the text-box tool (overlay text placed on form lines),
  including signing. Make this clear in the UI with a small hint when a PDF has
  form fields or just label the tool "Text box / fill".
- Remember rotation: implement rotate clockwise on the logical page, transform
  annotation coordinates with it, render with Poppler rotation, export with qpdf
  `--rotate` + `--flatten-rotation` so overlays line up. Test a rotated page.
- Toolbar must be compact and work at ~700 px width: two slim rows max, tool buttons
  with short labels/tooltips, grouped with separators. Use QToolButton with
  objectName `pdfTool` / property `active`; main app styles it.
- Styled empty state (drop/open hint) matching Cutefish. `openPdf` returns false
  for invalid files without crashing.
- Self-test with generated sample PDFs (text, math formulas, two pages) under
  `study/tests/pdf/`; verify highlight underlay leaves text extractable with
  `pdftotext`, qpdf output is valid (`qpdf --check`), page ops work, and save an
  offscreen screenshot.

## Calculator module (`src/casio/`, owner: calculator agent)

Public header `src/casio/CasioCalculator.h`:

```cpp
class CasioCalculator : public QWidget {
    Q_OBJECT
public:
    explicit CasioCalculator(QWidget *parent = nullptr);
    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;
    void resetToHome();              // HOME app list, clear transient state
};
```

Requirements:

- Functional, ROM-free replica of the **Casio fx-991DE CW (ClassWiz CW)** with the
  real keypad layout, key legends (primary, SHIFT/ALT-style secondary, ALPHA labels),
  LCD-style display with status icons and a HOME app grid. German device labels and
  menus (UI text on keys/display in German), because the real exam device is German.
  Do not bundle Casio ROMs, logos or copyrighted artwork; paint a clean device-like
  body. It should look like a real ClassWiz, sitting in a Cutefish glass sidebar.
- Full keypad and mode set: Berechnung, Statistik, Verteilung, Tabellenk. (spreadsheet),
  Wertetab. (f(x)/g(x) table), Gleichung (simultaneous 2-4 unknowns, polynomial
  degree 2-4, Allgemeine Lösung/Newton), Ungleichung (degree 2-4), Komplex, Basis-N,
  Matrix (up to 4x4), Vektor (3D), Verhältnis, Mathebox. Implement SETTINGS
  (Winkeleinheit Grad/Bogen/Gon, Zahlenformat Fix/Sci/Norm, Eingabe/Ausgabe,
  Bruchergebnis, Komplexe Ergebnisse, Dezimalpräfixe, 1000er-Trennung), TOOLS/FORMAT
  where relevant, HOME/CATALOG menus, SHIFT, ALPHA, arrow pad, EXE, DEL/AC, history.
- Expression engine: parser/evaluator with Casio precedence and functions:
  + - × ÷, powers, roots, fractions, factorials, permutations/combinations, abs,
  percent, trig/inverse/hyperbolic, log/ln, exp, pi/e, degree conversion, numerical
  integral (Gauss-Kronrod or adaptive Simpson), derivative, summation/product,
  solve/Newton, complex arithmetic, fractions S<=>D, degree/radian, memory and
  variables (A/B/C/D/E/F/x/y/M/Ans), prime factorization if time permits.
  Numeric results formatted like a ClassWiz (10 significant digits, Norm/Sci/Fix).
- Every mode must actually work for exam-style input; unsupported complex corners
  should fail gracefully with a German error message, never crash. This is a large
  engine: build the core Calculate engine first, then the modes, and make each mode
  reachable through the real HOME icons and key sequences.
- Keep the widget usable at 380-420 px wide and 620-780 px high. Keys at least 30 px
  tall with clear labels; support physical keyboard input as a convenience. Provide
  a compact "Cutefish Study" outer header? No — the main window provides chrome; the
  widget itself draws the calculator device filling its area.
- Unit tests for the math engine (non-UI) and an offscreen screenshot of HOME and
  Calculate from the real widget. Put tests in `study/tests/casio/`.

## Planner/home module (`src/planner/`, owner: planner agent)

Public headers:

`src/planner/StudyStore.h`:

```cpp
struct StudyEvent {
    int id = -1;
    QString title;
    QString kind;        // "exam", "deadline", "task", "event"
    QString subject;
    QDate date;
    QTime startTime;     // invalid when all-day
    QTime endTime;
    QString location;
    QString notes;
    bool done = false;
    QDateTime reminder;  // optional, invalid when unset
};

class StudyStore : public QObject {
    Q_OBJECT
public:
    explicit StudyStore(QObject *parent = nullptr);
    bool open(const QString &dbPath);
    QString databasePath() const;
    QList<StudyEvent> events() const;
    QList<StudyEvent> eventsForDate(const QDate &date) const;
    QList<StudyEvent> eventsInRange(const QDate &from, const QDate &to) const;
    int addEvent(const StudyEvent &event);     // returns new id or -1
    bool updateEvent(const StudyEvent &event);
    bool removeEvent(int id);
    bool setDone(int id, bool done);
    bool exportIcs(const QString &path) const;
    static QColor kindColor(const QString &kind);
    static QString kindLabel(const QString &kind);
signals:
    void eventsChanged();
};
```

`src/planner/CalendarWidget.h`:

```cpp
class CalendarWidget : public QWidget {
    Q_OBJECT
public:
    explicit CalendarWidget(StudyStore *store, QWidget *parent = nullptr);
    void setMonth(const QDate &anyDayInMonth);
    QDate month() const;
    void setCompact(bool compact);     // compact for dashboard, full for Planner
    void setSelectedDate(const QDate &date);
    QDate selectedDate() const;
    void refresh();
signals:
    void dateSelected(const QDate &date);
    void eventActivated(int id);
};
```

`src/planner/DashboardPage.h`:

```cpp
class DashboardPage : public QWidget {
    Q_OBJECT
public:
    DashboardPage(StudyStore *store, QWidget *parent = nullptr);
    void refresh();
    void setGreetingName(const QString &name);
signals:
    void newNoteRequested();
    void openPdfRequested();
    void addExamRequested();
    void openPlannerRequested();
    void openEventRequested(int id);
};
```

`src/planner/PlannerPage.h`:

```cpp
class PlannerPage : public QWidget {
    Q_OBJECT
public:
    PlannerPage(StudyStore *store, QWidget *parent = nullptr);
    void refresh();
public slots:
    void addEvent(const QString &kind = QStringLiteral("exam"));
signals:
    void eventCreated(int id);
};
```

Also `src/planner/EventDialog.h` for adding/editing an exam, deadline, task or event
(title, kind, subject, date, start/end time, location, notes, reminder optional, done).
All pages share the same SQLite DB via `StudyStore` (Qt6::Sql, QSQLITE driver).
Dashboard requirements: good afternoon/evening greeting, date, a real homepage month
calendar with exam markers, next exams with day countdowns, today's agenda/tasks with
checkboxes, quick actions wired through the signals above. Planner requirements: large
month calendar, selected day agenda, upcoming exam list, add/edit/delete, mark tasks
done, export `.ics`, clean empty states. Use the Cutefish palette and rounded cards;
paint custom header/controls or use QSS object names, no QMainWindow. Keep everything
readable and fast. Tests: CRUD + range queries + ICS in `study/tests/planner/`.

## Shell, helper, pen tray and tests (current state)

- `src/ui/ShellWidgets.h`: `NavRail`, `GlassButton`, `WindowButtons` and
  `ShellToggles`. There is no app header bar: `MainWindow` puts one
  `ShellToggles` (Sidebar, Calculator, Buffy; object names
  `sidebarToggleButton`, `calculatorToggleButton`, `helperToggleButton`) into
  each page's top row (Dashboard and Planner `headerLayout()`, Notes
  `editorHeaderLayout()`, PDF `addToolbarWidget()`). The window is frameless
  (`Qt::FramelessWindowHint`); `WindowButtons` (object names
  `windowMinimizeButton`, `windowMaximizeButton`, `windowCloseButton`) sits at
  the top-right `(width()-94, 4)` and is raised above the pages. A `qApp`
  event filter starts a system move on a drag in the top strip (y < 34, not on
  an interactive child, not under the window buttons) and toggles maximize on
  a double-click. The Sidebar toggle, `F8`, and the nav rail's own
  `navCollapseButton` hide/show the nav rail (`setNavVisible`); page headers
  leave 84 px (Notes, helper, calculator header) or 96 px (PDF row 1) at the
  right so the window buttons never cover a control.
- `NotesTreeWidget` (`src/notes/NotesWidget.h`): `QTreeWidget` subclass that
  overpaints the indent strip of the selected row and draws its own folder
  chevrons, so a selected note is one clean blue capsule.
- `PlannerStyle.cpp` `SoftButton`: flat Cutefish button, 32 px high (30 px
  compact), 9 px corners, same look as the shell buttons. `PdfEditorWidget`
  buttons are 32 px high, `border-radius: 9px`, and use the dynamic property
  `pdfrole=tool` for their QSS so renamed buttons (`pdfThumbToggleButton`,
  `pdfPagesButton`) stay styled.
- `MainWindow` keeps the calculator and the helper in a right sideline.
  `layoutSideline()` docks the visible panel when `width - navWidth - panelWidth`
  still leaves room for the page, otherwise the panel floats over the page
  (`removeWidget` + geometry). The minimum window size is 520 x 540.
- `PdfEditorWidget` toolbars use `FlowLayout` (`src/notes/FlowLayout.cpp`, now with
  `addWidget()`), so they wrap at narrow widths. `PdfPageCanvas` renders the page
  on a worker thread; thumbnails render lazily (`scheduleThumbWork`, cache trim at
  300); search runs in 25 ms chunks; `save()`/`saveAs()` rebase the editor to the
  saved file and a pristine document removes its sidecar. `PenTray`
  (`src/pdf/PenTray.h`) holds the pens, highlighters and eraser; `PdfPageCanvas::Tool::Eraser`
  erases ink and free highlights with one undo step per drag.
- `src/helper/HelperEngine.{h,cpp}`: offline BM25-style index of a folder
  (recursive PDF/Markdown/text/LaTeX/code; text cached in
  `~/.cache/cutefish-study/helper/<sha1>.txt`; chunks <= 950 chars; stop words;
  prefix stemming). API: `setFolder`, `ask(question, maxHits)`, `leadAnswer`,
  `excerptHtml`, `highlightHtml`, `summary`. `HelperPanel.{h,cpp}` is the 360 px
  chat sidebar: folder card (Change..., Use PDF folder), bubbles via `addRow`
  (wrapped labels use `QSizePolicy::Ignored` horizontally), source chips emit
  `sourceActivated(file, page)` -> `MainWindow::openPdfAtPage()`.
- Study plan: `src/helper/StudyPlanner.{h,cpp}` (pure logic, no widgets) turns the
  upcoming exams from `StudyStore` and the folder indexed by `HelperEngine` into
  a day-by-day plan: `StudyPlanner::build(engine, events, today)` -> `StudyPlan`
  (`StudyPlanExam` per exam with `daysLeft`, `recommendedHours`, `plannedHours`,
  `tasks`; `StudyPlanTask` has date, hours, `what`, file/page range, `review`).
  Guideline hours: today 2 h, tomorrow 3 h, in 2 days 4 h, 3-7 days 8 h, 8-14
  days 16 h, later 24 h; at most 2.5 h per exam per day and 4 h per day in total;
  exams more than 14 days away get a 14-day start plan; the day before an exam is
  a review session. Materials: files whose text matches the exam subject/title,
  else the biggest PDFs in the folder, pages split across the sessions. HTML:
  `examHtml(exam, today)`, `formatPlanHtml(plan)`; plain text:
  `formatPlanText(plan)`. `MainWindow` must call `HelperPanel::setStore(m_store)`
  once after creating the panel. `HelperPanel` answers planning questions
  (`looksLikePlanningQuestion`, English and German) with `answerPlan()` and has a
  "Study plan" chip (`helperPlan`) in its header that asks the same. Tests:
  `tests/helper` covers `StudyPlanner` (hours, caps, ordering, materials, empty
  and no-folder cases).
- Icon: `resources/make_icon.py` draws the owl on a rounded tile with
  transparent corners and writes `resources/cutefish-study.png` (256 x 256
  RGBA). `appIcon()` loads it through the icon theme (`cutefish-study`) and
  falls back to the painted mark.
- Tests: `tests/pdf` (`pdf_ui_test`, `pdf_engine_test`, `pdf_stress <outdir> <pdf>...`),
  `tests/app` (`app_smoke`, screenshots to `STUDY_SHOT_DIR` or `./out`),
  `tests/helper` (`helper_test [folder] [question]`).

## Shared rules

- Only edit files inside your assigned module directory and test directory. Do not
  edit `ARCH.md`, the top-level `CMakeLists.txt`, or another module. Create your own
  `CMakeLists.txt` under your test directory to compile your module standalone.
- Use `Q_OBJECT` in every QObject subclass header and list headers/sources explicitly
  in the top-level build; the main app enables AUTOMOC/AUTORCC/AUTOUIC.
- C++20, Qt 6.12, no new third-party dependencies beyond those listed and already in
  the Arch test root. No network access at runtime except Tectonic package downloads.
- Write files as UTF-8. German calculator labels and German umlauts are UTF-8.
- When finished, report the exact public API deviations, files created, test commands
  and results, and any limitations the integrator must know.
