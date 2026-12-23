#include <QtTest/QtTest>

#include <QApplication>
#include <QComboBox>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QPushButton>
#include <QSettings>
#include <QStatusBar>
#include <QTableView>
#include <QTemporaryDir>
#include <QTimer>

#include "ui/models/QueryLogFilterProxyModel.h"
#include "ui/models/QueryLogModel.h"
#include "ui/models/QueryLogSettings.h"
#include "ui/pages/QueryLogPage.h"
#include "ui/shell/ServiceStatus.h"
#include "ui/shell/StatusPresenter.h"
#include "ui/widgets/QueryIdleArtwork.h"

namespace {

ResolveEvent makeEvent(const char* domain, const char* action = "Resolved", uint32_t latency = 5) {
    ResolveEvent result;
    result.queryName = domain;
    result.action = action;
    result.latencyMs = latency;
    result.queryType = 1;
    return result;
}

QLabel* emptyLabel(QueryLogPage& page) {
    for (auto* label : page.findChildren<QLabel*>()) {
        if (label->text().startsWith(QStringLiteral("No queries")) ||
            label->text().startsWith(QStringLiteral("Query log display"))) {
            return label;
        }
    }
    return nullptr;
}

void wireFilters(QueryLogPage& page, QueryLogFilterProxyModel& proxy) {
    QObject::connect(&page, &QueryLogPage::searchChanged, &proxy, &QueryLogFilterProxyModel::setDomainFilter);
    QObject::connect(&page, &QueryLogPage::statusFilterChanged, &proxy, &QueryLogFilterProxyModel::setStatusFilter);
}

}  // namespace

class TestQueryPage : public QObject {
    Q_OBJECT

private slots:
    void initTestCase();
    void constructsBeforeModelIsAttached();
    void liveMetricsFollowEngineNotFilters();
    void runningServiceReplacesStartHint();
    void arrivingRowsReplaceEmptyState();
    void filtersAndClearUpdateEmptyState();
    void statusOnlyNoResultsHasAccurateMessage();
    void resetFiltersRestoresRowsWithoutClearingHistory();
    void sortingUsesClickedColumn();
    void searchFocusAndClearAreSignalsOnly();
    void contextInspectionKeepsEvictedSnapshot();
    void contextMenuAddsDomainToRule();
    void keyboardActivationInspectsCurrentRow();
    void rebindingDisconnectsPreviousModel();
    void filteredFirstArrivalUpdatesEmptyMessage();
    void proxyWithoutSourceRemainsEmpty();
    void logDisplayCanBeDisabled();
    void persistedStatusFilterAppliesOnOpen();
    void idleArtworkKeepsGlobeRoundAndWordmarkVisible();
    void idleArtworkAnimatesOnlyWhileVisible();

private:
    QTemporaryDir settingsDir_;
};

void TestQueryPage::initTestCase() {
    QVERIFY(settingsDir_.isValid());
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, settingsDir_.path());
}

void TestQueryPage::constructsBeforeModelIsAttached() {
    QueryLogModel model;
    QueryLogFilterProxyModel proxy;
    QueryLogPage page;
    page.setModels(&model, &proxy);
    auto* table = page.findChild<QTableView*>();
    QVERIFY(table);
    QCOMPARE(table->model(), &proxy);
    QCOMPARE(table->horizontalHeader()->count(), int(QueryLogModel::ColCount));
    QCOMPARE(table->horizontalHeader()->sectionResizeMode(QueryLogModel::ColDomain), QHeaderView::Stretch);
}

