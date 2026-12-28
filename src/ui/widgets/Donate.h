#pragma once
#include <QPixmap>
#include <QString>
class QWidget;
namespace Donate {
inline constexpr char kBtcAddress[] = "bc1qe0fg8qsc6n7ffke22qz38727e0nxnersq0en2u";
QString btcUri();
QPixmap btcQrCode(int sizePx = 192);
QWidget* createBtcAddressSection(QWidget* parent);
void showDialog(QWidget* parent);
}
