#include <QtTest/QtTest>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QSettings>
#include <QStyleOptionViewItem>
#include <QTableWidget>
#include <QTemporaryDir>
#include <QVBoxLayout>

#include "ui/SelectableTable.h"

namespace {

SelectableRow testRow(const QString& id, const QString& port) {
    return SelectableRow{id, {id, port}, {QVariant(), QVariant(port.toDouble())}};
}

QPoint checkIndicatorPoint(QTableWidget* view, int row) {
    const QModelIndex index = view->model()->index(row, 0);
    QStyleOptionViewItem opt;
    opt.initFrom(view);
    opt.rect = view->visualItemRect(view->item(row, 0));
    opt.features = QStyleOptionViewItem::HasCheckIndicator | QStyleOptionViewItem::HasDisplay;
    opt.index = index;
    return view->style()->subElementRect(QStyle::SE_ItemViewItemCheckIndicator, &opt, view).center();
}

QPoint bodyPoint(QTableWidget* view, int row) {
    return view->visualItemRect(view->item(row, 1)).center();
}

QStringList visualIdOrder(QTableWidget* view) {
    QStringList out;
    for (int r = 0; r < view->rowCount(); ++r)
        out << view->item(r, 0)->data(Qt::UserRole).toString();
    return out;
}

void clickHeaderCheckBox(QHeaderView* header) {
    const QPoint pos(header->sectionViewportPosition(0) + header->sectionSize(0) / 2,
                     header->viewport()->height() / 2);
    QTest::mouseClick(header->viewport(), Qt::LeftButton, Qt::NoModifier, pos);
}

}  // namespace

class TestSelectableTable : public QObject {
    Q_OBJECT

private slots:
    void initTestCase();
    void rowsKeepIdentityAcrossSort();
    void checkboxClickTogglesSingleRow();
    void ctrlClickTogglesShiftClickExtends();
    void spaceTogglesCurrentRowAndEscClears();
    void selectionSurvivesSetRows();
    void headerCheckboxTriState();
    void headerCheckboxIsAccessible();
    void selectAllShortcutSelectsAllInView();
    void selectAllShortcutDoesNotHijackTextInputs();
    void portColumnSortsNumerically();
    void dateColumnSortsChronologically();
    void textColumnSortsLocaleAwareCaseInsensitive();
    void columnsHaveMinimumWidthAndResizeCursor();
    void doubleClickBorderAutoFits();
    void columnsAutoFitToContentOnFill();
    void columnStatePersistsPerTable();
    void headerExposesSelectionAndSortState();

private:
    QTemporaryDir settingsDir_;
};

void TestSelectableTable::initTestCase() {
    QVERIFY(settingsDir_.isValid());
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, settingsDir_.path());
}

void TestSelectableTable::rowsKeepIdentityAcrossSort() {
    SelectableTable table(QStringLiteral("tests/sort"), QStringLiteral("Test table"));
    table.setColumns({{QStringLiteral("Name")}, {QStringLiteral("Port"), /*numeric=*/true}});
    table.setRows({{QStringLiteral("z"), {QStringLiteral("z"), QStringLiteral("53")}, {QString(), 53.0}},
                   {QStringLiteral("a"), {QStringLiteral("a"), QStringLiteral("443")}, {QString(), 443.0}}});
    table.setSelectedIds({QStringLiteral("z")});
    QCOMPARE(table.selectedIds(), QStringList{QStringLiteral("z")});
    table.tableWidget()->sortItems(1, Qt::AscendingOrder);
    QCOMPARE(table.selectedIds(), QStringList{QStringLiteral("z")});
    QCOMPARE(table.tableWidget()->item(1, 1)->data(Qt::UserRole).toString(), QStringLiteral("z"));
}

