#include "mainwindow.h"
#include "codeeditor.h"
#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QCloseEvent>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFont>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QIcon>
#include <QImage>
#include <QInputDialog>
#include <QSpinBox>
#include <QEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QPainter>
#include <QPixmap>
#include <QPushButton>
#include <QTextBrowser>
#include <QStatusBar>
#include <QTabBar>
#include <QTabWidget>
#include <QToolBar>
#include <QToolButton>
#include <QVBoxLayout>

namespace {
class PathLabel final : public QLabel {
public:
    explicit PathLabel(QWidget *parent) : QLabel(parent) {
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    }
    QSize sizeHint() const override { return {200, fontMetrics().height() + 8}; }
    QSize minimumSizeHint() const override { return {0, fontMetrics().height() + 8}; }
protected:
    void paintEvent(QPaintEvent *) override {
        QPainter painter(this);
        painter.setPen(palette().color(QPalette::WindowText));
        const QRect area = rect().adjusted(8, 0, -8, 0);
        painter.drawText(area, Qt::AlignLeft | Qt::AlignVCenter,
                         fontMetrics().elidedText(text(), Qt::ElideMiddle, qMax(0, area.width())));
    }
};
}

MainWindow::MainWindow(QWidget *parent) : QMainWindow(parent), m_tabs(new QTabWidget(this)) {
    resize(1080, 720);
    m_tabs->setDocumentMode(true);
    m_tabs->setTabsClosable(false);
    m_tabs->setMovable(true);
    setCentralWidget(m_tabs);
    connect(m_tabs, &QTabWidget::tabCloseRequested, this, &MainWindow::closeTab);
    connect(m_tabs, &QTabWidget::currentChanged, this, [this] { refreshStatus(); if (editor()) editor()->setFocus(); });

    auto *header = addToolBar(tr("Document"));
    header->setMovable(false);
    m_titleIcon = new QLabel(this);
    m_titleIcon->setObjectName("scrollTitleIcon");
    header->addWidget(m_titleIcon);
    auto *title = new QLabel(tr("Scroll"), this);
    QFont titleFont = title->font();
    titleFont.setBold(true);
    title->setFont(titleFont);
    title->setContentsMargins(0, 0, 12, 0);
    header->addWidget(title);
    m_path = new PathLabel(this);
    header->addWidget(m_path);
    auto *menuButton = new QToolButton(this);
    menuButton->setText(tr("Menu"));
    menuButton->setPopupMode(QToolButton::InstantPopup);
    auto *menu = new QMenu(menuButton);
    menuButton->setMenu(menu);
    header->addWidget(menuButton);
    const auto action = [this, menu](const QString &text, const QKeySequence &shortcut, auto handler) {
        auto *item = menu->addAction(text);
        item->setShortcut(shortcut);
        addAction(item);
        connect(item, &QAction::triggered, this, handler);
    };
    action(tr("New"), QKeySequence::New, [this] { newFile(); });
    action(tr("Open…"), QKeySequence::Open, [this] {
        const auto paths = QFileDialog::getOpenFileUrls(this, tr("Open file"), {}, tr("All files (*)"));
        for (const auto &path : paths) open(path);
    });
    action(tr("Save"), QKeySequence::Save, [this] { saveEditor(editor()); });
    action(tr("Save As…"), QKeySequence::SaveAs, [this] { saveEditor(editor(), true); });
    action(tr("Close tab"), QKeySequence::Close, [this] { closeTab(m_tabs->currentIndex()); });
    action(tr("Go to line…"), QKeySequence(Qt::CTRL | Qt::Key_G), [this] {
        bool ok = false;
        const int line = QInputDialog::getInt(this, tr("Go to line"), tr("Line number"), editor()->textCursor().blockNumber() + 1, 1, editor()->blockCount(), 1, &ok);
        if (ok) { QTextCursor cursor(editor()->document()->findBlockByNumber(line - 1)); editor()->setTextCursor(cursor); editor()->setFocus(); }
    });
    action(tr("Find and replace…"), QKeySequence::Find, [this] { showFind(); });
    action(tr("Next tab"), QKeySequence::NextChild, [this] { setCurrentIndex((m_tabs->currentIndex() + 1) % tabCount()); });
    action(tr("Previous tab"), QKeySequence::PreviousChild, [this] { setCurrentIndex((m_tabs->currentIndex() + tabCount() - 1) % tabCount()); });
    auto *aboutButton = new QPushButton(tr("About"), this);
    header->addWidget(aboutButton);
    connect(aboutButton, &QPushButton::clicked, this, [this] {
        QDialog dialog(this);
        dialog.setWindowTitle(tr("About Scroll"));
        dialog.resize(580, 440);
        auto *layout = new QVBoxLayout(&dialog);
        layout->setContentsMargins(20, 20, 20, 20);
        layout->setSpacing(10);

        auto *icon = new QLabel;
        icon->setObjectName("scrollAboutIcon");
        icon->setPixmap(themedIcon(72));
        layout->addWidget(icon);
        auto *heading = new QLabel(tr("Scroll %1").arg(qApp->applicationVersion()));
        QFont font = heading->font();
        font.setPointSize(17);
        font.setBold(true);
        heading->setFont(font);
        layout->addWidget(heading);
        layout->addWidget(new QLabel(tr("A lightweight plain-text editor for Omarchy.")));

        auto *github = new QLabel(tr("Created by seth-reee · <a href=\"https://github.com/seth-reee\">GitHub profile</a>"));
        github->setOpenExternalLinks(true);
        layout->addWidget(github);
        layout->addWidget(new QLabel(tr("MIT License · Copyright © 2026 seth-reee")));

        QFile license(":/LICENSE");
        auto *licenseText = new QTextBrowser;
        if (license.open(QIODevice::ReadOnly)) licenseText->setPlainText(QString::fromUtf8(license.readAll()));
        layout->addWidget(licenseText, 1);

        auto *close = new QPushButton(tr("Close"));
        auto *bottom = new QHBoxLayout;
        bottom->addStretch();
        bottom->addWidget(close);
        layout->addLayout(bottom);
        connect(close, &QPushButton::clicked, &dialog, &QDialog::accept);
        dialog.exec();
    });
    menu->addSeparator();
    action(tr("About Scroll"), {}, [aboutButton] { aboutButton->click(); });

    auto *settings = new QPushButton(tr("Settings"), this);
    connect(settings, &QPushButton::clicked, this, &MainWindow::showSettings);
    statusBar()->addWidget(settings);
    m_status = new QLabel(this);
    statusBar()->addWidget(m_status, 1);
    m_wrap = new QPushButton(tr("Wrap: Off"), this);
    connect(m_wrap, &QPushButton::clicked, this, [this] {
        m_wrapping = !m_wrapping;
        m_wrap->setText(m_wrapping ? tr("Wrap: On") : tr("Wrap: Off"));
        for (int i = 0; i < tabCount(); ++i) editorAt(i)->setWrapEnabled(m_wrapping);
    });
    statusBar()->addPermanentWidget(m_wrap);
    connect(&m_theme, &Theme::changed, this, &MainWindow::applyTheme);
    connect(&m_settings, &Settings::indentationChanged, this, &MainWindow::applySettings);
    connect(&m_settings, &Settings::tabsEnabledChanged, this, &MainWindow::applySettings);
    connect(&m_settings, &Settings::syntaxEnabledChanged, this, &MainWindow::applySettings);
    connect(&m_settings, &Settings::wrappedLineSpacingChanged, this, &MainWindow::applySettings);
    newFile();
    applySettings();
    applyTheme();
}

