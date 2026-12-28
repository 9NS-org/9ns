#pragma once

#include <QByteArray>
#include <QImage>
#include <QPixmap>
#include <QString>
#include <cstdint>
#include <optional>
#include <vector>

namespace QrCode {


struct Symbol {
    int version = 0;
    int size = 0;
    int mask = 0;
    std::vector<uint8_t> modules;

    [[nodiscard]] bool isDark(int x, int y) const {
        if (x < 0 || y < 0 || x >= size || y >= size) return false;
        const size_t index = static_cast<size_t>(y) * static_cast<size_t>(size) +
                              static_cast<size_t>(x);
        return modules[index] != 0;
    }
};

std::optional<Symbol> encodeSymbol(const QByteArray& data);
QImage encode(const QString& text, int sizePx, int quietZone = 4);
QPixmap encodePixmap(const QString& text, int sizePx, int quietZone = 4);

}