void TestSelectableTable::checkboxClickTogglesSingleRow() {
    SelectableTable table(QStringLiteral("tests/check-click"), QStringLiteral("Test table"));
    table.setColumns({{QStringLiteral("Name")}, {QStringLiteral("Port"), /*numeric=*/true}});
    table.setRows({testRow(QStringLiteral("r0"), QStringLiteral("53")),
                   testRow(QStringLiteral("r1"), QStringLiteral("443")),
                   testRow(QStringLiteral("r2"), QStringLiteral("853"))});
    table.resize(600, 300);
    table.show();
    QTableWidget* view = table.tableWidget();
    QTest::mouseClick(view->viewport(), Qt::LeftButton, Qt::NoModifier, checkIndicatorPoint(view, 0));
    QCOMPARE(table.selectedIds(), QStringList{QStringLiteral("r0")});
    QCOMPARE(view->selectionModel()->currentIndex().row(), 0);
    QTest::mouseClick(view->viewport(), Qt::LeftButton, Qt::NoModifier, checkIndicatorPoint(view, 1));
    QCOMPARE(table.selectedIds(), (QStringList{QStringLiteral("r0"), QStringLiteral("r1")}));
    QCOMPARE(view->selectionModel()->currentIndex().row(), 1);
    QTest::mouseClick(view->viewport(), Qt::LeftButton, Qt::NoModifier, checkIndicatorPoint(view, 0));
    QCOMPARE(table.selectedIds(), QStringList{QStringLiteral("r1")});
    QCOMPARE(view->selectionModel()->currentIndex().row(), 0);
    QCOMPARE(view->item(0, 0)->checkState(), Qt::Unchecked);
    QCOMPARE(view->item(1, 0)->checkState(), Qt::Checked);
}

void TestSelectableTable::ctrlClickTogglesShiftClickExtends() {
    SelectableTable table(QStringLiteral("tests/ctrl-shift"), QStringLiteral("Test table"));
    table.setColumns({{QStringLiteral("Name")}, {QStringLiteral("Port"), /*numeric=*/true}});
    table.setRows({testRow(QStringLiteral("r0"), QStringLiteral("53")),
                   testRow(QStringLiteral("r1"), QStringLiteral("443")),
                   testRow(QStringLiteral("r2"), QStringLiteral("853")),
                   testRow(QStringLiteral("r3"), QStringLiteral("8443")),
                   testRow(QStringLiteral("r4"), QStringLiteral("5353"))});
    table.resize(600, 300);
    table.show();
    QTableWidget* view = table.tableWidget();
    QTest::mouseClick(view->viewport(), Qt::LeftButton, Qt::NoModifier, bodyPoint(view, 0));
    QCOMPARE(table.selectedIds(), QStringList{QStringLiteral("r0")});
    QTest::mouseClick(view->viewport(), Qt::LeftButton, Qt::ControlModifier, bodyPoint(view, 2));
    QCOMPARE(table.selectedIds(), (QStringList{QStringLiteral("r0"), QStringLiteral("r2")}));
    QCOMPARE(view->selectionModel()->currentIndex().row(), 2);
    QTest::mouseClick(view->viewport(), Qt::LeftButton, Qt::ShiftModifier, bodyPoint(view, 4));
    QCOMPARE(table.selectedIds(), (QStringList{QStringLiteral("r2"), QStringLiteral("r3"),
                                              QStringLiteral("r4")}));
    QTest::mouseClick(view->viewport(), Qt::LeftButton, Qt::ControlModifier, checkIndicatorPoint(view, 0));
    QCOMPARE(table.selectedIds(), (QStringList{QStringLiteral("r0"), QStringLiteral("r2"),
                                              QStringLiteral("r3"), QStringLiteral("r4")}));
    QTest::mouseClick(view->viewport(), Qt::LeftButton, Qt::ShiftModifier, checkIndicatorPoint(view, 1));
    QCOMPARE(table.selectedIds(), (QStringList{QStringLiteral("r0"), QStringLiteral("r1")}));
}