void TestQueryPage::liveMetricsFollowEngineNotFilters() {
    QueryLogPage page;
    auto* metrics = page.findChild<QWidget*>(QStringLiteral("queryMetrics"));
    QVERIFY(metrics);
    auto* queries = metrics->findChild<QLabel*>(QStringLiteral("totalQueries"));
    auto* blocked = metrics->findChild<QLabel*>(QStringLiteral("blockedQueries"));
    auto* rate = metrics->findChild<QLabel*>(QStringLiteral("queryRate"));
    auto* hits = metrics->findChild<QLabel*>(QStringLiteral("cacheHitRate"));
    QVERIFY(queries && blocked && rate && hits);
    QCOMPARE(queries->text(), QStringLiteral("0"));
    QStatusBar bar;
    StatusPresenter presenter(&bar, nullptr);
    presenter.bindQueryMetrics(page.metrics());
    presenter.renderState({.running = true, .port = 53});
    presenter.noteQuery(true);
    presenter.noteQuery(false);
    presenter.updateMetrics(3, 1, false);
    page.findChild<QComboBox*>()->setCurrentIndex(1);
    QCOMPARE(queries->text(), QStringLiteral("2"));
    QCOMPARE(blocked->text(), QStringLiteral("1"));
    QCOMPARE(rate->text(), QStringLiteral("2"));
    QCOMPARE(hits->text(), QStringLiteral("75.0%"));
    presenter.updateMetrics(3, 1, false);
    QCOMPARE(rate->text(), QStringLiteral("0"));
    presenter.renderState({});
    QCOMPARE(queries->text(), QStringLiteral("0"));
    QCOMPARE(blocked->text(), QStringLiteral("0"));
    QCOMPARE(hits->text(), QStringLiteral("0.0%"));
}

void TestQueryPage::runningServiceReplacesStartHint() {
    QStatusBar bar;
    StatusPresenter presenter(&bar, nullptr);
    QString hint;
    presenter.setEmptyHintSink([&](const QString& text) { hint = text; });
    presenter.renderState({});
    QVERIFY(hint.contains(QStringLiteral("Click Start Engine")));
    ServiceStatus service;
    service.queryOk = true;
    service.running = true;
    presenter.setServiceStatus(service);
    QVERIFY(hint.contains(QStringLiteral("Stop the background service")));
    presenter.renderState({});
    QVERIFY(!hint.contains(QStringLiteral("Click Start Engine")));
    service.running = false;
    presenter.setServiceStatus(service);
    QVERIFY(hint.contains(QStringLiteral("Click Start Engine")));
}

void TestQueryPage::arrivingRowsReplaceEmptyState() {
    QueryLogModel model;
    QueryLogFilterProxyModel proxy;
    QueryLogPage page;
    page.setModels(&model, &proxy);
    auto* table = page.findChild<QTableView*>();
    QVERIFY(table);
    QVERIFY(table->isHidden());
    model.addEvent(makeEvent("new.example"));
    QCoreApplication::processEvents();
    QVERIFY(!table->isHidden());
    QCOMPARE(table->model()->rowCount(), 1);
}

void TestQueryPage::filtersAndClearUpdateEmptyState() {
    QueryLogModel model;
    QueryLogFilterProxyModel proxy;
    QueryLogPage page;
    wireFilters(page, proxy);
    model.addEvent(makeEvent("local.example", "Local"));
    model.addEvent(makeEvent("other.example", "Blocked"));
    page.setModels(&model, &proxy);
    auto* table = page.findChild<QTableView*>();
    auto* search = page.findChild<QLineEdit*>();
    auto* status = page.findChild<QComboBox*>();
    QVERIFY(table && search && status);
    search->setText(QStringLiteral("local"));
    status->setCurrentIndex(status->findData(QStringLiteral("Local")));
    QCOMPARE(proxy.rowCount(), 1);
    QVERIFY(!table->isHidden());
    search->setText(QStringLiteral("missing"));
    QCOMPARE(proxy.rowCount(), 0);
    QVERIFY(table->isHidden());
    search->clear();
    QVERIFY(!table->isHidden());
    model.clear();
    QVERIFY(table->isHidden());
    QVERIFY(emptyLabel(page));
    QCOMPARE(emptyLabel(page)->text(), QStringLiteral("No queries recorded yet."));
}

void TestQueryPage::statusOnlyNoResultsHasAccurateMessage() {
    QueryLogModel model;
    QueryLogFilterProxyModel proxy;
    QueryLogPage page;
    wireFilters(page, proxy);
    model.addEvent(makeEvent("ok.example"));
    page.setModels(&model, &proxy);
    auto* status = page.findChild<QComboBox*>();
    QVERIFY(status);
    status->setCurrentIndex(status->findData(QStringLiteral("Blocked")));
    QVERIFY(emptyLabel(page));
    QCOMPARE(emptyLabel(page)->text(), QStringLiteral("No queries match the current filters."));
}

