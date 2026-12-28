#include <QtTest/QtTest>

#include <QApplication>
#include <QClipboard>
#include <QColor>
#include <QComboBox>
#include <QGuiApplication>
#include <QHeaderView>
#include <QLineEdit>
#include <QMenu>
#include <QProgressBar>
#include <QPushButton>
#include <QSignalSpy>
#include <QSemaphore>
#include <QStyleOptionViewItem>
#include <QTableWidget>
#include <QTimer>

#include <atomic>
#include <cstdint>
#include <memory>

#include "PublicResolverFixtures.h"
#include "ui/dialogs/PublicResolversDialog.h"
#include "ui/widgets/HelpButton.h"
#include "web/PublicResolverCatalog.h"

using namespace publicResolverFixtures;

namespace {

PublicResolversDialog::Services services(const std::vector<PublicDnsItem>& entries,
                                         std::atomic<int>& probes, QStringList& warnings,
                                         const QString& poolName = QStringLiteral("public-pool")) {
    PublicResolversDialog::Services result;
    result.load = [entries](bool, std::string&) { return entries; };
    result.probe = [&probes](const UpstreamConfig&, uint32_t& rtt, std::string&) {
        ++probes;
        rtt = 7;
        return true;
    };
    result.notice = [&warnings](const QString&, const QString& text, bool warning) {
        if (warning) warnings.push_back(text);
    };
    result.poolName = [poolName](QString& out) { out = poolName; return true; };
    return result;
}

void selectRows(QTableWidget* table, int first, int last) {
    table->clearSelection();
    table->setRangeSelected(QTableWidgetSelectionRange(first, 0, last, table->columnCount() - 1), true);
}

void clickNameCheckbox(QTableWidget* table, int row) {
    auto* name = table->item(row, 0);
    QStyleOptionViewItem option;
    option.initFrom(table);
    option.rect = table->visualItemRect(name);
    option.features = QStyleOptionViewItem::HasCheckIndicator | QStyleOptionViewItem::HasDisplay;
    option.checkState = name->checkState();
    const auto indicator = table->style()->subElementRect(QStyle::SE_ItemViewItemCheckIndicator, &option, table);
    QVERIFY(indicator.isValid());
    QTest::mouseClick(table->viewport(), Qt::LeftButton, Qt::NoModifier, indicator.center());
}

struct MenuCapture {
    QString objectName;
    QStringList entries;
    QStringList disabled;
};

MenuCapture openContextMenu(QWidget& owner, QTableWidget* view, const QPoint& pos, const QString& choose) {
    MenuCapture capture;
    QTimer::singleShot(0, &owner, [&] {
        auto* menu = qobject_cast<QMenu*>(QApplication::activePopupWidget());
        if (!menu) return;
        capture.objectName = menu->objectName();
        for (QAction* action : menu->actions()) {
            capture.entries << (action->isSeparator() ? QStringLiteral("-") : action->text());
            if (!action->isSeparator() && !action->isEnabled()) capture.disabled << action->text();
        }
        if (!choose.isEmpty()) {
            for (QAction* action : menu->actions()) {
                if (action->isSeparator() || action->text() != choose) continue;
                if (!action->isEnabled()) {
                    menu->close();
                    return;
                }
                QTest::mouseClick(menu, Qt::LeftButton, Qt::NoModifier, menu->actionGeometry(action).center());
                return;
            }
        }
        menu->close();
    });
    view->customContextMenuRequested(pos);
    return capture;
}

}  // namespace

class TestPublicResolversDialog : public QObject {
    Q_OBJECT

private slots:
    void browserHasOneSelectionHelp() {
        Config current = config();
        std::atomic<int> probes{0};
        QStringList warnings;
        PublicResolversDialog dialog(current, services({}, probes, warnings));
        const auto buttons = dialog.findChildren<HelpButton*>();
        QCOMPARE(buttons.size(), 1);
        QVERIFY(buttons.first()->helpText().contains("Ctrl"));
    }

