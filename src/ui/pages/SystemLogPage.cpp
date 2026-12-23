#include "ui/pages/SystemLogPage.h"

#include <QApplication>
#include <QClipboard>
#include <QComboBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollBar>
#include <QSyntaxHighlighter>
#include <QTextBlock>
#include <QVBoxLayout>

#include "ui/theme/Theme.h"
#include "ui/widgets/HelpButton.h"

namespace {
constexpr int historyLimit = 5000;

int levelOffset(const QString& line) {
    if (line.startsWith('[')) return 0;
    return line.size() > 20 && line.at(19) == ' ' && line.at(20) == '[' ? 20 : -1;
}

class LogHighlighter final : public QSyntaxHighlighter {
public:
    using QSyntaxHighlighter::QSyntaxHighlighter;

private:
    void highlightBlock(const QString& text) override {
        const int start = levelOffset(text);
        if (start < 0) return;
        const auto tag = QStringView(text).mid(start);
        if (start) setFormat(0, start, QColor("#94a3b8"));
        if (tag.startsWith(u"[ERROR]")) setFormat(start, 7, QColor("#fda4af"));
        else if (tag.startsWith(u"[INFO]")) setFormat(start, 6, QColor("#5eead4"));
        else if (tag.startsWith(u"[DEBUG]")) setFormat(start, 7, QColor("#93c5fd"));
    }
};
}  // namespace

SystemLogPage::SystemLogPage(QWidget* parent) : QWidget(parent) {
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(Theme::spacingNormal(), Theme::spacingNormal(), Theme::spacingNormal(), Theme::spacingNormal());
    root->setSpacing(Theme::spacingNormal());

    auto* filters = new QHBoxLayout;
    search_ = new QLineEdit(this);
    search_->setPlaceholderText(tr("Search log (Ctrl+F)"));
    search_->setAccessibleName(search_->placeholderText());
    search_->setClearButtonEnabled(true);
    level_ = new QComboBox(this);
    level_->addItem(tr("All levels"));
    level_->setAccessibleName(level_->currentText());
    level_->addItems({QStringLiteral("ERROR"), QStringLiteral("INFO"), QStringLiteral("DEBUG")});
    count_ = new QLabel(this);
    filters->addWidget(search_, 1);
    filters->addWidget(level_);
    filters->addWidget(count_);
    filters->addWidget(new HelpButton(tr("Filter messages by text or level. Clearing the view keeps the log files."), this));
    root->addLayout(filters);
    connect(search_, &QLineEdit::textChanged, this, &SystemLogPage::refresh);
    connect(level_, &QComboBox::currentIndexChanged, this, &SystemLogPage::refresh);

    logView_ = new QPlainTextEdit(this);
    logView_->setReadOnly(true);
    logView_->setMaximumBlockCount(historyLimit);
    logView_->setLayoutDirection(Qt::LeftToRight);
    logView_->setAccessibleName(tr("System diagnostics log"));
    logView_->setFont(Theme::monoFont());
    if (!Theme::isHighContrast()) {
        new LogHighlighter(logView_->document());
        setStyleSheet(QStringLiteral(R"(
            QPlainTextEdit { padding: 10px; font-size: 13px; selection-background-color: #115e59; selection-color: white; }
            QLabel { color: #475569; font-weight: bold; }
            QPushButton { padding: 6px 8px; }
            QPushButton#latest:enabled { background: #0f766e; color: white; border-color: #0f766e; }
            QPushButton#latest:hover { background: #115e59; }
            QPushButton#clearLog:hover { color: #b91c1c; border-color: #fca5a5; }
        )"));
    }
    root->addWidget(logView_, 1);

    auto* actions = new QHBoxLayout();
    clear_ = new QPushButton(tr("Clear Log"), this);
    clear_->setObjectName(QStringLiteral("clearLog"));
    clear_->setToolTip(tr("Clear all entries from this view. Log files are kept."));
    connect(clear_, &QPushButton::clicked, this, &SystemLogPage::clear);
    auto* openFolderBtn = new QPushButton(QIcon(QStringLiteral(":/icons/folder.svg")), tr("Open Data Folder"), this);
    connect(openFolderBtn, &QPushButton::clicked, this, &SystemLogPage::openDataFolderRequested);
    copy_ = new QPushButton(tr("Copy results"), this);
    connect(copy_, &QPushButton::clicked, this, [this] {
        QApplication::clipboard()->setText(logView_->toPlainText());
    });
    auto* latest = new QPushButton(tr("Latest"), this);
    latest->setObjectName(QStringLiteral("latest"));
    auto* bar = logView_->verticalScrollBar();
    const auto updateLatest = [bar, latest] { latest->setEnabled(bar->value() < bar->maximum()); };
    connect(bar, &QScrollBar::valueChanged, latest, updateLatest);
    connect(bar, &QScrollBar::rangeChanged, latest, updateLatest);
    connect(latest, &QPushButton::clicked, bar, [bar] { bar->setValue(bar->maximum()); });
    updateLatest();
    actions->addWidget(openFolderBtn);
    actions->addWidget(clear_);
    actions->addStretch(1);
    actions->addWidget(copy_);
    actions->addWidget(latest);
    root->addLayout(actions);
    updateStatus();
}

void SystemLogPage::focusSearch() {
    search_->setFocus();
    search_->selectAll();
}

bool SystemLogPage::matches(const QString& line) const {
    if (level_->currentIndex() > 0) {
        const int start = levelOffset(line);
        if (start < 0 || !QStringView(line).mid(start).startsWith('[' + level_->currentText() + ']')) return false;
    }
    return line.contains(search_->text(), Qt::CaseInsensitive);
}

void SystemLogPage::refresh() {
    QStringList results;
    for (const auto& line : history_) {
        if (matches(line)) results.append(line);
    }
    logView_->setPlainText(results.join('\n'));
    auto* bar = logView_->verticalScrollBar();
    bar->setValue(bar->maximum());
    updateStatus();
}

void SystemLogPage::updateStatus() {
    const int visible = logView_->document()->isEmpty() ? 0 : logView_->blockCount();
    count_->setText(QStringLiteral("%1 / %2").arg(visible).arg(history_.size()));
    copy_->setEnabled(visible > 0);
    clear_->setEnabled(!history_.isEmpty());
    logView_->setPlaceholderText(history_.isEmpty() ? tr("Waiting for log entries…") : tr("No matching entries"));
}

void SystemLogPage::appendLine(const QString& line) {
    QScrollBar* scrollBar = logView_->verticalScrollBar();
    const int previousPosition = scrollBar->value();
    const bool wasFollowingNewest = previousPosition >= scrollBar->maximum();
    const bool show = matches(line);
    if (history_.size() == historyLimit) {
        const bool removeFirst = matches(history_.takeFirst());
        // Qt trims a full document on append. Filtered views can be shorter.
        if (removeFirst && (!show || logView_->blockCount() < historyLimit)) {
            QTextCursor first(logView_->document());
            first.movePosition(QTextCursor::NextBlock, QTextCursor::KeepAnchor);
            if (!first.hasSelection()) first.select(QTextCursor::Document);
            first.removeSelectedText();
        }
    }
    history_.append(line);
    if (show) logView_->appendPlainText(line);
    scrollBar->setValue(wasFollowingNewest ? scrollBar->maximum() : previousPosition);
    updateStatus();
}

void SystemLogPage::clear() {
    history_.clear();
    logView_->clear();
    updateStatus();
}
