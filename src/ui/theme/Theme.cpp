#include "ui/theme/Theme.h"
#ifdef _WIN32
#include <windows.h>
#endif
#include <QApplication>
#include <QFont>
#include <QGuiApplication>
#include <QPalette>
#include <QStyle>
#include <QWidget>
namespace Theme {
namespace {
const QColor kTextMuted(100, 116, 139);   // slate 500
const QColor kSuccess(22, 163, 74);
const QColor kWarning(217, 119, 6);
const QColor kDanger(220, 38, 38);

QColor paletteColor(QPalette::ColorRole role) {
    return QGuiApplication::palette().color(role);
}

}

QFont uiFont() {
#ifdef _WIN32
    QFont font(QStringLiteral("Segoe UI"));
#else
    QFont font(QStringLiteral("Sans Serif"));
#endif
    font.setPointSize(9);
    return font;
}

QFont titleFont() {
    QFont font = uiFont();
    font.setBold(true);
    return font;
}

QFont monoFont() {
#ifdef _WIN32
    QFont font(QStringLiteral("Consolas"));
#else
    QFont font(QStringLiteral("Monospace"));
#endif
    font.setPointSize(9);
    return font;
}

int spacingSmall() { return 4; }
int spacingNormal() { return 8; }
int spacingLarge() { return 16; }
int sidebarWidth() { return 184; }

QColor textMuted() { return isHighContrast() ? paletteColor(QPalette::PlaceholderText) : kTextMuted; }
QColor success() { return kSuccess; }
QColor warning() { return kWarning; }
QColor danger() { return kDanger; }

bool isHighContrast() {
#ifdef _WIN32
    HIGHCONTRASTW hc{};
    hc.cbSize = sizeof(hc);
    if (!SystemParametersInfoW(SPI_GETHIGHCONTRAST, sizeof(hc), &hc, 0)) {
        return false;
    }
    return (hc.dwFlags & HCF_HIGHCONTRASTON) != 0;
#else
    return qEnvironmentVariableIsSet("NS9_HIGH_CONTRAST");
#endif
}

void setState(QWidget* widget, const QString& state) {
    if (widget->property("uiState").toString() == state) return;
    widget->setProperty("uiState", state);
    // Qt doesn't reevaluate dynamic-property selectors on its own.
    widget->style()->unpolish(widget);
    widget->style()->polish(widget);
    widget->updateGeometry();
    widget->update();
}

QString applicationStyleSheet() {
    if (isHighContrast()) {
        return QString();
    }
    return QStringLiteral(R"(
        QMainWindow {
            background-color: #F8FAFC;
            font-family: "Segoe UI", system-ui, sans-serif;
            font-size: 13px;
            color: #1E293B;
        }
        QMenuBar {
            background-color: #FFFFFF;
            border-bottom: 1px solid #E2E8F0;
            padding: 4px 6px;
            font-size: 13px;
            color: #334155;
        }
        QMenuBar::item:selected { background-color: #F1F5F9; color: #0F172A; }
        QMenu {
            background-color: #FFFFFF;
            border: 1px solid #E2E8F0;
            padding: 4px;
            color: #1E293B;
        }
        QMenu::item { padding: 6px 20px; border-radius: 4px; }
        QMenu::item:selected { background-color: #F0FDFA; color: #0F766E; }
        QGroupBox {
            font-weight: bold;
            font-size: 13px;
            color: #1E293B;
            border: 1px solid #E2E8F0;
            border-radius: 8px;
            margin-top: 12px;
            padding: 14px;
            background-color: #FFFFFF;
        }
        QGroupBox::title {
            subcontrol-origin: margin;
            left: 12px;
            padding: 0 6px;
            background-color: #FFFFFF;
        }
        QPushButton {
            border-radius: 6px;
            border: 1px solid #CBD5E1;
            background-color: #FFFFFF;
            padding: 6px 14px;
            font-weight: 500;
            font-size: 13px;
            color: #334155;
        }
        QPushButton:hover { background-color: #F8FAFC; border-color: #94A3B8; color: #0F172A; }
        QPushButton:pressed { background-color: #F1F5F9; }
        QPushButton:disabled {
            background-color: #F1F5F9;
            color: #94A3B8;
            border-color: #E2E8F0;
        }
        QLineEdit, QComboBox, QSpinBox {
            border: 1px solid #CBD5E1;
            border-radius: 6px;
            padding: 5px 10px;
            font-size: 13px;
            background-color: #FFFFFF;
            color: #1E293B;
            selection-background-color: #0D9488;
        }
        QSpinBox::up-button, QSpinBox::down-button,
        QDoubleSpinBox::up-button, QDoubleSpinBox::down-button {
            width: 0;
            height: 0;
            border: none;
        }
        QLineEdit:focus, QComboBox:focus, QSpinBox:focus { border-color: #0D9488; }
        QLineEdit:disabled, QComboBox:disabled, QSpinBox:disabled {
            background-color: #F1F5F9;
            color: #94A3B8;
        }
        QCheckBox, QRadioButton { color: #334155; font-size: 13px; spacing: 8px; }
        QTableView {
            background-color: #FFFFFF;
            border: 1px solid #E2E8F0;
            border-radius: 8px;
            gridline-color: #F1F5F9;
            selection-background-color: #CCFBF1;
            selection-color: #134E4A;
            font-size: 12px;
        }
        QTableView::item { padding: 4px 8px; }
        QHeaderView::section {
            background-color: #F8FAFC;
            color: #475569;
            border: none;
            border-bottom: 2px solid #0D9488;
            padding: 6px 8px;
            font-weight: bold;
            font-size: 12px;
        }
        QPlainTextEdit, QTextEdit {
            background-color: #0F172A;
            color: #E2E8F0;
            border: 1px solid #1E293B;
            border-radius: 8px;
            font-family: "Consolas", monospace;
            font-size: 12px;
        }
        QTabWidget::pane { border: none; background-color: transparent; }
        #mainPages QTabBar::tab {
            background: transparent; color: #475569; font-size: 13px;
            font-weight: 600; padding: 9px 16px; border-bottom: 2px solid transparent;
        }
        #mainPages QTabBar::tab:hover { background: #EDF4F5; }
        #mainPages QTabBar::tab:selected { color: #0F766E; border-bottom-color: #0D9488; }
        #mainPages QTabBar::tab:focus { background: #CCFBF1; }
        #headerCard, #sidebarPanel, #queryMetrics, #queryEmptyState {
            background: white; border: 1px solid #DCE4EC; border-radius: 10px;
        }
        #brandTitle { color: #0B1530; font-size: 20px; font-weight: bold; }
        #brandVersion, #saveStatus { color: #526379; font-size: 12px; }
        #saveStatus[uiState="dirty"] { color: #92400E; font-weight: 600; }
        #saveStatus[uiState="blocked"] { color: #B91C1C; font-weight: 600; }
        #engineStatus {
            color: #475569; background: #F1F5F9; border-radius: 7px;
            padding: 7px 12px; font-weight: 600; font-size: 13px;
        }
        #engineStatus[uiState="system"] { background: #DDF8EE; color: #065F46; }
        #engineStatus[uiState="manual"] { background: #FEF3C7; color: #92400E; }
        #engineStatus[uiState="active"] { background: #EAF2FF; color: #1D4ED8; }
        #headerCard QPushButton { padding: 9px 16px; }
        #engineToggle { font-weight: 600; color: white; background: #0F766E; border-color: #0F766E; }
        #engineToggle:hover { background: #115E59; }
        #engineToggle[uiState="running"] { color: #991B1B; background: #FEF2F2; border-color: #FECACA; }
        #engineToggle[uiState="running"]:hover { background: #FEE2E2; }
        #headerCard QPushButton:focus, #mainPages QPushButton:focus { border-color: #0369A1; }
        #sidebar { border: none; background: transparent; font-size: 14px; font-weight: 600; }
        #sidebar::item { border: 1px solid transparent; padding: 10px; }
        #sidebar[uiState="icons"]::item { padding: 10px 6px; }
        #sidebar::item:selected { background: #D9F5F0; color: #115E59; }
        #sidebar:focus::item:selected { border-color: #0F766E; }
        #sidebarPanel QPushButton { background: transparent; border-color: transparent; padding: 9px 10px; }
        #sidebarPanel QPushButton[uiState="labels"] { text-align: left; }
        #sidebarPanel QPushButton:hover { background: #F1F5F9; }
        #sidebarPanel QPushButton:focus { border-color: #0F766E; }
        #sidebarPanel #sidebarToggle { background: #F1F5F9; color: #475569; }
        #sidebarPanel #sidebarToggle:hover { background: #E2E8F0; }
        #queryMetrics QLabel { font-size: 22px; color: #14253E; font-weight: 600; }
        #queryMetrics #metricCaption { font-size: 12px; color: #526379; font-weight: 500; }
        #queryMetrics #cacheHitRate { color: #0F766E; }
        #metricDivider { border: none; background: #E2E8F0; max-width: 1px; }
        #queryEmptyTitle { font-size: 17px; font-weight: 600; color: #14253E; }
        #queryEmptyHint { font-size: 13px; color: #526379; }
        #queryTable { alternate-background-color: #F6F9FC; color: #1E293B; }
        #queryTable QHeaderView::section { border-bottom: 1px solid #CBD5E1; }
        QStatusBar { background: white; border-top: 1px solid #E2E8F0; padding: 4px 12px; }
        QStatusBar::item { border: none; }
        #forwardProxyStatus { color: #475569; padding: 0 8px; }
        QListWidget {
            background-color: #FFFFFF;
            border: 1px solid #E2E8F0;
            border-radius: 8px;
        }
        QListWidget::item { padding: 10px 12px; border-radius: 6px; color: #334155; }
        QListWidget::item:hover { background-color: #F1F5F9; }
        QListWidget::item:selected { background-color: #0D9488; color: #FFFFFF; }
        QScrollBar:vertical {
            background: transparent;
            width: 10px;
            margin: 0;
        }
        QScrollBar::handle:vertical {
            background: #CBD5E1;
            border-radius: 5px;
            min-height: 30px;
        }
        QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical { height: 0; }
        QScrollBar:horizontal {
            background: transparent;
            height: 10px;
            margin: 0;
        }
        QScrollBar::handle:horizontal {
            background: #CBD5E1;
            border-radius: 5px;
            min-width: 30px;
        }
        QScrollBar::add-line:horizontal, QScrollBar::sub-line:horizontal { width: 0; }
        QToolTip {
            background-color: #0F172A;
            color: #F8FAFC;
            border: 1px solid #1E293B;
            padding: 4px 8px;
        }
    )");
}

void apply(QApplication& app) {
    app.setFont(uiFont());
    app.setStyleSheet(applicationStyleSheet());
}

} 