    void nameCheckboxesToggleRowsIndependently() {
        Config current = config();
        std::atomic<int> probes{0};
        QStringList warnings;
        PublicResolversDialog dialog(current, services({item(0x02, "first"), item(0x04, "second")}, probes, warnings));
        dialog.show();
        auto* table = dialog.findChild<QTableWidget*>(QStringLiteral("resolversTable"));
        QVERIFY(table);
        QTRY_COMPARE(table->rowCount(), 2);
        auto* first = table->item(0, 0);
        auto* second = table->item(1, 0);
        QCOMPARE(first->text(), QStringLiteral("first"));
        QVERIFY(first->data(Qt::CheckStateRole).isValid());
        QCOMPARE(first->checkState(), Qt::Unchecked);
        QCOMPARE(second->checkState(), Qt::Unchecked);

        clickNameCheckbox(table, 0);
        clickNameCheckbox(table, 1);
        QCOMPARE(first->checkState(), Qt::Checked);
        QCOMPARE(second->checkState(), Qt::Checked);
        QVERIFY(first->isSelected() && second->isSelected());

        clickNameCheckbox(table, 0);
        QCOMPARE(first->checkState(), Qt::Unchecked);
        QVERIFY(!first->isSelected() && second->isSelected());
        QVERIFY(QMetaObject::invokeMethod(&dialog, "onAddSelectedToServers", Qt::DirectConnection));
        QCOMPARE(current.upstreams.size(), size_t(2));
        QCOMPARE(current.upstreams.back().name, std::string("second"));
    }

    void nameCheckboxesFollowSelectionAndFiltering() {
        Config current = config();
        std::atomic<int> probes{0};
        QStringList warnings;
        PublicResolversDialog dialog(current, services({item(0x02, "first"), item(0x04, "second")}, probes, warnings));
        dialog.show();
        auto* table = dialog.findChild<QTableWidget*>(QStringLiteral("resolversTable"));
        auto* search = dialog.findChild<QLineEdit*>();
        QVERIFY(table && search);
        QTRY_COMPARE(table->rowCount(), 2);
        selectRows(table, 1, 1);
        QCOMPARE(table->item(0, 0)->checkState(), Qt::Unchecked);
        QCOMPARE(table->item(1, 0)->checkState(), Qt::Checked);

        search->setText(QStringLiteral("second"));
        QCOMPARE(table->rowCount(), 1);
        QCOMPARE(table->item(0, 0)->text(), QStringLiteral("second"));
        QCOMPARE(table->item(0, 0)->checkState(), Qt::Checked);

        search->setText(QStringLiteral("first"));
        QCOMPARE(table->rowCount(), 1);
        QCOMPARE(table->item(0, 0)->text(), QStringLiteral("first"));
        QCOMPARE(table->item(0, 0)->checkState(), Qt::Unchecked);
        QVERIFY(table->selectedRanges().isEmpty());
    }

    void tableDefaultsToNumericLatencySort() {
        Config current = config();
        std::atomic<int> probes{0};
        QStringList warnings;
        PublicResolversDialog dialog(
            current, services({item(0x02, "zeta"), item(0x04, "alpha")}, probes, warnings));
        dialog.show();
        auto* table = dialog.findChild<QTableWidget*>(QStringLiteral("resolversTable"));
        QVERIFY(table);
        QVERIFY(dialog.findChild<QPushButton*>(QStringLiteral("importResolverFileButton")));
        QTRY_COMPARE(table->rowCount(), 2);
        QVERIFY(table->isSortingEnabled());
        QVERIFY(table->horizontalHeader()->sectionsClickable());
        QCOMPARE(table->horizontalHeader()->sortIndicatorSection(), 5);
        QCOMPARE(table->horizontalHeader()->sortIndicatorOrder(), Qt::AscendingOrder);

        const auto rowForName = [table](const QString& name) {
            for (int row = 0; row < table->rowCount(); ++row) {
                if (table->item(row, 0)->text() == name) return row;
            }
            return -1;
        };
        const int alphaRow = rowForName(QStringLiteral("alpha"));
        const int zetaRow = rowForName(QStringLiteral("zeta"));
        QVERIFY(alphaRow >= 0 && zetaRow >= 0);
        selectRows(table, alphaRow, alphaRow);
        auto* alphaLatency = table->item(alphaRow, 5);
        auto* zetaLatency = table->item(zetaRow, 5);
        alphaLatency->setText(QStringLiteral("100 ms"));
        zetaLatency->setText(QStringLiteral("20 ms"));
        table->sortItems(5, Qt::AscendingOrder);
        QCOMPARE(table->item(0, 0)->text(), QStringLiteral("zeta"));
        QCOMPARE(table->item(0, 5)->text(), QStringLiteral("20 ms"));
        QCOMPARE(table->item(1, 0)->text(), QStringLiteral("alpha"));
        QCOMPARE(table->item(1, 5)->text(), QStringLiteral("100 ms"));
        QVERIFY(table->item(1, 0)->isSelected());
        QCOMPARE(table->item(1, 0)->checkState(), Qt::Checked);

        table->sortItems(5, Qt::DescendingOrder);
        QCOMPARE(table->item(0, 0)->text(), QStringLiteral("alpha"));
        QCOMPARE(table->item(1, 0)->text(), QStringLiteral("zeta"));
        QVERIFY(table->item(0, 0)->isSelected());

        table->sortItems(0, Qt::DescendingOrder);
        QCOMPARE(table->item(0, 0)->text(), QStringLiteral("zeta"));
        QCOMPARE(table->item(1, 0)->text(), QStringLiteral("alpha"));
        QVERIFY(table->item(1, 0)->isSelected());
    }