void TestQueryPage::resetFiltersRestoresRowsWithoutClearingHistory() {
    QueryLogModel model;
    QueryLogFilterProxyModel proxy;
    QueryLogPage page;
    wireFilters(page, proxy);
    model.addEvent(makeEvent("one.example"));
    model.addEvent(makeEvent("two.example", "Blocked"));
    page.setModels(&model, &proxy);
    page.show();
    auto* search = page.findChild<QLineEdit*>();
    auto* status = page.findChild<QComboBox*>();
    auto* reset = page.findChild<QPushButton*>(QStringLiteral("resetQueryFilters"));
    QVERIFY(search && status && reset);
    QVERIFY(!reset->isVisible());
    search->setText(QStringLiteral("one"));
    status->setCurrentIndex(status->findData(QStringLiteral("Blocked")));
    QCOMPARE(proxy.rowCount(), 0);
    QVERIFY(reset->isVisible());
    page.setLogDisplayEnabled(false);
    QVERIFY(!reset->isVisible());
    page.setLogDisplayEnabled(true);
    QSignalSpy changes(&page, &QueryLogPage::statusFilterChanged);
    QTest::mouseClick(reset, Qt::LeftButton);
    QCOMPARE(changes.count(), 1);
    QVERIFY(changes.first().first().toString().isEmpty());
    QVERIFY(search->text().isEmpty());
    QCOMPARE(proxy.rowCount(), 2);
    QVERIFY(!reset->isVisible());
    QVERIFY(page.findChild<QTableView*>()->isVisible());
}

void TestQueryPage::sortingUsesClickedColumn() {
    QueryLogModel model;
    QueryLogFilterProxyModel proxy;
    QueryLogPage page;
    model.addEvent(makeEvent("z-fast.example", "Resolved", 3));
    model.addEvent(makeEvent("a-slow.example", "Resolved", 250));
    page.setModels(&model, &proxy);
    auto* table = page.findChild<QTableView*>();
    QVERIFY(table);
    QVERIFY(table->isSortingEnabled());
    table->sortByColumn(QueryLogModel::ColLatency, Qt::AscendingOrder);
    QCOMPARE(proxy.index(0, QueryLogModel::ColDomain).data().toString(), QStringLiteral("z-fast.example"));
    table->sortByColumn(QueryLogModel::ColDomain, Qt::DescendingOrder);
    QCOMPARE(proxy.index(0, QueryLogModel::ColDomain).data().toString(), QStringLiteral("z-fast.example"));
}

void TestQueryPage::searchFocusAndClearAreSignalsOnly() {
    QueryLogModel model;
    QueryLogFilterProxyModel proxy;
    QueryLogPage page;
    page.setModels(&model, &proxy);
    QSignalSpy searchChanges(&page, &QueryLogPage::searchChanged);
    QSignalSpy clearRequests(&page, &QueryLogPage::clearRequested);
    auto* search = page.findChild<QLineEdit*>();
    auto* clear = page.findChild<QPushButton*>();
    QVERIFY(search && clear);
    search->setText(QStringLiteral("example"));
    page.focusSearch();
    QCOMPARE(search->selectedText(), QStringLiteral("example"));
    QCOMPARE(searchChanges.count(), 1);
    clear->click();
    QCOMPARE(clearRequests.count(), 1);
}

void TestQueryPage::contextInspectionKeepsEvictedSnapshot() {
    QueryLogModel model(nullptr, 1);
    QueryLogFilterProxyModel proxy;
    QueryLogPage page;
    model.addEvent(makeEvent("original.example"));
    page.setModels(&model, &proxy);
    page.resize(900, 400);
    page.show();
    QCoreApplication::processEvents();
    auto* table = page.findChild<QTableView*>();
    QVERIFY(table);
    const QPoint pos = table->visualRect(proxy.index(0, QueryLogModel::ColDomain)).center();
    QVERIFY(table->indexAt(pos).isValid());
    QString inspected;
    connect(&page, &QueryLogPage::inspectRequested, this, [&inspected](const ResolveEvent& entry) {
        inspected = QString::fromStdString(entry.queryName);
    });
    bool foundMenu = false;
    QTimer::singleShot(0, &page, [&] {
        auto* menu = page.findChild<QMenu*>();
        if (!menu) return;
        foundMenu = true;
        // A received query evicts the row while the menu's nested event loop runs.
        model.addEvent(makeEvent("replacement.example"));
        menu->actions().first()->trigger();
        menu->close();
    });
    table->customContextMenuRequested(pos);
    QVERIFY(foundMenu);
    QCOMPARE(inspected, QStringLiteral("original.example"));
    QCOMPARE(QString::fromStdString(model.snapshot(0)->queryName), QStringLiteral("replacement.example"));
}