void TestSelectableTable::spaceTogglesCurrentRowAndEscClears() {
    SelectableTable table(QStringLiteral("tests/keys"), QStringLiteral("Test table"));
    table.setColumns({{QStringLiteral("Name")}, {QStringLiteral("Port"), /*numeric=*/true}});
    table.setRows({testRow(QStringLiteral("r0"), QStringLiteral("53")),
                   testRow(QStringLiteral("r1"), QStringLiteral("443")),
                   testRow(QStringLiteral("r2"), QStringLiteral("853"))});
    table.resize(600, 300);
    table.show();
    QTableWidget* view = table.tableWidget();
    QTest::mouseClick(view->viewport(), Qt::LeftButton, Qt::NoModifier, bodyPoint(view, 1));
    QCOMPARE(table.selectedIds(), QStringList{QStringLiteral("r1")});

    QTest::keyClick(view, Qt::Key_Space);
    QCOMPARE(table.selectedIds(), QStringList());
    QCOMPARE(view->selectionModel()->currentIndex().row(), 1);
    QTest::keyClick(view, Qt::Key_Space);
    QCOMPARE(table.selectedIds(), QStringList{QStringLiteral("r1")});
    table.setSelectedIds({QStringLiteral("r0"), QStringLiteral("r1"), QStringLiteral("r2")});
    QCOMPARE(table.selectedCount(), 3);
    QTest::keyClick(view, Qt::Key_Escape);
    QCOMPARE(table.selectedIds(), QStringList());
    QCOMPARE(view->item(0, 0)->checkState(), Qt::Unchecked);
    QCOMPARE(view->item(1, 0)->checkState(), Qt::Unchecked);
    QCOMPARE(view->item(2, 0)->checkState(), Qt::Unchecked);
}

void TestSelectableTable::selectionSurvivesSetRows() {
    SelectableTable table(QStringLiteral("tests/rebuild"), QStringLiteral("Test table"));
    table.setColumns({{QStringLiteral("Name")}, {QStringLiteral("Port"), /*numeric=*/true}});
    table.setRows({testRow(QStringLiteral("z"), QStringLiteral("53")),
                   testRow(QStringLiteral("a"), QStringLiteral("443")),
                   testRow(QStringLiteral("m"), QStringLiteral("853"))});
    QTableWidget* view = table.tableWidget();
    table.setSelectedIds({QStringLiteral("z"), QStringLiteral("a")});
    table.setRows({testRow(QStringLiteral("m"), QStringLiteral("853")),
                   testRow(QStringLiteral("z"), QStringLiteral("53")),
                   testRow(QStringLiteral("b"), QStringLiteral("443"))});
    QCOMPARE(table.selectedIds(), QStringList{QStringLiteral("z")});
    QCOMPARE(view->item(0, 0)->checkState(), Qt::Unchecked);
    QCOMPARE(view->item(1, 0)->checkState(), Qt::Checked);
    QCOMPARE(view->item(2, 0)->checkState(), Qt::Unchecked);
}

void TestSelectableTable::headerCheckboxTriState() {
    SelectableTable table(QStringLiteral("tests/header-tri"), QStringLiteral("Test table"));
    table.setColumns({{QStringLiteral("Name")}, {QStringLiteral("Port"), /*numeric=*/true}});
    table.setRows({testRow(QStringLiteral("r0"), QStringLiteral("53")),
                   testRow(QStringLiteral("r1"), QStringLiteral("443")),
                   testRow(QStringLiteral("r2"), QStringLiteral("853"))});
    table.resize(600, 300);
    table.show();
    QTableWidget* view = table.tableWidget();
    auto* header = qobject_cast<CheckBoxHeader*>(view->horizontalHeader());
    QVERIFY(header);
    QCOMPARE(header->checkState(), Qt::Unchecked);
    table.setSelectedIds({QStringLiteral("r1")});
    QCOMPARE(header->checkState(), Qt::PartiallyChecked);
    table.setSelectedIds({QStringLiteral("r0"), QStringLiteral("r1"), QStringLiteral("r2")});
    QCOMPARE(header->checkState(), Qt::Checked);
    clickHeaderCheckBox(header);
    QCOMPARE(table.selectedIds(), QStringList());
    QCOMPARE(header->checkState(), Qt::Unchecked);
    clickHeaderCheckBox(header);
    QCOMPARE(table.selectedIds(), (QStringList{QStringLiteral("r0"), QStringLiteral("r1"),
                                              QStringLiteral("r2")}));
    QCOMPARE(header->checkState(), Qt::Checked);
    table.setSelectedIds({QStringLiteral("r0")});
    QCOMPARE(header->checkState(), Qt::PartiallyChecked);
    clickHeaderCheckBox(header);
    QCOMPARE(table.selectedIds(), (QStringList{QStringLiteral("r0"), QStringLiteral("r1"),
                                              QStringLiteral("r2")}));
    view->horizontalHeader()->setSortIndicator(-1, Qt::AscendingOrder);
    view->setSortingEnabled(true);
    const QStringList orderBefore = visualIdOrder(view);
    const int indicatorBefore = view->horizontalHeader()->sortIndicatorSection();
    clickHeaderCheckBox(header);
    QCOMPARE(visualIdOrder(view), orderBefore);
    QCOMPARE(view->horizontalHeader()->sortIndicatorSection(), indicatorBefore);
}