    void mixedSelectionDoesNotMutateAndRelayCanBeCopied() {
        Config current = config();
        std::atomic<int> probes{0};
        QStringList warnings;
        auto relay = item(0x85, "relay");
        PublicResolversDialog dialog(current, services({item(0x02), relay}, probes, warnings));
        QSignalSpy modified(&dialog, &PublicResolversDialog::configurationModified);
        dialog.show();
        auto* table = dialog.findChild<QTableWidget*>(QStringLiteral("resolversTable"));
        QVERIFY(table);
        QTRY_COMPARE(table->rowCount(), 2);
        selectRows(table, 0, 1);
        QVERIFY(QMetaObject::invokeMethod(&dialog, "onAddSelectedToServers", Qt::DirectConnection));
        QCOMPARE(current.upstreams.size(), size_t(1));
        QCOMPARE(modified.count(), 0);
        QCOMPARE(warnings.size(), 1);
        QVERIFY(warnings.back().contains(QStringLiteral("relay")));
        QVERIFY(QMetaObject::invokeMethod(&dialog, "onCreatePoolFromSelected", Qt::DirectConnection));
        QVERIFY(current.pools.empty());
        QCOMPARE(current.upstreams.size(), size_t(1));
        QCOMPARE(modified.count(), 0);
        selectRows(table, 1, 1);
        QVERIFY(QMetaObject::invokeMethod(&dialog, "onCopyStamp", Qt::DirectConnection));
        QCOMPARE(QGuiApplication::clipboard()->text(), QString::fromStdString(relay.stamp));
    }

    void poolAndServerImportsUseStampTypes() {
        Config current = config();
        std::atomic<int> probes{0};
        QStringList warnings;
        PublicResolversDialog dialog(current, services({item(0x04, "same"), item(0x05, "same")}, probes, warnings));
        QSignalSpy modified(&dialog, &PublicResolversDialog::configurationModified);
        dialog.show();
        auto* table = dialog.findChild<QTableWidget*>(QStringLiteral("resolversTable"));
        QTRY_COMPARE(table->rowCount(), 2);
        selectRows(table, 0, 1);
        QVERIFY(QMetaObject::invokeMethod(&dialog, "onCreatePoolFromSelected", Qt::DirectConnection));
        QCOMPARE(current.pools.size(), size_t(1));
        QCOMPARE(current.pools[0].servers.size(), size_t(2));
        QCOMPARE(current.upstreams[1].type, std::string("doq"));
        QCOMPARE(current.upstreams[2].type, std::string("odoh"));
        QCOMPARE(current.upstreams[1].name, std::string("same"));
        QCOMPARE(current.upstreams[2].name, std::string("same-2"));
        QCOMPARE(modified.count(), 1);
        QVERIFY(warnings.empty());
        QVERIFY(QMetaObject::invokeMethod(&dialog, "onAddSelectedToServers", Qt::DirectConnection));
        QCOMPARE(current.upstreams.size(), size_t(3));
        QVERIFY(QMetaObject::invokeMethod(&dialog, "onCreatePoolFromSelected", Qt::DirectConnection));
        QCOMPARE(current.pools.size(), size_t(1));
        QCOMPARE(warnings.size(), 1);
    }

