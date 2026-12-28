#include "ui/widgets/QrCode.h"
#include <algorithm>
#include <array>
#include <iterator>
#include <utility>

namespace QrCode {

namespace {
struct VersionSpec {
    int totalCodewords;
    int eccCodewordsPerBlock;
    int blocks;
};

constexpr VersionSpec kVersionSpecs[] = {
    {26, 10, 1},
    {44, 16, 1},
    {70, 26, 1},
    {100, 18, 2},
    {134, 24, 2},
    {172, 16, 4},
    {196, 18, 4},
    {242, 22, 4},
    {292, 22, 5},
    {346, 26, 5},
};

constexpr int kMaxVersion = static_cast<int>(std::size(kVersionSpecs));
// Two-bit format indicator for error-correction level M.
constexpr uint32_t kEccLevelM = 0;

const std::vector<std::vector<int>>& alignmentPositions() {
    static const std::vector<std::vector<int>> positions = {
        {},
        {6, 18},
        {6, 22},
        {6, 26},
        {6, 30},
        {6, 34},
        {6, 22, 38},
        {6, 24, 42},
        {6, 26, 46},
        {6, 28, 50},
    };
    return positions;
}

struct GfTables {
    std::array<uint8_t, 512> exp{};
    std::array<uint8_t, 256> log{};