CodeEditor *MainWindow::editorAt(int index) const { return qobject_cast<CodeEditor *>(m_tabs->widget(index)); }
CodeEditor *MainWindow::editor() const { return editorAt(m_tabs->currentIndex()); }
int MainWindow::tabCount() const { return m_tabs->count(); }
void MainWindow::setCurrentIndex(int index) { m_tabs->setCurrentIndex(index); }

CodeEditor *MainWindow::createEditor() {
    auto *edit = new CodeEditor(&m_theme, m_tabs);
    edit->setSyntaxEnabled(m_settings.syntaxEnabled());
    edit->setIndentation(m_settings.indentWidth(), m_settings.indentSpaces());
    edit->setWrapEnabled(m_wrapping);
    edit->setWrapGuides(m_settings.wrappedLineSpacing());
    connect(edit, &CodeEditor::error, this, &MainWindow::showError);
    connect(edit, &CodeEditor::fileChanged, this, [this, edit] { refreshTab(edit); });
    connect(edit, &QPlainTextEdit::modificationChanged, this, [this, edit] { refreshTab(edit); });
    connect(edit, &QPlainTextEdit::cursorPositionChanged, this, [this, edit] { if (edit == editor()) refreshStatus(); });
    connect(edit, &QPlainTextEdit::textChanged, this, [this, edit] { if (edit == editor()) refreshStatus(); });
    return edit;
}

