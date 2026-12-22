#pragma once
#include <QToolButton>
class HelpButton : public QToolButton {
    Q_OBJECT
    Q_PROPERTY(QString helpText READ helpText WRITE setHelpText)

public:
    explicit HelpButton(const QString& helpText, QWidget* parent = nullptr);

    QString helpText() const { return helpText_; }
    void setHelpText(const QString& text);

public slots:
    void showHelp();

signals:
    void helpRequested(const QString& text);

private:
    QString helpText_;
};
