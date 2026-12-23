#pragma once
#include <QColor>
#include <QFont>
#include <QString>
class QApplication;
class QWidget;
namespace Theme {

QFont uiFont();
QFont titleFont();
QFont monoFont();

int spacingSmall();
int spacingNormal();
int spacingLarge();
int sidebarWidth();

QColor textMuted();
QColor success();
QColor warning();
QColor danger();

bool isHighContrast();
void setState(QWidget* widget, const QString& state);

QString applicationStyleSheet();

void apply(QApplication& app);

}