void TestQueryPage::contextMenuAddsDomainToRule() {
    QueryLogModel model;
    QueryLogFilterProxyModel proxy;
    QueryLogPage page;
    model.addEvent(makeEvent("rule.example"));
    page.setModels(&model, &proxy);
    page.resize(900, 400);
    page.show();
    QCoreApplication::processEvents();
    auto* table = page.findChild<QTableView*>();
    QVERIFY(table);
    const QPoint pos = table->visualRect(proxy.index(0, QueryLogModel::ColDomain)).center();
    QVERIFY(table->indexAt(pos).isValid());
    QString added;
    connect(&page, &QueryLogPage::addToRuleRequested, this, [&added](const QString& domain) {
        added = domain;
    });
    QString addedToCurrent;
    connect(&page, &QueryLogPage::addToCurrentRuleRequested, this, [&addedToCurrent](const QString& domain) {
        addedToCurrent = domain;
    });
    bool foundMenu = false;
    QTimer::singleShot(0, &page, [&] {
        auto* menu = page.findChild<QMenu*>();
        if (!menu) return;
        foundMenu = true;
        for (auto* action : menu->actions()) {
            if (action->text() == QStringLiteral("Add to current saved rule")) {
                action->trigger();
                break;
            }
        }
        menu->close();
    });
    table->customContextMenuRequested(pos);
    QVERIFY(foundMenu);
    QCOMPARE(added, QStringLiteral("rule.example"));
    QCOMPARE(addedToCurrent, QStringLiteral("rule.example"));
}

void TestQueryPage::keyboardActivationInspectsCurrentRow() {
    QueryLogModel model;
    QueryLogFilterProxyModel proxy;
    QueryLogPage page;
    model.addEvent(makeEvent("first.example"));
    model.addEvent(makeEvent("second.example"));
    page.setModels(&model, &proxy);
    auto* table = page.findChild<QTableView*>();
    QVERIFY(table);
    page.resize(800, 400);
    page.show();
    QCoreApplication::processEvents();
    QString inspected;
    connect(&page, &QueryLogPage::inspectRequested, this, [&inspected](const ResolveEvent& entry) {
        inspected = QString::fromStdString(entry.queryName);
    });
    const QModelIndex target = proxy.index(1, QueryLogModel::ColDomain);
    table->setCurrentIndex(target);
    table->setFocus();
    QTest::keyClick(table, Qt::Key_Return);
    QCOMPARE(inspected, QStringLiteral("first.example"));
}

void TestQueryPage::rebindingDisconnectsPreviousModel() {
    QueryLogModel first;
    QueryLogModel second;
    QueryLogFilterProxyModel firstProxy;
    QueryLogFilterProxyModel secondProxy;
    QueryLogPage page;
    page.setModels(&first, &firstProxy);
    page.setModels(&second, &secondProxy);
    auto* table = page.findChild<QTableView*>();
    QVERIFY(table);
    first.addEvent(makeEvent("old.example"));
    QVERIFY(table->isHidden());
    second.addEvent(makeEvent("current.example"));
    QVERIFY(!table->isHidden());
    QCOMPARE(table->model(), &secondProxy);
    page.setModels(nullptr, nullptr);
    QVERIFY(!table->model());
    QVERIFY(table->isHidden());
    QCOMPARE(page.selectedSourceRow(), -1);
    second.addEvent(makeEvent("disconnected.example"));
    QVERIFY(table->isHidden());
}

void TestQueryPage::filteredFirstArrivalUpdatesEmptyMessage() {
    QueryLogModel model;
    QueryLogFilterProxyModel proxy;
    QueryLogPage page;
    wireFilters(page, proxy);
    page.setModels(&model, &proxy);
    auto* status = page.findChild<QComboBox*>();
    QVERIFY(status);
    status->setCurrentIndex(status->findData(QStringLiteral("Blocked")));
    model.addEvent(makeEvent("resolved.example"));
    QCOMPARE(proxy.rowCount(), 0);
    QVERIFY(emptyLabel(page));
    QCOMPARE(emptyLabel(page)->text(), QStringLiteral("No queries match the current filters."));
    model.clear();
    QCOMPARE(emptyLabel(page)->text(), QStringLiteral("No queries recorded yet."));
}

