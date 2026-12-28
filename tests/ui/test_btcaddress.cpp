#include <QtTest/QtTest>

#include <cstdint>
#include <memory>

#include <QClipboard>
#include <QColor>
#include <QGuiApplication>
#include <QImage>
#include <QLabel>
#include <QPushButton>

#include "ui/widgets/Donate.h"
#include "ui/widgets/QrCode.h"

class TestBtcAddress : public QObject {
    Q_OBJECT

private slots:
    void uriUsesBip21();
    void qrCodeMatchesReferenceMatrix();
    void qrCodeRendersExactModuleGrid();
    void addressSectionShowsQrAndCopiesAddress();
};

void TestBtcAddress::uriUsesBip21() {
    QCOMPARE(Donate::btcUri(), QStringLiteral("bitcoin:bc1qe0fg8qsc6n7ffke22qz38727e0nxnersq0en2u"));
}

void TestBtcAddress::qrCodeMatchesReferenceMatrix() {
    const std::optional<QrCode::Symbol> symbol = QrCode::encodeSymbol(Donate::btcUri().toUtf8());
    QVERIFY(symbol.has_value());
    QCOMPARE(symbol->size, 33);
    QCOMPARE(symbol->mask, 2);
    QCOMPARE(symbol->modules.size(), static_cast<std::size_t>(33 * 33));
    std::uint64_t hash = 1469598103934665603ULL;
    for (const bool dark : symbol->modules) {
        hash ^= dark ? 1u : 0u;
        hash *= 1099511628211ULL;
    }
    QCOMPARE(hash, 6763197537299493212ULL);
}

void TestBtcAddress::qrCodeRendersExactModuleGrid() {
    const std::optional<QrCode::Symbol> symbol = QrCode::encodeSymbol(Donate::btcUri().toUtf8());
    QVERIFY(symbol.has_value());
    const QImage image = QrCode::encode(Donate::btcUri(), 192);
    QVERIFY(!image.isNull());
    QCOMPARE(image.width(), image.height());

    constexpr int kQuietZone = 4;
    const int totalModules = symbol->size + kQuietZone * 2;
    QCOMPARE(image.width() % totalModules, 0);
    const int scale = image.width() / totalModules;
    QVERIFY(scale >= 1);
    for (int i = 0; i < image.width(); ++i) {
        QCOMPARE(image.pixelColor(i, 0), QColor(Qt::white));
        QCOMPARE(image.pixelColor(i, image.height() - 1), QColor(Qt::white));
        QCOMPARE(image.pixelColor(0, i), QColor(Qt::white));
        QCOMPARE(image.pixelColor(image.width() - 1, i), QColor(Qt::white));
    }

    int mismatches = 0;
    for (int y = 0; y < symbol->size; ++y) {
        for (int x = 0; x < symbol->size; ++x) {
            const QColor color =
                image.pixelColor((x + kQuietZone) * scale + scale / 2, (y + kQuietZone) * scale + scale / 2);
            const bool expectedDark = symbol->isDark(x, y);
            if ((color == QColor(Qt::black)) != expectedDark) {
                ++mismatches;
            }
        }
    }
    QCOMPARE(mismatches, 0);
}

void TestBtcAddress::addressSectionShowsQrAndCopiesAddress() {
    std::unique_ptr<QWidget> section(Donate::createBtcAddressSection(nullptr));
    QVERIFY(section != nullptr);

    auto* qrLabel = section->findChild<QLabel*>(QStringLiteral("btcQrCode"));
    QVERIFY(qrLabel != nullptr);
    QVERIFY(!qrLabel->pixmap().isNull());
    QCOMPARE(qrLabel->pixmap().width(), qrLabel->pixmap().height());

    auto* addressLabel = section->findChild<QLabel*>(QStringLiteral("btcAddress"));
    QVERIFY(addressLabel != nullptr);
    QCOMPARE(addressLabel->text(), QString::fromLatin1(Donate::kBtcAddress));

    auto* statusLabel = section->findChild<QLabel*>(QStringLiteral("btcCopyStatus"));
    QVERIFY(statusLabel != nullptr);
    QCOMPARE(statusLabel->text(), QString());

    auto* copyButton = section->findChild<QPushButton*>(QStringLiteral("btcCopyAddress"));
    QVERIFY(copyButton != nullptr);
    QCOMPARE(copyButton->text(), QStringLiteral("Copy Address"));

    QGuiApplication::clipboard()->clear();
    copyButton->click();
    QCOMPARE(QGuiApplication::clipboard()->text(), QString::fromLatin1(Donate::kBtcAddress));
    QCOMPARE(statusLabel->text(), QStringLiteral("Address copied to clipboard."));
}

QTEST_MAIN(TestBtcAddress)
#include "test_btcaddress.moc"