void TestSelectableTable::headerCheckboxIsAccessible() {
    SelectableTable table(QStringLiteral("tests/header-a11y"), QStringLiteral("Test table"));
    table.setColumns({{QStringLiteral("Name")}, {QStringLiteral("Port"), /*numeric=*/true}});
    table.setRows({testRow(QStringLiteral("r0"), QStringLiteral("53")),
                   testRow(QStringLiteral("r1"), QStringLiteral("443")),
                   testRow(QStringLiteral("r2"), QStringLiteral("853"))});
    table.resize(600, 300);
    table.show();
    auto* header = qobject_cast<CheckBoxHeader*>(table.tableWidget()->horizontalHeader());
    QVERIFY(header);

    QVERIFY(!header->accessibleName().isEmpty());
    QCOMPARE(header->accessibleDescription(), QStringLiteral("No rows selected"));
    table.setSelectedIds({QStringLiteral("r2")});
    QCOMPARE(header->accessibleDescription(), QStringLiteral("1 row(s) selected"));
    table.setSelectedIds({QStringLiteral("r0"), QStringLiteral("r1"), QStringLiteral("r2")});
    QCOMPARE(header->accessibleDescription(), QStringLiteral("All rows selected"));
    table.clearSelection();
    QCOMPARE(header->accessibleDescription(), QStringLiteral("No rows selected"));
}

void TestSelectableTable::selectAllShortcutSelectsAllInView() {
    QWidget window;
    auto* layout = new QVBoxLayout(&window);
    auto* table = new SelectableTable(QStringLiteral("tests/select-all"),
                                      QStringLiteral("Test table"), &window);
    layout->addWidget(table);
    table->setColumns({{QStringLiteral("Name")}, {QStringLiteral("Port"), /*numeric=*/true}});
    table->setRows({testRow(QStringLiteral("r0"), QStringLiteral("53")),
                   testRow(QStringLiteral("r1"), QStringLiteral("443")),
                   testRow(QStringLiteral("r2"), QStringLiteral("853"))});
    table->setSelectedIds({QStringLiteral("r1")});
    window.resize(600, 400);
    window.show();
    window.activateWindow();
    QTableWidget* view = table->tableWidget();
    view->setFocus();
    QTRY_VERIFY(view->hasFocus());
    QTest::keyClick(view, Qt::Key_A, Qt::ControlModifier);
    QCOMPARE(table->selectedIds(), (QStringList{QStringLiteral("r0"), QStringLiteral("r1"),
                                              QStringLiteral("r2")}));
}

void TestSelectableTable::selectAllShortcutDoesNotHijackTextInputs() {
    QWidget window;
    auto* layout = new QVBoxLayout(&window);
    auto* table = new SelectableTable(QStringLiteral("tests/select-all-scoped"),
                                      QStringLiteral("Test table"), &window);
    layout->addWidget(table);
    auto* edit = new QLineEdit(&window);
    layout->addWidget(edit);
    table->setColumns({{QStringLiteral("Name")}, {QStringLiteral("Port"), /*numeric=*/true}});
    table->setRows({testRow(QStringLiteral("r0"), QStringLiteral("53")),
                   testRow(QStringLiteral("r1"), QStringLiteral("443")),
                   testRow(QStringLiteral("r2"), QStringLiteral("853"))});
    table->setSelectedIds({QStringLiteral("r1")});
    edit->setText(QStringLiteral("hello"));
    window.resize(600, 400);
    window.show();
    window.activateWindow();
    edit->setFocus();
    QTRY_VERIFY(edit->hasFocus());
    QTest::keyClick(edit, Qt::Key_A, Qt::ControlModifier);
    QCOMPARE(edit->selectedText(), QStringLiteral("hello"));
    QCOMPARE(table->selectedIds(), QStringList{QStringLiteral("r1")});
}

