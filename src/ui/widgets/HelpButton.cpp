#include "ui/widgets/HelpButton.h"
#include <QIcon>
#include <QLabel>
#include <QMenu>
#include <QScreen>
#include <QWidgetAction>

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
    if (helpText_.isEmpty()) return;
    emit helpRequested(helpText_);

    // Let Qt position the popup on screen and handle Escape and outside clicks.
    auto* popup = new QMenu(this);
    popup->setAccessibleName(tr("Help"));
    connect(popup, &QMenu::aboutToHide, popup, &QObject::deleteLater);
    auto* content = new QWidgetAction(popup);
    auto* label = new QLabel(popup);
    label->setTextFormat(Qt::PlainText);
    label->setText(helpText_);
    label->setWordWrap(true);
    label->setMargin(10);
    label->ensurePolished();
    const int width = qMin(420, screen()->availableGeometry().width() - 32);
    label->setFixedWidth(qMin(width, label->fontMetrics().horizontalAdvance(helpText_) + 24));
    label->setFixedHeight(label->heightForWidth(label->width()));
    content->setDefaultWidget(label);
    popup->addAction(content);
    popup->popup(mapToGlobal(QPoint(0, height())));
}