    void protocolFiltersAndProbeGuards() {
        Config current = config();
        std::atomic<int> probes{0};
        QStringList warnings;
        std::vector<PublicDnsItem> entries;
        for (unsigned char protocol : {0x01, 0x02, 0x04, 0x05, 0x81, 0x85}) {
            entries.push_back(item(protocol, "entry-" + std::to_string(protocol)));
        }
        auto invalid = item(0x02, "invalid");
        invalid.stamp = "broken";
        entries.push_back(invalid);
        PublicResolversDialog dialog(current, services(entries, probes, warnings));
        dialog.show();
        auto* table = dialog.findChild<QTableWidget*>(QStringLiteral("resolversTable"));
        auto* filter = dialog.findChild<QComboBox*>(QStringLiteral("protocolFilter"));
        QVERIFY(table && filter);
        QTRY_COMPARE(table->rowCount(), 7);
        QCOMPARE(filter->count(), 7);
        for (int index = 1; index < filter->count(); ++index) {
            filter->setCurrentIndex(index);
            QCOMPARE(table->rowCount(), 1);
            QCOMPARE(table->item(0, 1)->text(), filter->currentData().toString());
        }
        filter->setCurrentIndex(0);
        selectRows(table, 0, 6);
        QVERIFY(QMetaObject::invokeMethod(&dialog, "onPingSelected", Qt::DirectConnection));
        QTRY_COMPARE(probes.load(), 4);
        QTRY_COMPARE(table->item(0, 5)->text(), QStringLiteral("7 ms"));
        QTRY_COMPARE(table->item(3, 5)->text(), QStringLiteral("7 ms"));
        for (int row : {4, 5, 6}) QCOMPARE(table->item(row, 5)->text(), QStringLiteral("Not a resolver"));
        QCOMPARE(current.upstreams.size(), size_t(1));
    }

    void latencyThresholdsAreColorCoded() {
        Config current = config();
        std::atomic<int> probes{0};
        QStringList warnings;
        std::vector<PublicDnsItem> entries = {
            item(0x02, "fast49"), item(0x02, "mid50"), item(0x02, "mid149"), item(0x02, "slow150")};
        auto testServices = services(entries, probes, warnings);
        testServices.probe = [&probes](const UpstreamConfig& config, uint32_t& rttMs, std::string&) {
            ++probes;
            if (config.name == "fast49") rttMs = 49;
            else if (config.name == "mid50") rttMs = 50;
            else if (config.name == "mid149") rttMs = 149;
            else rttMs = 150;
            return true;
        };

        PublicResolversDialog dialog(current, testServices);
        dialog.show();
        auto* table = dialog.findChild<QTableWidget*>(QStringLiteral("resolversTable"));
        QVERIFY(table);
        QTRY_COMPARE(table->rowCount(), 4);
        selectRows(table, 0, 3);
        QVERIFY(QMetaObject::invokeMethod(&dialog, "onPingSelected", Qt::DirectConnection));
        QTRY_COMPARE(probes.load(), 4);

        const auto cellFor = [table](const QString& name) -> QTableWidgetItem* {
            for (int row = 0; row < table->rowCount(); ++row) {
                if (table->item(row, 0)->text() == name) return table->item(row, 5);
            }
            return nullptr;
        };
        QTRY_COMPARE(cellFor(QStringLiteral("fast49"))->text(), QStringLiteral("49 ms"));
        QTRY_COMPARE(cellFor(QStringLiteral("mid50"))->text(), QStringLiteral("50 ms"));
        QTRY_COMPARE(cellFor(QStringLiteral("mid149"))->text(), QStringLiteral("149 ms"));
        QTRY_COMPARE(cellFor(QStringLiteral("slow150"))->text(), QStringLiteral("150 ms"));

        QCOMPARE(cellFor(QStringLiteral("fast49"))->foreground().color(), QColor(0, 102, 51));
        QCOMPARE(cellFor(QStringLiteral("fast49"))->background().color(), QColor(220, 252, 231));
        QCOMPARE(cellFor(QStringLiteral("fast49"))->toolTip(), QStringLiteral("49 ms — <50 ms"));
        QCOMPARE(cellFor(QStringLiteral("mid50"))->foreground().color(), QColor(146, 64, 14));
        QCOMPARE(cellFor(QStringLiteral("mid50"))->background().color(), QColor(254, 243, 199));
        QCOMPARE(cellFor(QStringLiteral("mid149"))->background().color(), QColor(254, 243, 199));
        QCOMPARE(cellFor(QStringLiteral("slow150"))->foreground().color(), QColor(220, 38, 38));
        QCOMPARE(cellFor(QStringLiteral("slow150"))->background().color(), QColor(254, 226, 226));
        const QString legend = table->horizontalHeaderItem(5)->toolTip();
        QVERIFY(legend.contains(QStringLiteral("&lt;50 ms")));
        QVERIFY(legend.contains(QStringLiteral("50–149 ms")));
        QVERIFY(legend.contains(QStringLiteral("≥150 ms")));
    }