    GfTables() {
        uint16_t value = 1;
        for (int i = 0; i < 255; ++i) {
            exp[static_cast<size_t>(i)] = static_cast<uint8_t>(value);
            log[value] = static_cast<uint8_t>(i);
            value <<= 1;
            if ((value & 0x100) != 0) value ^= 0x11D;
        }
        for (int i = 255; i < 512; ++i) {
            exp[static_cast<size_t>(i)] = exp[static_cast<size_t>(i - 255)];
        }
    }
};

const GfTables& gf() {
    static const GfTables tables;
    return tables;
}

uint8_t gfMul(uint8_t a, uint8_t b) {
    if (a == 0 || b == 0) return 0;
    const GfTables& tables = gf();
    const int sum = static_cast<int>(tables.log[a]) + static_cast<int>(tables.log[b]);
    return tables.exp[static_cast<size_t>(sum)];
}

std::vector<uint8_t> rsDivisor(int degree) {
    std::vector<uint8_t> result(static_cast<size_t>(degree), 0);
    result[static_cast<size_t>(degree - 1)] = 1;
    uint8_t root = 1;
    for (int i = 0; i < degree; ++i) {
        for (int j = 0; j < degree; ++j) {
            const size_t index = static_cast<size_t>(j);
            result[index] = gfMul(result[index], root);
            if (j + 1 < degree) {
                result[index] ^= result[static_cast<size_t>(j + 1)];
            }
        }
        root = gfMul(root, 0x02);
    }
    return result;
}

std::vector<uint8_t> rsRemainder(const std::vector<uint8_t>& data,
                                   const std::vector<uint8_t>& divisor) {
    std::vector<uint8_t> result(divisor.size(), 0);
    for (const uint8_t byte : data) {
        const uint8_t factor = static_cast<uint8_t>(byte ^ result.front());
        result.erase(result.begin());
        result.push_back(0);
        for (size_t i = 0; i < divisor.size(); ++i) {
            result[i] ^= gfMul(divisor[i], factor);
        }
    }
    return result;
}

int dataCodewordsFor(int version) {
    const VersionSpec& spec = kVersionSpecs[version - 1];
    return spec.totalCodewords - spec.eccCodewordsPerBlock * spec.blocks;
}

void appendBits(std::vector<uint8_t>& bits, uint32_t value, int length) {
    for (int i = length - 1; i >= 0; --i) {
        bits.push_back(static_cast<uint8_t>((value >> i) & 1U));
    }
}

int maskBit(int mask, int x, int y) {
    switch (mask) {
        case 0: return (x + y) % 2 == 0;
        case 1: return y % 2 == 0;
        case 2: return x % 3 == 0;
        case 3: return (x + y) % 3 == 0;
        case 4: return (y / 2 + x / 3) % 2 == 0;
        case 5: return ((x * y) % 2) + ((x * y) % 3) == 0;
        case 6: return (((x * y) % 2) + ((x * y) % 3)) % 2 == 0;
        default: return (((x * y) % 3) + ((x + y) % 2)) % 2 == 0;
    }
}

int penaltyScore(const std::vector<uint8_t>& modules, int size) {
    const auto at = [&](int x, int y) -> uint8_t {
        return modules[static_cast<size_t>(y) * static_cast<size_t>(size) +
                        static_cast<size_t>(x)];
    };

    int penalty = 0;

    // Rule 1: runs of five or more modules of the same colour.
    for (int y = 0; y < size; ++y) {
        int run = 1;
        for (int x = 1; x < size; ++x) {
            if (at(x, y) == at(x - 1, y)) {
                ++run;
            } else {
                if (run >= 5) penalty += run - 2;
                run = 1;
            }
        }
        if (run >= 5) penalty += run - 2;
    }
    for (int x = 0; x < size; ++x) {
        int run = 1;
        for (int y = 1; y < size; ++y) {
            if (at(x, y) == at(x, y - 1)) {
                ++run;
            } else {
                if (run >= 5) penalty += run - 2;
                run = 1;
            }
        }
        if (run >= 5) penalty += run - 2;
    }

    for (int y = 0; y + 1 < size; ++y) {
        for (int x = 0; x + 1 < size; ++x) {
            const uint8_t color = at(x, y);
            if (color == at(x + 1, y) && color == at(x, y + 1) && color == at(x + 1, y + 1)) {
                penalty += 3;
            }
        }
    }

    static constexpr uint8_t kPattern1[11] = {1, 0, 1, 1, 1, 0, 1, 0, 0, 0, 0};
    static constexpr uint8_t kPattern2[11] = {0, 0, 0, 0, 1, 0, 1, 1, 1, 0, 1};
    for (int y = 0; y < size; ++y) {
        for (int x = 0; x + 11 <= size; ++x) {
            bool pattern1 = true;
            bool pattern2 = true;
            for (int i = 0; i < 11; ++i) {
                const uint8_t value = at(x + i, y);
                pattern1 = pattern1 && value == kPattern1[i];
                pattern2 = pattern2 && value == kPattern2[i];
            }
            if (pattern1 || pattern2) penalty += 40;
        }
    }
    for (int x = 0; x < size; ++x) {
        for (int y = 0; y + 11 <= size; ++y) {
            bool pattern1 = true;
            bool pattern2 = true;
            for (int i = 0; i < 11; ++i) {
                const uint8_t value = at(x, y + i);
                pattern1 = pattern1 && value == kPattern1[i];
                pattern2 = pattern2 && value == kPattern2[i];
            }
            if (pattern1 || pattern2) penalty += 40;
        }
    }

    // Rule 4: deviation from a 50% dark-module ratio.
    int dark = 0;
    for (const uint8_t module : modules) dark += module != 0 ? 1 : 0;
    const int total = size * size;
    const int deviation = std::abs(100 * dark - 50 * total);
    penalty += (deviation / (5 * total)) * 10;

    return penalty;
}

}  // namespace

std::optional<Symbol> encodeSymbol(const QByteArray& data) {
    const int length = static_cast<int>(data.size());
    int version = 0;
    for (int candidate = 1; candidate <= kMaxVersion; ++candidate) {
        const int countBits = candidate < 10 ? 8 : 16;
        const int capacityBits = dataCodewordsFor(candidate) * 8;
        const int neededBits = 4 + countBits + length * 8;
        if (neededBits <= capacityBits) {
            version = candidate;
            break;
        }
    }
    if (version == 0) return std::nullopt;

    const int countBits = version < 10 ? 8 : 16;
    const int dataCount = dataCodewordsFor(version);
    const int capacityBits = dataCount * 8;

    std::vector<uint8_t> bits;
    appendBits(bits, 0x4, 4);
    appendBits(bits, static_cast<uint32_t>(length), countBits);
    for (const char byte : data) {
        appendBits(bits, static_cast<uint8_t>(byte), 8);
    }
    const int terminatorBits = std::min(4, capacityBits - static_cast<int>(bits.size()));
    for (int i = 0; i < terminatorBits; ++i) appendBits(bits, 0, 1);
    while (bits.size() % 8 != 0) appendBits(bits, 0, 1);
    static constexpr uint8_t kPadBytes[] = {0xEC, 0x11};
    for (int i = 0; static_cast<int>(bits.size()) < capacityBits; ++i) {
        appendBits(bits, kPadBytes[i % 2], 8);
    }

    std::vector<uint8_t> dataCodewords;
    dataCodewords.reserve(static_cast<size_t>(dataCount));
    for (size_t i = 0; i < bits.size(); i += 8) {
        uint8_t value = 0;
        for (size_t j = 0; j < 8; ++j) {
            value = static_cast<uint8_t>((value << 1) | bits[i + j]);
        }
        dataCodewords.push_back(value);
    }

    const VersionSpec& spec = kVersionSpecs[version - 1];
    const int numBlocks = spec.blocks;
    const int eccLength = spec.eccCodewordsPerBlock;
    const int shortBlockLength = dataCount / numBlocks;
    const int numLongBlocks = dataCount % numBlocks;
    const int numShortBlocks = numBlocks - numLongBlocks;
    const std::vector<uint8_t> divisor = rsDivisor(eccLength);

    std::vector<std::vector<uint8_t>> dataBlocks;
    std::vector<std::vector<uint8_t>> eccBlocks;
    dataBlocks.reserve(static_cast<size_t>(numBlocks));
    eccBlocks.reserve(static_cast<size_t>(numBlocks));
    size_t offset = 0;
    for (int block = 0; block < numBlocks; ++block) {
        const int blockLength = shortBlockLength + (block >= numShortBlocks ? 1 : 0);
        dataBlocks.emplace_back(
            dataCodewords.begin() + static_cast<std::ptrdiff_t>(offset),
            dataCodewords.begin() + static_cast<std::ptrdiff_t>(offset + static_cast<size_t>(blockLength)));
        offset += static_cast<size_t>(blockLength);
        eccBlocks.push_back(rsRemainder(dataBlocks.back(), divisor));
    }

    std::vector<uint8_t> codewords;
    codewords.reserve(static_cast<size_t>(spec.totalCodewords));
    const int longestDataBlock = shortBlockLength + (numLongBlocks > 0 ? 1 : 0);
    for (int i = 0; i < longestDataBlock; ++i) {
        for (const auto& block : dataBlocks) {
            if (i < static_cast<int>(block.size())) {
                codewords.push_back(block[static_cast<size_t>(i)]);
            }
        }
    }
    for (int i = 0; i < eccLength; ++i) {
        for (const auto& block : eccBlocks) {
            codewords.push_back(block[static_cast<size_t>(i)]);
        }
    }

    const int size = 17 + 4 * version;
    const size_t totalModules = static_cast<size_t>(size) * static_cast<size_t>(size);
    std::vector<uint8_t> modules(totalModules, 0);
    std::vector<uint8_t> function(totalModules, 0);
    const auto indexOf = [size](int x, int y) -> size_t {
        return static_cast<size_t>(y) * static_cast<size_t>(size) + static_cast<size_t>(x);
    };
    const auto setFunction = [&](int x, int y, bool dark) {
        if (x < 0 || y < 0 || x >= size || y >= size) return;
        const size_t index = indexOf(x, y);
        modules[index] = dark ? 1 : 0;
        function[index] = 1;
    };

    // Finder patterns and the separators around them.
    const int finderCenters[3][2] = {{3, 3}, {size - 4, 3}, {3, size - 4}};
    for (const auto& center : finderCenters) {
        for (int dy = -4; dy <= 4; ++dy) {
            for (int dx = -4; dx <= 4; ++dx) {
                const int distance = std::max(std::abs(dx), std::abs(dy));
                const bool dark = distance != 2 && distance != 4;
                setFunction(center[0] + dx, center[1] + dy, dark);
            }
        }
    }

    for (int i = 0; i < size; ++i) {
        if (function[indexOf(i, 6)] == 0) setFunction(i, 6, i % 2 == 0);
        if (function[indexOf(6, i)] == 0) setFunction(6, i, i % 2 == 0);
    }

    const std::vector<int>& positions = alignmentPositions()[static_cast<size_t>(version - 1)];
    for (size_t i = 0; i < positions.size(); ++i) {
        for (size_t j = 0; j < positions.size(); ++j) {
            const bool corner = (i == 0 && j == 0) ||
                                 (i == 0 && j == positions.size() - 1) ||
                                 (i == positions.size() - 1 && j == 0);
            if (corner) continue;
            for (int dy = -2; dy <= 2; ++dy) {
                for (int dx = -2; dx <= 2; ++dx) {
                    const int distance = std::max(std::abs(dx), std::abs(dy));
                    setFunction(positions[i] + dx, positions[j] + dy, distance != 1);
                }
            }
        }
    }

    for (int i = 0; i <= 8; ++i) {
        if (function[indexOf(8, i)] == 0) setFunction(8, i, false);
        if (function[indexOf(i, 8)] == 0) setFunction(i, 8, false);
    }
    for (int i = 0; i < 8; ++i) {
        if (function[indexOf(size - 1 - i, 8)] == 0) setFunction(size - 1 - i, 8, false);
        if (function[indexOf(8, size - 1 - i)] == 0) setFunction(8, size - 1 - i, false);
    }
    setFunction(8, size - 8, true);

    if (version >= 7) {
        uint32_t remainder = static_cast<uint32_t>(version);
        for (int i = 0; i < 12; ++i) {
            remainder = (remainder << 1) ^ ((remainder >> 11) * 0x1F25U);
        }
        const uint32_t versionBits = (static_cast<uint32_t>(version) << 12) | remainder;
        for (int i = 0; i < 18; ++i) {
            const bool dark = ((versionBits >> i) & 1U) != 0;
            const int a = size - 11 + i % 3;
            const int b = i / 3;
            setFunction(a, b, dark);
            setFunction(b, a, dark);
        }
    }

    const int dataBitsCount = static_cast<int>(codewords.size()) * 8;
    int bitIndex = 0;
    for (int right = size - 1; right >= 1; right -= 2) {
        if (right == 6) right = 5;
        for (int vertical = 0; vertical < size; ++vertical) {
            for (int j = 0; j < 2; ++j) {
                const int x = right - j;
                const bool upward = ((right + 1) & 2) == 0;
                const int y = upward ? size - 1 - vertical : vertical;
                const size_t index = indexOf(x, y);
                if (function[index] != 0 || bitIndex >= dataBitsCount) continue;
                const uint8_t codeword = codewords[static_cast<size_t>(bitIndex / 8)];
                const bool dark = ((codeword >> (7 - (bitIndex % 8))) & 1U) != 0;
                modules[index] = dark ? 1 : 0;
                ++bitIndex;
            }
        }
    }

    const auto applyFormatBits = [&](std::vector<uint8_t>& target, int mask) {
        const uint32_t data = (kEccLevelM << 3) | static_cast<uint32_t>(mask);
        uint32_t remainder = data;
        for (int i = 0; i < 10; ++i) {
            remainder = (remainder << 1) ^ ((remainder >> 9) * 0x537U);
        }
        const uint32_t formatBits = ((data << 10) | remainder) ^ 0x5412U;
        const auto set = [&](int x, int y, bool dark) {
            target[indexOf(x, y)] = dark ? 1 : 0;
        };
        for (int i = 0; i <= 5; ++i) set(8, i, ((formatBits >> i) & 1U) != 0);
        set(8, 7, ((formatBits >> 6) & 1U) != 0);
        set(8, 8, ((formatBits >> 7) & 1U) != 0);
        set(7, 8, ((formatBits >> 8) & 1U) != 0);
        for (int i = 9; i < 15; ++i) set(14 - i, 8, ((formatBits >> i) & 1U) != 0);
        for (int i = 0; i < 8; ++i) set(size - 1 - i, 8, ((formatBits >> i) & 1U) != 0);
        for (int i = 8; i < 15; ++i) set(8, size - 15 + i, ((formatBits >> i) & 1U) != 0);
        set(8, size - 8, true);
    };

    int bestMask = 0;
    int bestPenalty = -1;
    std::vector<uint8_t> bestModules;
    for (int mask = 0; mask < 8; ++mask) {
        std::vector<uint8_t> candidate = modules;
        for (int y = 0; y < size; ++y) {
            for (int x = 0; x < size; ++x) {
                const size_t index = indexOf(x, y);
                if (function[index] != 0) continue;
                if (maskBit(mask, x, y)) candidate[index] ^= 1;
            }
        }
        applyFormatBits(candidate, mask);
        const int penalty = penaltyScore(candidate, size);
        if (bestPenalty < 0 || penalty < bestPenalty) {
            bestPenalty = penalty;
            bestMask = mask;
            bestModules = std::move(candidate);
        }
    }

    Symbol result;
    result.version = version;
    result.size = size;
    result.mask = bestMask;
    result.modules = std::move(bestModules);
    return result;
}

QImage encode(const QString& text, int sizePx, int quietZone) {
    const auto symbol = encodeSymbol(text.toUtf8());
    if (!symbol) return {};

    const int margin = std::max(0, quietZone);
    const int totalModules = symbol->size + 2 * margin;
    const int scale = sizePx > 0 ? std::max(1, sizePx / totalModules) : 1;
    const int imageSize = totalModules * scale;

    QImage image(imageSize, imageSize, QImage::Format_RGB32);
    image.fill(Qt::white);
    const QRgb black = qRgb(0, 0, 0);
    for (int y = 0; y < symbol->size; ++y) {
        for (int x = 0; x < symbol->size; ++x) {
            if (!symbol->isDark(x, y)) continue;
            const int left = (x + margin) * scale;
            for (int dy = 0; dy < scale; ++dy) {
                QRgb* line = reinterpret_cast<QRgb*>(image.scanLine((y + margin) * scale + dy));
                for (int dx = 0; dx < scale; ++dx) line[left + dx] = black;
            }
        }
    }
    return image;
}

QPixmap encodePixmap(const QString& text, int sizePx, int quietZone) {
    return QPixmap::fromImage(encode(text, sizePx, quietZone));
}

}