void MainWindow::newFile() {
    if (editor() && editor()->filePath().isEmpty() && editor()->document()->isEmpty() && !editor()->document()->isModified()) return;
    auto *edit = createEditor();
    m_tabs->setCurrentIndex(m_tabs->addTab(edit, edit->fileName()));
    installTabCloseButton(edit);
    edit->setFocus();
}

void MainWindow::installTabCloseButton(CodeEditor *edit) {
    auto *button = new QToolButton(m_tabs->tabBar());
    button->setObjectName("scrollTabClose");
    button->setText(QString::fromUtf8("×"));
    button->setToolTip(tr("Close tab"));
    button->setAccessibleName(tr("Close %1").arg(edit->fileName()));
    button->setAutoRaise(true);
    button->setFocusPolicy(Qt::NoFocus);
    button->setFixedSize(20, 20);
    connect(button, &QToolButton::clicked, this, [this, edit] {
        const int index = m_tabs->indexOf(edit);
        if (index >= 0) closeTab(index);
    });
    m_tabs->tabBar()->setTabButton(m_tabs->indexOf(edit), QTabBar::RightSide, button);
}

bool MainWindow::open(const QUrl &url) {
    const QString path = CodeEditor::localPath(url);
    for (int i = 0; i < tabCount(); ++i) {
        if (!path.isEmpty() && editorAt(i)->filePath() == path) { setCurrentIndex(i); return true; }
    }
    auto *edit = createEditor();
    if (!edit->load(url)) { delete edit; return false; }
    auto *empty = editor();
    if (empty && empty->filePath().isEmpty() && empty->document()->isEmpty() && !empty->document()->isModified()) {
        const int index = m_tabs->currentIndex();
        m_tabs->removeTab(index);
        delete empty;
        m_tabs->insertTab(index, edit, edit->fileName());
        setCurrentIndex(index);
    } else setCurrentIndex(m_tabs->addTab(edit, edit->fileName()));
    installTabCloseButton(edit);
    refreshStatus();
    return true;
}