    void boundedServerChecks() {
        for (int cap : {10, 2}) {
            Config current = config();
            if (cap != 10) current.concurrentServerChecks = cap;
            std::atomic<int> probes{0};
            QStringList warnings;
            QSemaphore started, release;
            std::vector<PublicDnsItem> entries;
            for (int i = 0; i < 13; ++i) entries.push_back(item(0x02, "host" + std::to_string(i)));
            auto api = services(entries, probes, warnings);
            api.probe = [&](const UpstreamConfig&, uint32_t& rtt, std::string&) {
                started.release();
                if (!release.tryAcquire(1, 5000)) return false;
                ++probes;
                rtt = 7;
                return true;
            };
            PublicResolversDialog dialog(current, api);
            auto* table = dialog.findChild<QTableWidget*>(QStringLiteral("resolversTable"));
            QVERIFY(table);
            QTRY_COMPARE(table->rowCount(), 13);
            selectRows(table, 0, 12);
            QVERIFY(QMetaObject::invokeMethod(&dialog, "onPingSelected", Qt::DirectConnection));
            const bool full = started.tryAcquire(cap, 2000);
            const bool overflow = started.tryAcquire(1, 150);
            release.release(13);
            QVERIFY(full && !overflow);
            QTRY_COMPARE(probes.load(), 13);
            QTRY_COMPARE(table->item(12, 5)->text(), QStringLiteral("7 ms"));
        }
    }

    void pingUpdatesOnlyTheSelectedDuplicateRow() {
        Config current = config();
        std::atomic<int> probes{0};
        QStringList warnings;
        const auto entry = item(0x02);
        PublicResolversDialog dialog(current, services({entry, entry}, probes, warnings));
        auto* table = dialog.findChild<QTableWidget*>(QStringLiteral("resolversTable"));
        QVERIFY(table);
        QTRY_COMPARE(table->rowCount(), 2);
        auto* unselectedLatency = table->item(0, 5);
        auto* selectedLatency = table->item(1, 5);
        selectRows(table, 1, 1);
        QVERIFY(QMetaObject::invokeMethod(&dialog, "onPingSelected", Qt::DirectConnection));
        QTRY_COMPARE(probes.load(), 1);
        QTRY_COMPARE(selectedLatency->text(), QStringLiteral("7 ms"));
        QCOMPARE(unselectedLatency->text(), QStringLiteral("-"));
    }

    void refreshFromWebIsAsyncAndShowsProgress() {
        Config current = config();
        std::atomic<int> probes{0};
        QStringList warnings;
        QSemaphore refreshStarted;
        QSemaphore releaseRefresh;
        auto api = services({item(0x02, "first")}, probes, warnings);
        api.load = [&](bool forceRefresh, std::string&) {
            if (forceRefresh) {
                refreshStarted.release();
                releaseRefresh.acquire();
            }
            std::vector<PublicDnsItem> entries = {
                item(0x02, forceRefresh ? "refreshed" : "first")};
            return entries;
        };

        PublicResolversDialog dialog(current, api);
        dialog.show();
        auto* table = dialog.findChild<QTableWidget*>(QStringLiteral("resolversTable"));
        QVERIFY(table);
        QTRY_COMPARE(table->rowCount(), 1);
        QCOMPARE(table->item(0, 0)->text(), QStringLiteral("first"));
        QPushButton* refreshButton = nullptr;
        for (auto* candidate : dialog.findChildren<QPushButton*>()) {
            if (candidate->text() == QStringLiteral("Refresh from Web")) refreshButton = candidate;
        }
        QVERIFY(refreshButton);
        refreshButton->click();
        QVERIFY(refreshStarted.tryAcquire(1, 2000));
        QVERIFY(!refreshButton->isEnabled());

        bool eventLoopRan = false;
        QTimer::singleShot(0, [&] { eventLoopRan = true; });
        QTRY_VERIFY(eventLoopRan);
        bool progressVisible = false;
        for (auto* bar : dialog.findChildren<QProgressBar*>()) {
            if (bar->isVisible()) progressVisible = true;
        }
        QVERIFY(progressVisible);

        releaseRefresh.release();
        QTRY_COMPARE(table->item(0, 0)->text(), QStringLiteral("refreshed"));
        QTRY_VERIFY(refreshButton->isEnabled());
        for (auto* bar : dialog.findChildren<QProgressBar*>()) {
            QVERIFY(!bar->isVisible());
        }
    }

