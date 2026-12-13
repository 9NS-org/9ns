#pragma once

#include <QWidget>
#include <QStringList>

class QComboBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QPlainTextEdit;

// Append-only system diagnostics log with explicit clear and open-folder
// actions. Display only: lines arrive from MainWindow's logger sink.
class SystemLogPage : public QWidget {
    Q_OBJECT

public:
    explicit SystemLogPage(QWidget* parent = nullptr);
    void focusSearch();

public slots:
    void appendLine(const QString& line);
    void clear();

signals:
    void openDataFolderRequested();

private:
    bool matches(const QString& line) const;
    void refresh();
    void updateStatus();
    QStringList history_;
    QLineEdit* search_ = nullptr;
    QComboBox* level_ = nullptr;
    QLabel* count_ = nullptr;
    QPushButton* copy_ = nullptr;
    QPushButton* clear_ = nullptr;
    QPlainTextEdit* logView_ = nullptr;
};