bool MainWindow::saveEditorAs(CodeEditor *edit, const QUrl &url) {
    if (!edit || url.isEmpty()) return false;
    const QString path = CodeEditor::localPath(url);
    for (int i = 0; i < tabCount(); ++i) {
        if (editorAt(i) != edit && !path.isEmpty() && editorAt(i)->filePath() == path) {
            showError(tr("This file is already open in another tab.")); return false;
        }
    }
    if (path == edit->filePath() && !checkExternalChange(edit)) return false;
    return edit->saveAs(url);
}
bool MainWindow::saveEditor(CodeEditor *edit, bool saveAs) {
    if (!edit) return false;
    if (saveAs || edit->filePath().isEmpty()) return saveEditorAs(edit, chooseSavePath(edit));
    if (!checkExternalChange(edit)) return false;
    return edit->save();
}
QUrl MainWindow::chooseSavePath(CodeEditor *edit) {
    return QFileDialog::getSaveFileUrl(this, tr("Save file"), QUrl::fromLocalFile(edit->filePath()), tr("All files (*)"));
}
MainWindow::CloseChoice MainWindow::confirmClose(CodeEditor *edit) {
    QMessageBox prompt(QMessageBox::NoIcon, tr("Unsaved changes"),
                       tr("Save changes to %1?").arg(edit->fileName()),
                       QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel, this);
    prompt.setDefaultButton(QMessageBox::Save);
    prompt.setEscapeButton(QMessageBox::Cancel);
    for (const auto button : {QMessageBox::Save, QMessageBox::Discard, QMessageBox::Cancel})
        prompt.button(button)->setIcon(QIcon());
    const int choice = prompt.exec();
    if (choice == QMessageBox::Save) return CloseChoice::Save;
    if (choice == QMessageBox::Discard) return CloseChoice::Discard;
    return CloseChoice::Cancel;
}
bool MainWindow::allowClose(CodeEditor *edit) {
    if (!edit->document()->isModified()) return true;
    m_tabs->setCurrentWidget(edit);
    const auto choice = confirmClose(edit);
    return choice == CloseChoice::Discard || (choice == CloseChoice::Save && saveEditor(edit));
}
bool MainWindow::closeTab(int index) {
    auto *edit = editorAt(index);
    if (!edit || !allowClose(edit)) return false;
    m_tabs->removeTab(index);
    delete edit;
    if (!tabCount()) newFile();
    return true;
}
void MainWindow::closeEvent(QCloseEvent *event) {
    for (int i = 0; i < tabCount(); ++i) {
        if (!allowClose(editorAt(i))) { event->ignore(); return; }
    }
    event->accept();
}
int MainWindow::confirmExternalChange(CodeEditor *edit) {
    QMessageBox box(QMessageBox::Warning, tr("File changed on disk"),
        tr("%1 has changed or is no longer accessible on disk. Reload it, keep your current text, or cancel.").arg(edit->fileName()), QMessageBox::NoButton, this);
    auto *reload = box.addButton(tr("Reload"), QMessageBox::ActionRole);
    auto *keep = box.addButton(tr("Keep current text"), QMessageBox::ActionRole);
    box.addButton(QMessageBox::Cancel);
    box.exec();
    return box.clickedButton() == reload ? 1 : box.clickedButton() == keep ? 2 : 0;
}
bool MainWindow::checkExternalChange(CodeEditor *edit) {
    if (!edit || !edit->diskChanged()) return true;
    if (m_checkingExternal) return false;
    m_checkingExternal = true;
    const int choice = confirmExternalChange(edit);
    m_checkingExternal = false;
    if (choice == 1) { edit->load(QUrl::fromLocalFile(edit->filePath())); return false; }
    return choice == 2;
}
bool MainWindow::event(QEvent *event) {
    const bool result = QMainWindow::event(event);
    if (event->type() == QEvent::WindowActivate && !m_checkingExternal && editor()) checkExternalChange(editor());
    return result;
}
void MainWindow::showError(const QString &message) { QMessageBox::warning(this, tr("Couldn’t read or write file"), message); }