    void closingDuringRefreshIsSafe() {
        Config current = config();
        std::atomic<int> probes{0};
        QStringList warnings;
        QSemaphore refreshStarted;
        QSemaphore releaseRefresh;
        auto api = services({item(0x02, "first")}, probes, warnings);
        api.load = [&](bool forceRefresh, std::string&) {
            if (forceRefresh) {
                refreshStarted.release();
                releaseRefresh.acquire();
            }
            std::vector<PublicDnsItem> entries = {item(0x02, "first")};
            return entries;
        };

        auto dialog = std::make_unique<PublicResolversDialog>(current, api);
        dialog->show();
        auto* table = dialog->findChild<QTableWidget*>(QStringLiteral("resolversTable"));
        QVERIFY(table);
        QTRY_COMPARE(table->rowCount(), 1);
        QPushButton* refreshButton = nullptr;
        for (auto* candidate : dialog->findChildren<QPushButton*>()) {
            if (candidate->text() == QStringLiteral("Refresh from Web")) refreshButton = candidate;
        }
        QVERIFY(refreshButton);
        refreshButton->click();
        QVERIFY(refreshStarted.tryAcquire(1, 2000));
        dialog.reset();
        releaseRefresh.release();
        QTest::qWait(100);
        QCoreApplication::processEvents();
    }

    void catalogInvalidationDiscardsInFlightRefresh() {
        PublicResolverCatalog catalog;
        QSemaphore started;
        QSemaphore release;
        QSemaphore finished;
        int loaded = 0;
        QObject::connect(&catalog, &PublicResolverCatalog::loaded,
                         [&loaded](bool, const std::string&) { ++loaded; });
        catalog.load(false, [&](bool, std::string&) {
            started.release();
            release.acquire();
            finished.release();
            std::vector<PublicDnsItem> entries = {item(0x02, "stale")};
            return entries;
        });
        QVERIFY(started.tryAcquire(1, 2000));
        catalog.invalidate();
        release.release();
        QVERIFY(finished.tryAcquire(1, 2000));
        QTest::qWait(50);
        QCoreApplication::processEvents();
        QCOMPARE(loaded, 0);
        QVERIFY(catalog.items().empty());
    }

    void catalogLatestRefreshWinsAndDestructionIsSafe() {
        auto catalog = std::make_unique<PublicResolverCatalog>();
        QSemaphore firstStarted;
        QSemaphore firstRelease;
        QSemaphore firstFinished;
        catalog->load(false, [&](bool, std::string&) {
            firstStarted.release();
            firstRelease.acquire();
            firstFinished.release();
            std::vector<PublicDnsItem> entries = {item(0x02, "first")};
            return entries;
        });
        QVERIFY(firstStarted.tryAcquire(1, 2000));
        catalog->load(false, [](bool, std::string&) {
            std::vector<PublicDnsItem> entries = {item(0x02, "second")};
            return entries;
        });
        firstRelease.release();
        QTRY_COMPARE(catalog->items().size(), size_t(1));
        QCOMPARE(catalog->items()[0].name, std::string("second"));
        QVERIFY(firstFinished.tryAcquire(1, 2000));
        QTest::qWait(50);
        QCoreApplication::processEvents();
        QCOMPARE(catalog->items()[0].name, std::string("second"));

        QSemaphore lastStarted;
        QSemaphore lastRelease;
        catalog->load(false, [&](bool, std::string&) {
            lastStarted.release();
            lastRelease.acquire();
            std::vector<PublicDnsItem> entries = {item(0x02, "never")};
            return entries;
        });
        QVERIFY(lastStarted.tryAcquire(1, 2000));
        catalog.reset();
        lastRelease.release();
        QTest::qWait(50);
    }