void TestSelectableTable::portColumnSortsNumerically() {
    SelectableTable table(QStringLiteral("tests/sort-numeric"), QStringLiteral("Test table"));
    table.setColumns({{QStringLiteral("Name")}, {QStringLiteral("Port"), /*numeric=*/true}});
    table.setRows({{QStringLiteral("a"), {QStringLiteral("a"), QStringLiteral("443")}, {QString(), 443.0}},
                   {QStringLiteral("b"), {QStringLiteral("b"), QStringLiteral("53")}, {QString(), 53.0}},
                   {QStringLiteral("c"), {QStringLiteral("c"), QStringLiteral("Default")}, {QString(), 0.0}}});
    table.tableWidget()->sortItems(2, Qt::AscendingOrder);  // widget column 2 = data column Port
    QCOMPARE(visualIdOrder(table.tableWidget()),
             (QStringList{QStringLiteral("c"), QStringLiteral("b"), QStringLiteral("a")}));
}
void TestSelectableTable::dateColumnSortsChronologically() {
    SelectableTable table(QStringLiteral("tests/sort-date"), QStringLiteral("Test table"));
    table.setColumns({{QStringLiteral("Name")}, {QStringLiteral("Seen"), /*numeric=*/false, /*date=*/true}});
    const QDateTime older(QDate(2023, 12, 31), QTime(12, 0));
    const QDateTime middle(QDate(2024, 1, 1), QTime(12, 0));
    const QDateTime newer(QDate(2024, 1, 2), QTime(12, 0));
    table.setRows({{QStringLiteral("x"), {QStringLiteral("x"), QStringLiteral("2 Jan 2024")}, {QString(), newer}},
                   {QStringLiteral("y"), {QStringLiteral("y"), QStringLiteral("31 Dec 2023")}, {QString(), older}},
                   {QStringLiteral("z"), {QStringLiteral("z"), QStringLiteral("1 Jan 2024")}, {QString(), middle}}});
    table.tableWidget()->sortItems(2, Qt::AscendingOrder);
    QCOMPARE(visualIdOrder(table.tableWidget()),
             (QStringList{QStringLiteral("y"), QStringLiteral("z"), QStringLiteral("x")}));
}
void TestSelectableTable::textColumnSortsLocaleAwareCaseInsensitive() {
    SelectableTable table(QStringLiteral("tests/sort-text"), QStringLiteral("Test table"));
    table.setColumns({{QStringLiteral("Name")}});
    table.setRows({{QStringLiteral("g"), {QStringLiteral("Gamma")}, {}},
                   {QStringLiteral("a"), {QStringLiteral("alpha")}, {}},
                   {QStringLiteral("b"), {QStringLiteral("Beta")}, {}}});
    table.tableWidget()->sortItems(1, Qt::AscendingOrder);
    QCOMPARE(visualIdOrder(table.tableWidget()),
             (QStringList{QStringLiteral("a"), QStringLiteral("b"), QStringLiteral("g")}));
}

void TestSelectableTable::columnsHaveMinimumWidthAndResizeCursor() {
    SelectableTable table(QStringLiteral("tests/columns"), QStringLiteral("Test table"));
    table.setColumns({{QStringLiteral("Name")}, {QStringLiteral("Port"), /*numeric=*/true}});
    table.setRows({testRow(QStringLiteral("a"), QStringLiteral("53"))});
    table.resize(600, 300);
    table.show();
    QTableWidget* view = table.tableWidget();
    QHeaderView* header = view->horizontalHeader();

    QVERIFY(header->minimumSectionSize() >= 72);
    view->setColumnWidth(1, 5);
    QVERIFY(view->columnWidth(1) >= 72);
    const QPoint border(header->sectionViewportPosition(1) + header->sectionSize(1),
                        header->viewport()->height() / 2);
    QTest::mouseMove(header->viewport(), border);
    QCOMPARE(header->cursor().shape(), Qt::SplitHCursor);
}
void TestSelectableTable::doubleClickBorderAutoFits() {
    SelectableTable table(QStringLiteral("tests/autofit"), QStringLiteral("Test table"));
    table.setColumns({{QStringLiteral("Name")}, {QStringLiteral("Port"), /*numeric=*/true}});
    table.setRows({testRow(QStringLiteral("a rather long upstream server name"), QStringLiteral("53"))});
    table.resize(600, 300);
    table.show();
    QTableWidget* view = table.tableWidget();
    QHeaderView* header = view->horizontalHeader();

    view->setColumnWidth(1, 72);
    const int expected = qBound(72, table.columnContentWidth(1), 400);
    QVERIFY(expected > 72);
    const QPoint border(header->sectionViewportPosition(1) + header->sectionSize(1),
                        header->viewport()->height() / 2);
    QTest::mouseDClick(header->viewport(), Qt::LeftButton, Qt::NoModifier, border);
    QCOMPARE(view->columnWidth(1), expected);
}