void TestQueryPage::proxyWithoutSourceRemainsEmpty() {
    QueryLogFilterProxyModel proxy;
    QueryLogPage page;
    page.setModels(nullptr, &proxy);
    auto* table = page.findChild<QTableView*>();
    QVERIFY(table);
    QCOMPARE(table->horizontalHeader()->count(), 0);
    QVERIFY(!table->isSortingEnabled());
    QVERIFY(table->isHidden());
    QCOMPARE(page.selectedSourceRow(), -1);
}

void TestQueryPage::logDisplayCanBeDisabled() {
    QueryLogModel model;
    QueryLogFilterProxyModel proxy;
    QueryLogPage page;
    model.addEvent(makeEvent("blocked.example", "Blocked"));
    page.setModels(&model, &proxy);
    auto* table = page.findChild<QTableView*>();
    QVERIFY(table);
    QVERIFY(!table->isHidden());

    page.setLogDisplayEnabled(false);
    QVERIFY(table->isHidden());
    QVERIFY(emptyLabel(page));
    QCOMPARE(emptyLabel(page)->text(), QStringLiteral("Query log display is disabled in Settings."));
    page.setLogDisplayEnabled(true);
    QVERIFY(!table->isHidden());
}

void TestQueryPage::persistedStatusFilterAppliesOnOpen() {
    {
        QueryLogSettings settings;
        settings.statusFilter = QStringLiteral("Blocked");
        saveQueryLogSettings(settings);
    }
    QueryLogModel model;
    QueryLogFilterProxyModel proxy;
    QueryLogPage page;
    model.addEvent(makeEvent("resolved.example"));
    model.addEvent(makeEvent("blocked.example", "Blocked"));
    page.setModels(&model, &proxy);
    auto* status = page.findChild<QComboBox*>();
    QVERIFY(status);
    QCOMPARE(status->currentData().toString(), QStringLiteral("Blocked"));
    QCOMPARE(proxy.rowCount(), 1);
    QCOMPARE(proxy.index(0, QueryLogModel::ColDomain).data().toString(),
             QStringLiteral("blocked.example"));
    saveQueryLogSettings(QueryLogSettings{});
}

void TestQueryPage::idleArtworkKeepsGlobeRoundAndWordmarkVisible() {
    QueryIdleArtwork artwork;
    artwork.setPalette(QPalette(Qt::white));
    artwork.setFixedSize(200, 96);
    const QImage frame = artwork.grab().toImage();
    const int side = frame.height();
    const int left = (frame.width() - side) / 2;
    QRect ink;
    int wordmarkPixels = 0;
    for (int y = 0; y < frame.height(); ++y) {
        for (int x = 0; x < frame.width(); ++x) {
            const QColor color = frame.pixelColor(x, y);
            if (color.alpha() < 128 || color.red() > 100) continue;
            ink |= QRect(x, y, 1, 1);
            if (x > left + 0.54 * side && x < left + 0.90 * side &&
                y > 0.35 * side && y < 0.46 * side && color.green() < 100)
                ++wordmarkPixels;
        }
    }
    QVERIFY(wordmarkPixels > 20);
    QVERIFY(ink.left() >= left && ink.right() < left + side);
    QVERIFY(ink.width() > 0.7 * side && ink.height() > 0.7 * side);
}

void TestQueryPage::idleArtworkAnimatesOnlyWhileVisible() {
    QueryLogPage page;
    auto* artwork = page.findChild<QueryIdleArtwork*>(QStringLiteral("queryIdleArtwork"));
    QVERIFY(artwork);
    QVERIFY(!artwork->isAnimating());
    page.show();
    QTRY_VERIFY(artwork->isAnimating());
    page.hide();
    QVERIFY(!artwork->isAnimating());
    page.show();
    QTRY_VERIFY(artwork->isAnimating());
    const QImage frame = artwork->grab().toImage();
    QVERIFY(!frame.isNull());
    QCOMPARE(frame.deviceIndependentSize().toSize(), artwork->size());
    QTest::qWait(150);
    QVERIFY(artwork->grab().toImage() != frame);
    page.hide();
}

QTEST_MAIN(TestQueryPage)
#include "test_querypage.moc"
