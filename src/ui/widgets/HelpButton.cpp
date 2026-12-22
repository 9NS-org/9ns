#include "ui/widgets/HelpButton.h"
#include <QIcon>
#include <QMessageBox>

HelpButton::HelpButton(const QString& helpText, QWidget* parent)
    : QToolButton(parent), helpText_(helpText) {
    setIcon(QIcon(QStringLiteral(":/icons/help.svg")));
    setIconSize(QSize(18, 18));
    setFixedSize(24, 24);
    setAutoRaise(true);
    setCursor(Qt::PointingHandCursor);
    setFocusPolicy(Qt::StrongFocus);
    setToolTip(tr("Show help"));
    setAccessibleName(tr("Show help"));
    setAccessibleDescription(helpText_);
    connect(this, &QToolButton::clicked, this, &HelpButton::showHelp);
}

void HelpButton::setHelpText(const QString& text) {
    if (helpText_ == text) return;
    helpText_ = text;
    setAccessibleDescription(helpText_);
}

void HelpButton::showHelp() {
    emit helpRequested(helpText_);
    auto* box = new QMessageBox(QMessageBox::Information, tr("Help"), helpText_,
                                QMessageBox::Ok, this);
    box->setObjectName(QStringLiteral("helpMessageBox"));
    box->setTextFormat(Qt::PlainText);
    box->setAttribute(Qt::WA_DeleteOnClose);
    box->open();
}