void MainWindow::refreshTab(CodeEditor *edit) {
    const int index = m_tabs->indexOf(edit);
    if (index >= 0) m_tabs->setTabText(index, (edit->document()->isModified() ? QStringLiteral("● ") : QString()) + edit->fileName());
    if (edit == editor()) refreshStatus();
}
void MainWindow::refreshStatus() {
    if (!editor()) return;
    const auto *edit = editor();
    setWindowTitle((edit->document()->isModified() ? QStringLiteral("● ") : QString()) + edit->fileName() + " — Scroll");
    const QString path = edit->filePath().isEmpty() ? tr("Untitled") : (m_settings.tabsEnabled() ? QFileInfo(edit->filePath()).absolutePath() : edit->filePath());
    m_path->setText(path);
    m_path->setToolTip(edit->filePath());
    m_status->setText(tr("%1 · %2 · %3   |   Ln %4, Col %5   |   %6 lines · %7 chars").arg(edit->hasBom() ? tr("UTF-8 BOM") : tr("UTF-8"), edit->lineEnding(), edit->language()).arg(edit->textCursor().blockNumber() + 1).arg(edit->textCursor().positionInBlock() + 1).arg(edit->blockCount()).arg(edit->document()->characterCount() - 1));
}
QPixmap MainWindow::themedIcon(int size) const {
    const QImage source(":/scroll.png");
    if (source.isNull()) return {};
    const qreal dpr = devicePixelRatioF();
    const int px = qMax(1, qRound(size * dpr));
    const QImage scaled = source.scaled(px, px, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    QImage tinted(scaled.size(), QImage::Format_ARGB32_Premultiplied);
    tinted.fill(Qt::transparent);
    QPainter painter(&tinted);
    painter.drawImage(0, 0, scaled);
    painter.setCompositionMode(QPainter::CompositionMode_SourceIn);
    painter.fillRect(tinted.rect(), m_theme.foreground());
    painter.end();
    QPixmap pixmap = QPixmap::fromImage(tinted);
    pixmap.setDevicePixelRatio(dpr);
    return pixmap;
}

void MainWindow::applyTheme() {
    const QColor button = m_theme.isLight() ? m_theme.panel() : m_theme.surface();
    QPalette p(button, m_theme.panel());
    // Match Omarchy's Qt palette convention: content/editor views sit on
    // background, and the surrounding window chrome sits on dark_background.
    p.setColor(QPalette::Window, m_theme.panel());
    p.setColor(QPalette::WindowText, m_theme.foreground());
    p.setColor(QPalette::Base, m_theme.background());
    p.setColor(QPalette::AlternateBase, m_theme.surface());
    p.setColor(QPalette::Text, m_theme.foreground());
    p.setColor(QPalette::Button, button);
    p.setColor(QPalette::ButtonText, m_theme.foreground());
    p.setColor(QPalette::Highlight, m_theme.selection());
    p.setColor(QPalette::HighlightedText, m_theme.selectionForeground());
    p.setColor(QPalette::BrightText, m_theme.selectionForeground());
    p.setColor(QPalette::ToolTipBase, m_theme.background());
    p.setColor(QPalette::ToolTipText, m_theme.foreground());
    p.setColor(QPalette::PlaceholderText, m_theme.mutedForeground());
    p.setColor(QPalette::Link, m_theme.accent());
    p.setColor(QPalette::LinkVisited, m_theme.accent());
    p.setColor(QPalette::Light, m_theme.isLight() ? m_theme.background() : m_theme.surface().lighter(135));
    p.setColor(QPalette::Mid, m_theme.border());
    p.setColor(QPalette::Dark, m_theme.isLight() ? m_theme.border() : m_theme.panel().darker(150));
    p.setColor(QPalette::Disabled, QPalette::WindowText, m_theme.disabledForeground());
    p.setColor(QPalette::Disabled, QPalette::Text, m_theme.disabledForeground());
    p.setColor(QPalette::Disabled, QPalette::ButtonText, m_theme.disabledForeground());
    // Popups are separate windows and do not inherit the main window's palette
    // by default. Set the application palette for menus and dialogs, including
    // editor context menus created later and popups open during a theme change.
    qApp->setPalette(p);
    qApp->setPalette(p, "QMenu");
    setPalette(p);
    if (m_titleIcon) m_titleIcon->setPixmap(themedIcon(42));
    const QPixmap appIcon = themedIcon(64);
    if (!appIcon.isNull()) setWindowIcon(QIcon(appIcon));
    qApp->setStyleSheet(QString(
        "QWidget { font-size: 13px; } "
        "QPushButton, QLineEdit, QComboBox { padding: 7px 10px; border: 1px solid %1; border-radius: 6px; } "
        "QPushButton:hover { border-color: %2; } QPushButton:disabled { color: %3; } "
        "QTableWidget { border: 1px solid %1; border-radius: 6px; gridline-color: %1; } "
        "QHeaderView::section { background: %4; padding: 8px; border: none; border-bottom: 1px solid %1; } "
        "QTableWidget::item { padding: 5px; } QTableWidget::item:selected { background: %5; color: %8; } "
        "QTabBar::tab { padding: 7px 10px; border: 1px solid transparent; } "
        "QTabBar::tab:selected { background: %7; border-color: %1; border-bottom-color: %2; } "
        "QToolButton#scrollTabClose { color: %6; background: transparent; border: none; border-radius: 4px; padding: 0; font-size: 16px; } "
        "QToolButton#scrollTabClose:hover { color: %8; background: %5; } "
        "QMenu { border: 1px solid %1; padding: 4px; } "
        "QMenu::item { padding: 6px 24px 6px 10px; } "
        "QMenu::item:selected { background: %5; color: %8; } "
        "QToolTip { background: %7; color: %6; border: 1px solid %1; }")
        .arg(m_theme.border().name(), m_theme.accent().name(),
             m_theme.disabledForeground().name(), button.name(),
             m_theme.selection().name(), m_theme.foreground().name(),
             m_theme.background().name(), m_theme.selectionForeground().name()));
}
void MainWindow::applySettings() {
    m_tabs->tabBar()->setVisible(m_settings.tabsEnabled());
    for (int i = 0; i < tabCount(); ++i) {
        editorAt(i)->setSyntaxEnabled(m_settings.syntaxEnabled());
        editorAt(i)->setIndentation(m_settings.indentWidth(), m_settings.indentSpaces());
        editorAt(i)->setWrapGuides(m_settings.wrappedLineSpacing());
    }
    refreshStatus();
}

void MainWindow::showFind() {
    if (!m_findDialog) {
        m_findDialog = new QDialog(this);
        m_findDialog->setWindowTitle(tr("Find and replace"));
        auto *layout = new QFormLayout(m_findDialog);
        m_find = new QLineEdit(m_findDialog);
        m_replace = new QLineEdit(m_findDialog);
        layout->addRow(tr("Find"), m_find);
        layout->addRow(tr("Replace with"), m_replace);
        auto *caseSensitive = new QCheckBox(tr("Match case"), m_findDialog);
        caseSensitive->setChecked(true);
        layout->addRow(caseSensitive);
        auto *feedback = new QLabel(m_findDialog);
        layout->addRow(feedback);
        auto *buttons = new QDialogButtonBox(m_findDialog);
        auto *next = buttons->addButton(tr("Find next"), QDialogButtonBox::ActionRole);
        auto *previous = buttons->addButton(tr("Find previous"), QDialogButtonBox::ActionRole);
        auto *replace = buttons->addButton(tr("Replace"), QDialogButtonBox::ActionRole);
        auto *all = buttons->addButton(tr("Replace all"), QDialogButtonBox::ActionRole);
        buttons->addButton(QDialogButtonBox::Close);
        layout->addRow(buttons);
        const auto find = [this, caseSensitive, feedback](bool backwards) {
            const bool found = editor()->findNext(m_find->text(), caseSensitive->isChecked(), backwards);
            feedback->setText(found ? QString() : tr("No matches"));
        };
        connect(next, &QPushButton::clicked, this, [find] { find(false); });
        connect(previous, &QPushButton::clicked, this, [find] { find(true); });
        connect(m_find, &QLineEdit::textChanged, feedback, &QLabel::clear);
        connect(m_find, &QLineEdit::returnPressed, next, &QPushButton::click);
        connect(replace, &QPushButton::clicked, this, [this, caseSensitive, feedback, find] {
            if (!editor()->replaceCurrent(m_find->text(), m_replace->text(), caseSensitive->isChecked())) find(false);
            else feedback->clear();
        });
        connect(m_replace, &QLineEdit::returnPressed, replace, &QPushButton::click);
        connect(all, &QPushButton::clicked, this, [this, caseSensitive, feedback] { const int count = editor()->replaceAll(m_find->text(), m_replace->text(), caseSensitive->isChecked()); feedback->setText(tr("%1 replacements").arg(count)); });
        connect(buttons, &QDialogButtonBox::rejected, m_findDialog, &QDialog::hide);
    }
    m_findDialog->show();
    m_findDialog->raise();
    m_find->setFocus();
    m_find->selectAll();
}
void MainWindow::showSettings() {
    QDialog dialog(this);
    dialog.setWindowTitle(tr("Settings"));
    auto *layout = new QVBoxLayout(&dialog);
    const auto checkbox = [&dialog, layout](const QString &text, bool checked) {
        auto *box = new QCheckBox(text, &dialog);
        box->setChecked(checked);
        layout->addWidget(box);
        return box;
    };
    connect(checkbox(tr("Show tabs"), m_settings.tabsEnabled()), &QCheckBox::toggled, &m_settings, &Settings::setTabsEnabled);
    connect(checkbox(tr("Syntax highlighting"), m_settings.syntaxEnabled()), &QCheckBox::toggled, &m_settings, &Settings::setSyntaxEnabled);
    connect(checkbox(tr("Insert spaces instead of tabs"), m_settings.indentSpaces()), &QCheckBox::toggled, &m_settings, &Settings::setIndentSpaces);
    auto *indentRow = new QHBoxLayout;
    indentRow->addWidget(new QLabel(tr("Tab width"), &dialog));
    auto *indentWidth = new QSpinBox(&dialog);
    indentWidth->setRange(1, 16);
    indentWidth->setValue(m_settings.indentWidth());
    connect(indentWidth, &QSpinBox::valueChanged, &m_settings, &Settings::setIndentWidth);
    indentRow->addWidget(indentWidth);
    indentRow->addStretch();
    layout->addLayout(indentRow);
    connect(checkbox(tr("Mark wrapped continuation lines"), m_settings.wrappedLineSpacing()), &QCheckBox::toggled, &m_settings, &Settings::setWrappedLineSpacing);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close, &dialog);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    layout->addWidget(buttons);
    dialog.exec();
}