    void duplicateMemberPoolIsRejected() {
        Config current = config();
        std::atomic<int> probes{0};
        QStringList warnings;
        const auto entry = item(0x02);
        PublicResolversDialog dialog(current, services({entry, entry}, probes, warnings));
        dialog.show();
        auto* table = dialog.findChild<QTableWidget*>(QStringLiteral("resolversTable"));
        QTRY_COMPARE(table->rowCount(), 2);
        selectRows(table, 0, 1);
        QVERIFY(QMetaObject::invokeMethod(&dialog, "onCreatePoolFromSelected", Qt::DirectConnection));
        QCOMPARE(current.upstreams.size(), size_t(1));
        QVERIFY(current.pools.empty());
        QCOMPARE(warnings.size(), 1);
        QVERIFY(warnings[0].contains(QStringLiteral("distinct")));
    }

    void contextMenuSelectsAndActsOnClickedRow() {
        Config current = config();
        std::atomic<int> probes{0};
        QStringList warnings;
        PublicResolversDialog dialog(
            current, services({item(0x02, "first", "first.example"), item(0x02, "second", "second.example")},
                               probes, warnings));
        QSignalSpy modified(&dialog, &PublicResolversDialog::configurationModified);
        dialog.show();
        auto* table = dialog.findChild<QTableWidget*>(QStringLiteral("resolversTable"));
        QVERIFY(table);
        QTRY_COMPARE(table->rowCount(), 2);
        QCOMPARE(table->contextMenuPolicy(), Qt::CustomContextMenu);
        const auto rowFor = [table](const QString& name) {
            for (int row = 0; row < table->rowCount(); ++row) {
                if (table->item(row, 0)->text() == name) return row;
            }
            return -1;
        };
        const int firstRow = rowFor(QStringLiteral("first"));
        const int secondRow = rowFor(QStringLiteral("second"));
        QVERIFY(firstRow >= 0 && secondRow >= 0);
        const QPoint secondPos = table->visualItemRect(table->item(secondRow, 0)).center();

        const MenuCapture single = openContextMenu(dialog, table, secondPos, QString());
        QCOMPARE(single.objectName, QStringLiteral("resolverContextMenu"));
        QCOMPARE(single.entries,
                 QStringList({QStringLiteral("Test Latency (Ping)"), QStringLiteral("Copy Stamp"),
                              QStringLiteral("-"), QStringLiteral("Add to My Servers"),
                              QStringLiteral("Create Pool from Selection...")}));
        QCOMPARE(single.disabled, QStringList({QStringLiteral("Create Pool from Selection...")}));
        QVERIFY(table->item(secondRow, 0)->isSelected());
        QVERIFY(!table->item(firstRow, 0)->isSelected());

        openContextMenu(dialog, table, secondPos, QStringLiteral("Test Latency (Ping)"));
        QTRY_COMPARE(probes.load(), 1);

        const int selectedRow = rowFor(QStringLiteral("second"));
        QVERIFY(selectedRow >= 0);
        openContextMenu(dialog, table, table->visualItemRect(table->item(selectedRow, 0)).center(),
                         QStringLiteral("Add to My Servers"));
        QCOMPARE(current.upstreams.size(), size_t(2));
        QCOMPARE(current.upstreams.back().name, std::string("second"));
        QCOMPARE(modified.count(), 1);

        selectRows(table, 0, 1);
        const MenuCapture multi = openContextMenu(dialog, table, secondPos, QString());
        QCOMPARE(multi.disabled, QStringList({QStringLiteral("Copy Stamp")}));
        QVERIFY(table->item(firstRow, 0)->isSelected());
        QVERIFY(table->item(secondRow, 0)->isSelected());
        openContextMenu(dialog, table, secondPos, QStringLiteral("Create Pool from Selection..."));
        QCOMPARE(current.pools.size(), size_t(1));
        QCOMPARE(current.pools[0].servers.size(), size_t(2));
        QCOMPARE(modified.count(), 2);
    }
};

QTEST_MAIN(TestPublicResolversDialog)
#include "test_publicresolversdialog.moc"
