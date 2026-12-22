#include "ui/shell/TrayLifecycle.h"
#include <QAction>
#include <QActionGroup>
#include <QCoreApplication>
#include <QColor>
#include <QIcon>
#include <QMenu>
#include <QPainter>
#include <QPixmap>
#include <QSystemTrayIcon>

QIcon createStatusIcon(const QColor& color) {
    QIcon baseIcon(QStringLiteral(":/icons/9ns-mark.svg"));
    QPixmap pixmap = baseIcon.pixmap(32, 32);
    if (pixmap.isNull()) {
        pixmap = QPixmap(32, 32);
        pixmap.fill(Qt::transparent);
    }
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setBrush(color);
    painter.setPen(QPen(Qt::white, 1.5));
    painter.drawEllipse(18, 18, 12, 12);
    return QIcon(pixmap);
}

TrayLifecycle::TrayLifecycle(QWidget* window, Actions actions, QObject* parent)
    : QObject(parent), window_(window), actions_(std::move(actions)) {}

void TrayLifecycle::setup() {
    trayIcon_ = new QSystemTrayIcon(createStatusIcon(Qt::gray), window_);
    trayIcon_->setToolTip(QCoreApplication::translate("MainWindow", "9NS - Stopped"));

    menu_ = new QMenu(window_);
    menu_->setObjectName(QStringLiteral("trayMenu"));
    menu_->addAction(QCoreApplication::translate("MainWindow", "Open Window"), this, &TrayLifecycle::showNormal);
    menu_->addAction(QCoreApplication::translate("MainWindow", "Toggle Engine"), this, &TrayLifecycle::onToggleEngine);
    menu_->addAction(QCoreApplication::translate("MainWindow", "Flush Cache"), this, &TrayLifecycle::onFlushCache);
    ruleMenu_ = menu_->addMenu(QCoreApplication::translate("MainWindow", "Select Rule"));
    ruleMenu_->setObjectName(QStringLiteral("traySelectRuleMenu"));
    menu_->addSeparator();
    menu_->addAction(QCoreApplication::translate("MainWindow", "Exit"), this, &TrayLifecycle::onQuit);

    connect(menu_, &QMenu::aboutToShow, this, &TrayLifecycle::refreshRuleMenu);
    connect(ruleMenu_, &QMenu::aboutToShow, this, &TrayLifecycle::refreshRuleMenu);
    refreshRuleMenu();

    trayIcon_->setContextMenu(menu_);
    connect(trayIcon_, &QSystemTrayIcon::activated, this, &TrayLifecycle::onActivated);
    trayIcon_->show();
}

void TrayLifecycle::refreshRuleMenu() {
    if (!ruleMenu_) return;
    ruleMenu_->clear();
    const std::vector<RuleItem> items = actions_.listRules ? actions_.listRules() : std::vector<RuleItem>{};
    if (items.empty()) {
        QAction* empty = ruleMenu_->addAction(
            QCoreApplication::translate("MainWindow", "No saved rules"));
        empty->setObjectName(QStringLiteral("trayNoRulesAction"));
        empty->setEnabled(false);
        return;
    }
    auto* group = new QActionGroup(ruleMenu_);
    group->setExclusive(true);
    for (const RuleItem& item : items) {
        QAction* action = ruleMenu_->addAction(item.name);
        action->setCheckable(true);
        action->setChecked(item.selected);
        action->setData(item.row);
        group->addAction(action);
        const int row = item.row;
        connect(action, &QAction::triggered, this, [this, row] {
            if (actions_.onSelectRule) actions_.onSelectRule(row);
        });
    }
}

void TrayLifecycle::onActivated(int reason) {
    if (reason == QSystemTrayIcon::Trigger || reason == QSystemTrayIcon::DoubleClick) {
        if (window_->isVisible()) {
            window_->hide();
        } else {
            window_->showNormal();
            window_->activateWindow();
        }
    }
}

void TrayLifecycle::setRunning(bool running, unsigned short port) {
    if (!trayIcon_) return;
    if (running) {
        trayIcon_->setIcon(createStatusIcon(QColor(34, 139, 34)));
        trayIcon_->setToolTip(QCoreApplication::translate("MainWindow", "9NS - Running (Port %1)").arg(port));
    } else {
        trayIcon_->setIcon(createStatusIcon(Qt::gray));
        trayIcon_->setToolTip(QCoreApplication::translate("MainWindow", "9NS - Stopped"));
    }
}

void TrayLifecycle::showNormal() {
    window_->showNormal();
}

void TrayLifecycle::onToggleEngine() {
    actions_.onToggleEngine();
}

void TrayLifecycle::onFlushCache() {
    actions_.onFlushCache();
}

void TrayLifecycle::onQuit() {
    actions_.onQuit();
}