void TestSelectableTable::columnsAutoFitToContentOnFill() {
    SelectableTable table(QStringLiteral("tests/autofit-on-fill"), QStringLiteral("Test table"));
    table.setColumns({{QStringLiteral("Name")}, {QStringLiteral("Port"), /*numeric=*/true}});
    table.setRows({testRow(QStringLiteral("a rather long upstream server name"), QStringLiteral("53"))});
    table.resize(600, 300);
    table.show();
    QTableWidget* view = table.tableWidget();
    table.setRows({testRow(QStringLiteral("a rather long upstream server name"), QStringLiteral("53"))});
    for (int c = 1; c < view->columnCount(); ++c) {
        const int expected = qBound(72, table.columnContentWidth(c), 400);
        QCOMPARE(view->columnWidth(c), expected);
    }
    QVERIFY(view->columnWidth(1) > 72);  // long content actually widened the column
}

void TestSelectableTable::columnStatePersistsPerTable() {
    {
        SelectableTable a(QStringLiteral("tests/persist-a"), QStringLiteral("A"));
        a.setColumns({{QStringLiteral("Name")}, {QStringLiteral("Port"), true}, {QStringLiteral("Status")}});
        a.tableWidget()->setColumnWidth(1, 240);
        a.tableWidget()->horizontalHeader()->moveSection(2, 0);
    }
    {
        SelectableTable b(QStringLiteral("tests/persist-b"), QStringLiteral("B"));
        b.setColumns({{QStringLiteral("Name")}, {QStringLiteral("Port"), true}, {QStringLiteral("Status")}});
        QCOMPARE(b.tableWidget()->columnWidth(1),
                 b.tableWidget()->horizontalHeader()->defaultSectionSize());
        QCOMPARE(b.tableWidget()->horizontalHeader()->visualIndex(2), 2);
    }
    {
        SelectableTable a(QStringLiteral("tests/persist-a"), QStringLiteral("A"));
        a.setColumns({{QStringLiteral("Name")}, {QStringLiteral("Port"), true}, {QStringLiteral("Status")}});
        QCOMPARE(a.tableWidget()->columnWidth(1), 240);
        QCOMPARE(a.tableWidget()->horizontalHeader()->visualIndex(2), 0);
    }
}

void TestSelectableTable::headerExposesSelectionAndSortState() {
    SelectableTable table(QStringLiteral("tests/a11y"), QStringLiteral("Upstream servers"));
    table.setColumns({{QStringLiteral("Name")}, {QStringLiteral("Port"), /*numeric=*/true}});
    table.setRows({testRow(QStringLiteral("a"), QStringLiteral("53")),
                   testRow(QStringLiteral("b"), QStringLiteral("443"))});
    QTableWidget* view = table.tableWidget();
    QCOMPARE(view->accessibleName(), QStringLiteral("Upstream servers"));
    QHeaderView* header = view->horizontalHeader();
    QVERIFY(!header->accessibleName().isEmpty());
    QCOMPARE(header->accessibleDescription(), QStringLiteral("No rows selected"));
    table.setSelectedIds({QStringLiteral("a")});
    QCOMPARE(header->accessibleDescription(), QStringLiteral("1 row(s) selected"));
    table.setSelectedIds({QStringLiteral("a"), QStringLiteral("b")});
    QCOMPARE(header->accessibleDescription(), QStringLiteral("All rows selected"));
    view->sortItems(1, Qt::AscendingOrder);
    QCOMPARE(view->model()->headerData(1, Qt::Horizontal, Qt::AccessibleDescriptionRole).toString(),
             QStringLiteral("sorted ascending"));
    view->sortItems(1, Qt::DescendingOrder);
    QCOMPARE(view->model()->headerData(1, Qt::Horizontal, Qt::AccessibleDescriptionRole).toString(),
             QStringLiteral("sorted descending"));
}

QTEST_MAIN(TestSelectableTable)
#include "test_selectabletable.moc"
