#include <QtTest/QtTest>

#include <QCheckBox>
#include <QComboBox>
#include <QCoreApplication>
#include <QDialogButtonBox>
#include <QGroupBox>
#include <QLineEdit>
#include <QSpinBox>
#include <QStyle>
#include <QStyleOptionViewItem>
#include <QIcon>
#include <QImage>
#include <QLabel>
#include <QLayout>
#include <QListWidget>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QSizePolicy>
#include <QSignalSpy>
#include <QStatusBar>
#include <QItemSelectionModel>
#include <QTableWidget>
#include <QTabWidget>
#include <QSettings>
#include <QStringList>
#include <QFile>
#include <QDir>
#include <QProcess>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTranslator>
#include <QXmlStreamWriter>

#include <array>
#include <tuple>
#include <utility>

#include "core/config/Config.h"
#include "ui/models/DeletionPlan.h"
#include "ui/models/QueryLogSettings.h"
#include "ui/models/ServerTestSummary.h"
#include "ui/theme/Theme.h"
#include "ui/shell/ServiceStatus.h"
#include "ui/shell/StatusPresenter.h"
#include "ui/widgets/ForwardProxyStatusWidget.h"
#include "ui/widgets/HelpButton.h"
#include "ui/theme/Localization.h"
#include "ui/dialogs/PoolDialog.h"
#include "ui/dialogs/QueryDetailsDialog.h"
#include "ui/dialogs/ServerDialog.h"
#include "ui/dialogs/WizardDialog.h"
#include "ui/widgets/StatusMetricsWidget.h"
#include "ui/pages/OverviewPage.h"
#include "ui/pages/QueryLogPage.h"
#include "ui/pages/RulesPage.h"
#include "ui/pages/ServersPoolsPage.h"
#include "ui/widgets/SelectableTable.h"
#include "ui/pages/SettingsPage.h"
#include "ui/pages/SystemLogPage.h"

namespace {

template <typename T>
T* accessibleChild(QWidget& parent, const QString& name) {
    for (auto* child : parent.findChildren<T*>()) {
        if (child->accessibleName() == name) return child;
    }
    return nullptr;
}

QPushButton* button(QWidget& parent, const QString& text) {
    for (auto* child : parent.findChildren<QPushButton*>()) {
        if (child->text() == text) return child;
    }
    return nullptr;
}

class ApplicationLayoutDirectionGuard {
public:
    ApplicationLayoutDirectionGuard() : original_(QApplication::layoutDirection()) {}
    ~ApplicationLayoutDirectionGuard() { QApplication::setLayoutDirection(original_); }

    ApplicationLayoutDirectionGuard(const ApplicationLayoutDirectionGuard&) = delete;
    ApplicationLayoutDirectionGuard& operator=(const ApplicationLayoutDirectionGuard&) = delete;

private:
    Qt::LayoutDirection original_;
};

// Click point for a row's checkbox, derived from the style's check-indicator rect
// over the item's visual rect (project pitfall: never hardcode pixels).
QPoint checkIndicatorPoint(QTableWidget* view, int row) {
    QStyleOptionViewItem opt;
    opt.initFrom(view);
    opt.widget = view;
    opt.features = QStyleOptionViewItem::HasCheckIndicator | QStyleOptionViewItem::HasDisplay;
    opt.rect = view->visualItemRect(view->item(row, 0));
    return view->style()->subElementRect(QStyle::SE_ItemViewItemCheckIndicator, &opt, view).center();
}

// SelectableTable persists column state in per-user QSettings; keep every test's writes
// inside a throwaway directory instead of the Windows registry (project pitfall).
struct SettingsIsolation {
    QTemporaryDir dir;
    SettingsIsolation() {
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, dir.path());
    }
};

Config routingConfig() {
    Config config;
    UpstreamConfig upstream;
    upstream.name = "offline";
    upstream.type = "dot";
    upstream.address = "resolver.example";
    upstream.port = 8853;
    upstream.stamp = "opaque-stamp";
    upstream.bootstrapIps = {"192.0.2.1", "2001:db8::1"};
    upstream.sni = "tls.example";
    upstream.tlsVerify = false;
    upstream.proxy = "opaque-relay";
    config.upstreams = {upstream};
    PoolConfig pool;
    pool.name = "priority";
    pool.strategy = "failover";
    pool.servers = {"offline"};
    config.pools = {pool};
    RuleConfig rule;
    rule.name = "route";
    rule.hostnames = {"*.example", "*.invalid"};
    rule.pattern = "legacy.example";
    rule.target = "priority";
    rule.upstream = "offline";
    rule.localIp = "192.0.2.2";
    rule.interfaceGuid = "offline-interface";
    rule.queryType = "AAAA";
    rule.dnssecMode = "ignore";
    rule.hostsFile = "offline-hosts";
    config.rules = {rule, rule, rule};
    config.rules[1].name = "second";
    config.rules[2].name = "third";
    config.defaultTarget = "priority";
    config.defaultUpstream = "offline";
    return config;
}

auto upstreamFields(const UpstreamConfig& u) {
    return std::tie(u.name, u.type, u.address, u.stamp, u.port, u.bootstrapIps,
                    u.sni, u.tlsVerify, u.proxy);
}

auto ruleFields(const RuleConfig& r) {
    return std::tie(r.name, r.hostnames, r.pattern, r.action, r.blockMode, r.target,
                    r.upstream, r.localIp, r.interfaceGuid, r.queryType, r.dnssecMode, r.hostsFile);
}

enum class ValidatorFault {
    None,
    MissingInventoryMessage,
    ExtraCatalogMessage,
    DuplicateCatalogMessage,
    MissingCatalog,
    WrongPluralFormCount,
    PluralPlaceholderMismatch,
    EmptyPluralForm,
    NoPluralForms,
    UnfinishedPluralForm,
    UnfinishedTranslation,
    IncorrectLanguage,
    MisnestedMarkup,
};

constexpr std::array<std::pair<const char*, const char*>, 13> kValidatorLocales{{
    {"de", "de_DE"}, {"ar", "ar"}, {"fa", "fa"}, {"zh_CN", "zh_CN"},
    {"ko", "ko"}, {"ja", "ja"}, {"es", "es"}, {"ru", "ru"},
    {"hi", "hi"}, {"ms", "ms"}, {"hy", "hy"}, {"tr", "tr"}, {"fr", "fr_FR"},
}};
constexpr std::array<std::pair<const char*, int>, 13> kQtNumerusFormCounts{{
    {"de", 2}, {"ar", 6}, {"fa", 1}, {"zh_CN", 1}, {"ko", 1}, {"ja", 1},
    {"es", 2}, {"ru", 3}, {"hi", 2}, {"ms", 1}, {"hy", 2}, {"tr", 1}, {"fr", 2},
}};

int qtNumerusFormCount(const QString& locale) {
    for (const auto& [code, count] : kQtNumerusFormCounts) {
        if (locale == QString::fromLatin1(code)) return count;
    }
    return 0;
}

void writeTsMessage(QXmlStreamWriter& xml, const QString& source, bool numerus,
                    const QStringList& forms, bool includeTranslation,
                    bool unfinishedTranslation = false, bool unfinishedSecondForm = false) {
    xml.writeStartElement(QStringLiteral("message"));
    if (numerus) xml.writeAttribute(QStringLiteral("numerus"), QStringLiteral("yes"));
    xml.writeTextElement(QStringLiteral("source"), source);
    if (includeTranslation) {
        xml.writeStartElement(QStringLiteral("translation"));
        if (unfinishedTranslation) {
            xml.writeAttribute(QStringLiteral("type"), QStringLiteral("unfinished"));
        }
        if (numerus) {
            for (qsizetype index = 0; index < forms.size(); ++index) {
                xml.writeStartElement(QStringLiteral("numerusform"));
                if (unfinishedSecondForm && index == 1) {
                    xml.writeAttribute(QStringLiteral("type"), QStringLiteral("unfinished"));
                }
                xml.writeCharacters(forms.at(index));
                xml.writeEndElement();
            }
        } else if (!forms.isEmpty()) {
            xml.writeCharacters(forms.front());
        }
        xml.writeEndElement();
    }
    xml.writeEndElement();
}

bool writeValidatorFixtures(const QString& root, ValidatorFault fault) {
    const QString translationsDir = QDir(root).filePath(QStringLiteral("translations"));
    if (QDir(translationsDir).exists() && !QDir(translationsDir).removeRecursively()) return false;
    if (!QDir().mkpath(translationsDir)) return false;

    const auto writeFile = [&](const QString& path, const QString& language, bool inventory,
                               const QString& locale) {
        QFile file(path);
        if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) return false;
        QXmlStreamWriter xml(&file);
        xml.setAutoFormatting(true);
        xml.writeStartDocument();
        xml.writeDTD(QStringLiteral("<!DOCTYPE TS>"));
        xml.writeStartElement(QStringLiteral("TS"));
        xml.writeAttribute(QStringLiteral("version"), QStringLiteral("2.1"));
        xml.writeAttribute(QStringLiteral("language"), language);
        xml.writeStartElement(QStringLiteral("context"));
        xml.writeTextElement(QStringLiteral("name"), QStringLiteral("ValidatorFixture"));

        writeTsMessage(xml, QStringLiteral("Configure server %1"), false,
                       {QStringLiteral("Configure server %1")}, !inventory);
        if (!inventory && fault == ValidatorFault::DuplicateCatalogMessage &&
            locale == QStringLiteral("de")) {
            writeTsMessage(xml, QStringLiteral("Configure server %1"), false,
                           {QStringLiteral("Configure server %1")}, true);
        }
        QString richTranslation = QStringLiteral("<b><i>Secure DNS</i></b>");
        if (fault == ValidatorFault::MisnestedMarkup && locale == QStringLiteral("de")) {
            richTranslation = QStringLiteral("<b><i>Secure DNS</b></i>");
        }
        writeTsMessage(xml, QStringLiteral("<b><i>Secure DNS</i></b>"), false,
                       {richTranslation}, !inventory);

        QStringList pluralForms;
        const int requiredPluralForms = qtNumerusFormCount(locale);
        for (int index = 0; index < requiredPluralForms; ++index) {
            pluralForms << (index == 0 ? QStringLiteral("%n DNS record")
                                       : QStringLiteral("%n DNS records"));
        }
        if (fault == ValidatorFault::WrongPluralFormCount && locale == QStringLiteral("de")) {
            pluralForms.removeLast();
        } else if (fault == ValidatorFault::PluralPlaceholderMismatch && locale == QStringLiteral("de")) {
            pluralForms[1] = QStringLiteral("DNS records");
        } else if (fault == ValidatorFault::EmptyPluralForm && locale == QStringLiteral("de")) {
            pluralForms[1].clear();
        } else if (fault == ValidatorFault::NoPluralForms && locale == QStringLiteral("de")) {
            pluralForms.clear();
        }
        writeTsMessage(xml, QStringLiteral("%n DNS record(s)"), true, pluralForms, !inventory,
                       fault == ValidatorFault::UnfinishedTranslation && locale == QStringLiteral("de"),
                       fault == ValidatorFault::UnfinishedPluralForm && locale == QStringLiteral("de"));

        if (inventory || fault != ValidatorFault::MissingInventoryMessage) {
            writeTsMessage(xml, QStringLiteral("Inventory-only message"), false,
                           {QStringLiteral("Inventory-only translation")}, !inventory);
        }
        if (!inventory && fault == ValidatorFault::ExtraCatalogMessage && locale == QStringLiteral("de")) {
            writeTsMessage(xml, QStringLiteral("Unexpected catalog message"), false,
                           {QStringLiteral("Unexpected catalog translation")}, true);
        }

        xml.writeEndElement(); // context
        xml.writeEndElement(); // TS
        xml.writeEndDocument();
        return !xml.hasError();
    };

    if (!writeFile(QDir(root).filePath(QStringLiteral("source-inventory.ts")),
                   QStringLiteral("en_US"), true, QString())) {
        return false;
    }
    for (const auto& [locale, expectedLanguage] : kValidatorLocales) {
        if (fault == ValidatorFault::MissingCatalog && QString::fromLatin1(locale) == QStringLiteral("fr")) {
            continue;
        }
        QString language = QString::fromLatin1(expectedLanguage);
        if (fault == ValidatorFault::IncorrectLanguage && QString::fromLatin1(locale) == QStringLiteral("de")) {
            language = QStringLiteral("de");
        }
        const QString path = QDir(translationsDir).filePath(
            QStringLiteral("9ns_%1.ts").arg(QString::fromLatin1(locale)));
        if (!writeFile(path, language, false, QString::fromLatin1(locale))) return false;
    }
    return true;
}

struct ValidatorRun {
    bool started = false;
    bool finished = false;
    int exitCode = -1;
    QString output;
};
bool pythonExpectsPosixPaths(const QString& python) {
    QProcess probe;
    probe.start(python, {QStringLiteral("-c"), QStringLiteral("import sys; print(sys.platform)")});
    if (!probe.waitForFinished(5000)) return false;
    const QString platform = QString::fromLocal8Bit(probe.readAllStandardOutput()).trimmed();
    return platform == QStringLiteral("msys") || platform == QStringLiteral("cygwin");
}

QString forPython(const QString& path, bool posixPaths) {
    if (!posixPaths || path.size() < 2 || path.at(1) != QLatin1Char(':')) return path;
    return QLatin1Char('/') + path.left(1).toLower() + path.mid(2);
}

ValidatorRun runTranslationValidator(const QString& python, const QString& sourceRoot,
                                     const QString& fixtureRoot) {
    ValidatorRun result;
    QProcess process;
    const QString script = QDir(sourceRoot).filePath(QStringLiteral("scripts/validate_translations.py"));
    const QString inventory = QDir(fixtureRoot).filePath(QStringLiteral("source-inventory.ts"));
    const QString translations = QDir(fixtureRoot).filePath(QStringLiteral("translations"));
    const bool posixPaths = pythonExpectsPosixPaths(python);
    process.start(python, {forPython(script, posixPaths), QStringLiteral("--source-inventory"),
                           forPython(inventory, posixPaths), QStringLiteral("--translations-dir"),
                           forPython(translations, posixPaths)});
    result.started = process.waitForStarted(5000);
    if (result.started) {
        result.finished = process.waitForFinished(30000);
        result.output = QString::fromLocal8Bit(process.readAllStandardOutput()) +
                        QString::fromLocal8Bit(process.readAllStandardError());
        if (result.finished && process.exitStatus() == QProcess::NormalExit) {
            result.exitCode = process.exitCode();
        }
    }
    return result;
}

} // namespace

class TestSettingsPages : public QObject {
    Q_OBJECT

private slots:
    void pagesRenderAtSmallSizesAndSettingsScroll();
    void settingsRoundTripPreservesRouting();
    void helpOpensPlainPopup();
    void settingsHaveOneHelpPerHeading();
    void routingAndLogsHaveSectionHelp();
    void dialogsHaveSectionHelp();
    void proxySettingsExplainRolesAndUseTypeSpecificDefaultPorts();
    void languageSelectorPersistsAndCatalogsLoad();
    void languageDirectionSupportsRtlAndLtr();
    void qtNumerusCatalogSelectsSingularAndPluralForms();
    void translationValidatorRejectsCatalogEdgeCases();
    void settingsActionsAreIndependentSignals();
    void serviceStatusShowsEnabledAndErrorStates();
    void footerServiceStatusShowsRunningNotice();
    void unresponsiveServersAndPoolsAreRed();
    void rulesSelectionAndMoveSignals();
    void protectedLastRow() {
        RulesPage page;
        RuleConfig ordinary, last;
        ordinary.name = "Default";
        last.name = "Renamed";
        last.hostnames = {"*"};
        last.isDefaultRule = true;
        page.setRules({ordinary, last});
        page.selectRow(1);
        auto* table = page.findChild<QTableWidget*>();
        QVERIFY(table && table->item(1, 3));
        QCOMPARE(table->item(1, 3)->text(), QStringLiteral("Default"));
        QVERIFY(button(page, QString::fromUtf8("Edit…"))->isEnabled());
        QVERIFY(!button(page, "Delete")->isEnabled());
        QVERIFY(!button(page, "Move Up")->isEnabled());
        page.selectRow(0);
        QVERIFY(button(page, "Delete")->isEnabled());
        QVERIFY(!button(page, "Move Down")->isEnabled());
    }
    void poolMoveButtonsTrackSelectionBoundaries();
    void poolMemberPickerSupportsSearchAndBulkSelection();
    void poolMemberGreenCheckReplacesCheckbox();
    void footerMetricsAdaptToNarrowWidths();
    void footerForwardProxyStatusShowsBothStates();
    void defaultTargetPopulationIsSilent();
    void serverAndPoolSelection();
    void serversFormIncludesRulesTab();
    void editPrefersTheSelectedRecord();
    void sortedRoutingRows();
    void selectAllShortcut();
    void checkboxSelectionUsesAssetAndSurvivesSort();
    void bulkDeletePlanReportsDependents();
    void bulkDeleteFlowEmitsWithIdsAndResets();
    void bulkTestKeepsSelectionAndReportsPerRow();
    void bulkTestSummaryAggregatesFailures();
    void queryLogSettingPersistsAndApplies();
    void overviewLatencyTransitions();
    void systemLogAppendAndClear();
    void dnsBehaviorInDnsTab();
};

void TestSettingsPages::pagesRenderAtSmallSizesAndSettingsScroll() {
    const SettingsIsolation isolation;
    OverviewPage overview;
    SettingsPage settings;
    RulesPage rules;
    ServersPoolsPage servers;
    SystemLogPage log;
    const Config config = routingConfig();
    overview.setMetrics(123, 7, 2.5, 42.5);
    overview.setUpstreamCount(1);
    overview.setUpstreamRow(0, "offline", "dot", "resolver.example");
    settings.setValues(config);
    rules.setRules(config.rules);
    servers.setUpstreams(config.upstreams);
    servers.setPools(config.pools);
    log.appendLine(QStringLiteral("Offline diagnostics"));

    for (QWidget* page : {static_cast<QWidget*>(&overview), static_cast<QWidget*>(&settings),
                          static_cast<QWidget*>(&rules), static_cast<QWidget*>(&servers),
                          static_cast<QWidget*>(&log)}) {
        for (const QSize size : {QSize(480, 320), QSize(640, 480)}) {
            page->resize(size);
            page->show();
            QCoreApplication::processEvents();
            QImage image(page->size(), QImage::Format_ARGB32_Premultiplied);
            image.fill(Qt::transparent);
            const QImage blank = image.copy();
            page->render(&image);
            QVERIFY(!image.isNull());
            QVERIFY(image != blank);
            page->hide();
        }
    }

    auto* scroll = settings.findChild<QScrollArea*>();
    QVERIFY(scroll);
    QVERIFY(scroll->widgetResizable());
    QVERIFY(scroll->widget());
    settings.resize(480, 240);
    settings.show();
    QCoreApplication::processEvents();
    QVERIFY(scroll->verticalScrollBar()->maximum() > 0);
    scroll->verticalScrollBar()->setValue(scroll->verticalScrollBar()->maximum());
    QCOMPARE(scroll->verticalScrollBar()->value(), scroll->verticalScrollBar()->maximum());
}

void TestSettingsPages::settingsRoundTripPreservesRouting() {
    SettingsPage page;
    QSignalSpy save(&page, &SettingsPage::saveRequested);
    QVERIFY(save.isValid());
    const Config original = routingConfig();
    const std::string levels[] = {"error", "info", "debug"};
    for (int i = 0; i < 3; ++i) {
        Config input;
        input.listenPort = i == 0 ? 1 : (i == 1 ? 5353 : 65535);
        input.cacheEntries = i == 0 ? 0 : (i == 1 ? 12345 : 1000000);
        input.minTtl = i == 0 ? 0 : 17;
        input.maxTtl = i == 0 ? 0 : 86400;
        input.negativeTtl = i == 0 ? 0 : 123;
        input.systemDns = i != 0;
        input.ipv6Loopback = i == 0;
        input.preventDnsLeaks = i != 0;
        input.dnssecValidation = i == 0;
        input.autostart = i != 0;
        input.closeToTray = i == 0;
        input.forwardProxy.enabled = i != 0;
        input.forwardProxy.port = i == 0 ? 1 : (i == 1 ? 1080 : 65535);
        input.forwardProxy.username = i == 0 ? "" : " local user ";
        input.forwardProxy.password = i == 0 ? "" : " secret password ";
        input.forwardProxy.maxClients = i == 0 ? 1 : (i == 1 ? 128 : 1024);
        input.forwardProxy.idleTimeoutSeconds = i == 0 ? 5 : (i == 1 ? 120 : 3600);
        input.forwardProxy.allowPlainHttp = i != 0;
        input.upstreamProxy.enabled = i != 0;
        input.upstreamProxy.type = i == 2 ? "http" : "socks5";
        input.upstreamProxy.address = i == 0 ? "" : "proxy.corp.example";
        input.upstreamProxy.port = i == 0 ? 0 : (i == 1 ? 1080 : 8080);
        input.upstreamProxy.username = i == 0 ? "" : "user";
        input.upstreamProxy.password = i == 0 ? "" : "pass";
        input.logLevel = levels[i];
        input.logFile = i == 0 ? "" : "offline-log.txt";
        page.setValues(input);
        Config output = original;
        page.applyTo(output);
        QCOMPARE(output.listenPort, input.listenPort);
        QCOMPARE(output.cacheEntries, input.cacheEntries);
        QCOMPARE(output.minTtl, input.minTtl);
        QCOMPARE(output.maxTtl, input.maxTtl);
        QCOMPARE(output.negativeTtl, input.negativeTtl);
        QCOMPARE(output.systemDns, input.systemDns);
        QCOMPARE(output.ipv6Loopback, input.ipv6Loopback);
        QCOMPARE(output.preventDnsLeaks, input.preventDnsLeaks);
        QCOMPARE(output.dnssecValidation, input.dnssecValidation);
        QCOMPARE(output.autostart, input.autostart);
        QCOMPARE(output.closeToTray, input.closeToTray);
        QCOMPARE(output.forwardProxy.enabled, input.forwardProxy.enabled);
        QCOMPARE(output.forwardProxy.port, input.forwardProxy.port);
        QCOMPARE(output.forwardProxy.username, input.forwardProxy.username);
        QCOMPARE(output.forwardProxy.password, input.forwardProxy.password);
        QCOMPARE(output.forwardProxy.maxClients, input.forwardProxy.maxClients);
        QCOMPARE(output.forwardProxy.idleTimeoutSeconds, input.forwardProxy.idleTimeoutSeconds);
        QCOMPARE(output.forwardProxy.allowPlainHttp, input.forwardProxy.allowPlainHttp);
        // An empty upstream address with port 0 means "not configured": the page substitutes the
        // default port, so only compare the port when the input had one.
        QCOMPARE(output.upstreamProxy.enabled, input.upstreamProxy.enabled);
        QCOMPARE(output.upstreamProxy.type, input.upstreamProxy.type);
        QCOMPARE(output.upstreamProxy.address, input.upstreamProxy.address);
        if (input.upstreamProxy.port != 0) QCOMPARE(output.upstreamProxy.port, input.upstreamProxy.port);
        QCOMPARE(output.upstreamProxy.username, input.upstreamProxy.username);
        QCOMPARE(output.upstreamProxy.password, input.upstreamProxy.password);
        auto* upstreamEnabled = page.findChild<QCheckBox*>("upstreamProxyEnabled");
        auto* upstreamType = page.findChild<QComboBox*>("upstreamProxyType");
        auto* upstreamAddress = page.findChild<QLineEdit*>("upstreamProxyAddress");
        auto* upstreamPort = page.findChild<QSpinBox*>("upstreamProxyPort");
        auto* upstreamUser = page.findChild<QLineEdit*>("upstreamProxyUsername");
        auto* upstreamPass = page.findChild<QLineEdit*>("upstreamProxyPassword");
        auto* maxClients = page.findChild<QSpinBox*>("forwardProxyMaxClients");
        auto* idle = page.findChild<QSpinBox*>("forwardProxyIdleTimeout");
        auto* plainHttp = page.findChild<QCheckBox*>("forwardProxyAllowPlainHttp");
        QVERIFY(upstreamEnabled && upstreamType && upstreamAddress && upstreamPort &&
                upstreamUser && upstreamPass && maxClients && idle && plainHttp);
        QCOMPARE(upstreamPass->echoMode(), QLineEdit::Password);
        QCOMPARE(upstreamAddress->isEnabled(), input.upstreamProxy.enabled);
        QCOMPARE(upstreamPort->isEnabled(), input.upstreamProxy.enabled);
        QCOMPARE(plainHttp->isEnabled(), input.forwardProxy.enabled);
        QCOMPARE(maxClients->isEnabled(), input.forwardProxy.enabled);
        QCOMPARE(idle->isEnabled(), input.forwardProxy.enabled);
        auto* enabled = page.findChild<QCheckBox*>("forwardProxyEnabled");
        auto* port = page.findChild<QSpinBox*>("forwardProxyPort");
        auto* username = page.findChild<QLineEdit*>("forwardProxyUsername");
        auto* password = page.findChild<QLineEdit*>("forwardProxyPassword");
        QVERIFY(enabled && port && username && password);
        QCOMPARE(password->echoMode(), QLineEdit::Password);
        QCOMPARE(port->isEnabled(), input.forwardProxy.enabled);
        QCOMPARE(username->isEnabled(), input.forwardProxy.enabled);
        QCOMPARE(password->isEnabled(), input.forwardProxy.enabled);
        enabled->setChecked(!input.forwardProxy.enabled);
        QCOMPARE(port->isEnabled(), !input.forwardProxy.enabled);
        QCOMPARE(username->isEnabled(), !input.forwardProxy.enabled);
        QCOMPARE(password->isEnabled(), !input.forwardProxy.enabled);
        QCOMPARE(output.logLevel, input.logLevel);
        QCOMPARE(output.logFile, input.logFile);
        QCOMPARE(output.defaultTarget, original.defaultTarget);
        QCOMPARE(output.defaultUpstream, original.defaultUpstream);
        QCOMPARE(output.upstreams.size(), original.upstreams.size());
        for (size_t row = 0; row < output.upstreams.size(); ++row)
            QVERIFY(upstreamFields(output.upstreams[row]) == upstreamFields(original.upstreams[row]));
        QCOMPARE(output.pools.size(), original.pools.size());
        for (size_t row = 0; row < output.pools.size(); ++row) {
            QCOMPARE(output.pools[row].name, original.pools[row].name);
            QCOMPARE(output.pools[row].strategy, original.pools[row].strategy);
            QCOMPARE(output.pools[row].servers, original.pools[row].servers);
        }
        QCOMPARE(output.rules.size(), original.rules.size());
        for (size_t row = 0; row < output.rules.size(); ++row)
            QVERIFY(ruleFields(output.rules[row]) == ruleFields(original.rules[row]));
    }
    QCOMPARE(save.count(), 0);
}

void TestSettingsPages::helpOpensPlainPopup() {
    HelpButton help(QStringLiteral("First"));
    help.show();
    help.setHelpText(QStringLiteral("Use <example> & save."));
    QSignalSpy requested(&help, &HelpButton::helpRequested);
    QTest::keyClick(&help, Qt::Key_Space);
    QCOMPARE(requested.count(), 1);
    auto* popup = QApplication::activePopupWidget();
    QVERIFY(popup);
    QVERIFY(!QApplication::activeModalWidget());
    auto* label = popup->findChild<QLabel*>();
    QVERIFY(label && label->wordWrap());
    QCOMPARE(label->textFormat(), Qt::PlainText);
    QCOMPARE(label->text(), help.helpText());
    QCOMPARE(help.accessibleDescription(), help.helpText());
    QTest::keyClick(popup, Qt::Key_Escape);
    QVERIFY(!QApplication::activePopupWidget());
}

void TestSettingsPages::settingsHaveOneHelpPerHeading() {
    const SettingsIsolation isolation;
    SettingsPage page;
    page.setValues(Config{});
    const auto cards = page.findChildren<QFrame*>("settingsCard");
    QVERIFY(!cards.isEmpty());
    for (auto* card : cards) {
        const auto buttons = card->findChildren<HelpButton*>();
        const bool hasTtl = card->findChild<QSpinBox*>("minTtl");
        QCOMPARE(buttons.size(), hasTtl ? 2 : 1);
        auto* heading = card->layout()->itemAt(0)->layout();
        QVERIFY(heading);
        int inHeading = 0;
        for (auto* help : buttons) {
            QVERIFY(!help->helpText().trimmed().isEmpty());
            QVERIFY(help->isEnabled());
            if (heading->indexOf(help) >= 0) ++inHeading;
        }
        QCOMPARE(inHeading, 1);
        if (hasTtl) QVERIFY(card->findChild<HelpButton*>("ttlHelp"));
    }
}

void TestSettingsPages::routingAndLogsHaveSectionHelp() {
    const SettingsIsolation isolation;
    ServersPoolsPage routing;
    auto* tabs = routing.findChild<QTabWidget*>("serversPoolsTabs");
    QVERIFY(tabs);
    for (auto* group : routing.findChildren<QGroupBox*>())
        QCOMPARE(group->findChildren<HelpButton*>().size(), 1);
    QCOMPARE(tabs->widget(1)->findChildren<HelpButton*>().size(), 1);
    QCOMPARE(tabs->widget(2)->findChildren<HelpButton*>().size(), 1);
    OverviewPage overview;
    QueryLogPage queries;
    SystemLogPage system;
    for (QWidget* page : QList<QWidget*>{&overview, &queries}) {
        auto* metrics = page->findChild<QFrame*>("queryMetrics");
        QVERIFY(metrics);
        QCOMPARE(metrics->findChildren<HelpButton*>().size(), 1);
        QCOMPARE(page->findChildren<HelpButton*>().size(), 2);
    }
    QCOMPARE(system.findChildren<HelpButton*>().size(), 1);
}

void TestSettingsPages::dialogsHaveSectionHelp() {
    WizardDialog wizard;
    UpstreamConfig server;
    ServerDialog editor(server);
    for (auto* dialog : QList<QDialog*>{&wizard, &editor}) {
        for (auto* group : dialog->findChildren<QGroupBox*>()) {
            const auto buttons = group->findChildren<HelpButton*>();
            QCOMPARE(buttons.size(), 1);
            QVERIFY(!buttons.first()->helpText().isEmpty());
        }
    }
    QueryDetailsDialog details(ResolveEvent{});
    auto* tabs = details.findChild<QTabWidget*>();
    QVERIFY(tabs);
    auto* help = qobject_cast<HelpButton*>(tabs->cornerWidget());
    QVERIFY(help);
    const QString summary = help->helpText();
    QVERIFY(!summary.isEmpty());
    for (int i = 1; i < tabs->count(); ++i) {
        tabs->setCurrentIndex(i);
        QVERIFY(!help->helpText().isEmpty() && help->helpText() != summary);
    }
}

void TestSettingsPages::proxySettingsExplainRolesAndUseTypeSpecificDefaultPorts() {
    SettingsPage page;
    Config config;
    config.forwardProxy.enabled = true;
    config.upstreamProxy.type = "socks5";
    config.upstreamProxy.port = 0;  
    page.setValues(config);

    auto* type = page.findChild<QComboBox*>("upstreamProxyType");
    auto* port = page.findChild<QSpinBox*>("upstreamProxyPort");
    auto* inboundInfo = page.findChild<HelpButton*>("forwardProxyInfo");
    auto* outboundInfo = page.findChild<HelpButton*>("upstreamProxyInfo");
    QVERIFY(type && port && inboundInfo && outboundInfo);
    QCOMPARE(inboundInfo->toolTip(), QStringLiteral("Show help"));

    QCOMPARE(port->value(), 1080);
    QVERIFY(inboundInfo->helpText().contains("UDP ASSOCIATE"));
    QVERIFY(inboundInfo->helpText().contains("SOCKS5h"));
    QVERIFY(inboundInfo->helpText().contains("SOCKS4/4a"));
    QVERIFY(inboundInfo->helpText().contains("not encrypted"));
    QVERIFY(inboundInfo->helpText().contains("unspecified destinations"));
    QVERIFY(outboundInfo->helpText().contains("DoH"));
    QVERIFY(outboundInfo->helpText().contains(QStringLiteral("plain DNS"), Qt::CaseInsensitive));
    QVERIFY(outboundInfo->helpText().contains("DNSCrypt"));
    QVERIFY(outboundInfo->helpText().contains("Queries fail"));

    type->setCurrentText(QStringLiteral("http"));
    QCOMPARE(port->value(), 8080);
    QVERIFY(outboundInfo->helpText().contains("HTTP proxy"));
    QVERIFY(outboundInfo->helpText().contains("DoQ and DNSCrypt are unsupported"));

    port->setValue(3128);
    type->setCurrentText(QStringLiteral("socks5"));
    QCOMPARE(port->value(), 3128);  // Preserve a user-entered non-default port.
    QVERIFY(outboundInfo->helpText().contains("SOCKS5"));

    inboundInfo->click();
    auto* popup = QApplication::activePopupWidget();
    QVERIFY(popup);
    auto* label = popup->findChild<QLabel*>();
    QVERIFY(label);
    QCOMPARE(label->text(), inboundInfo->helpText());
    popup->close();
}

void TestSettingsPages::languageSelectorPersistsAndCatalogsLoad() {
    QTemporaryDir settingsDir;
    QVERIFY(settingsDir.isValid());
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, settingsDir.path());
    QVERIFY(Localization::setPreferredLanguage(QStringLiteral("en")));

    SettingsPage page;
    auto* selector = page.findChild<QComboBox*>("languageSelector");
    QVERIFY(selector);
    QCOMPARE(selector->count(), 14);
    QCOMPARE(selector->currentData().toString(), QStringLiteral("en"));

    const QStringList expectedCodes = {
        QStringLiteral("de"), QStringLiteral("ar"), QStringLiteral("fa"), QStringLiteral("zh_CN"),
        QStringLiteral("ko"), QStringLiteral("ja"), QStringLiteral("es"), QStringLiteral("ru"),
        QStringLiteral("hi"), QStringLiteral("ms"), QStringLiteral("hy"), QStringLiteral("tr"),
        QStringLiteral("fr")};
    for (const QString& code : expectedCodes) {
        QTranslator translator;
        QVERIFY2(Localization::loadTranslator(code, translator), qPrintable(code));
        const QString translatedLabel = translator.translate("SettingsPage", "Language");
        QVERIFY2(!translatedLabel.isEmpty(), qPrintable(code));
        QVERIFY2(translatedLabel != QStringLiteral("Language"), qPrintable(code));
        QVERIFY(QCoreApplication::installTranslator(&translator));
        QCOMPARE(QCoreApplication::translate("SettingsPage", "Language"), translatedLabel);
        QVERIFY(QCoreApplication::removeTranslator(&translator));
    }

    QTranslator englishTranslator;
    QVERIFY(Localization::loadTranslator(QStringLiteral("en"), englishTranslator));
    QVERIFY(englishTranslator.translate("SettingsPage", "Language").isEmpty());
    QCOMPARE(QCoreApplication::translate("SettingsPage", "Language"), QStringLiteral("Language"));

    const int arabicIndex = selector->findData(QStringLiteral("ar"));
    QVERIFY(arabicIndex >= 0);
    selector->setCurrentIndex(arabicIndex);
    QCOMPARE(Localization::preferredLanguage(), QStringLiteral("ar"));
    auto* restartInfo = page.findChild<HelpButton*>("languageRestartInfo");
    QVERIFY(restartInfo);
    QVERIFY(restartInfo->helpText().contains(QStringLiteral("Restart")));
    SettingsPage reopened;
    auto* reopenedSelector = reopened.findChild<QComboBox*>("languageSelector");
    QVERIFY(reopenedSelector);
    QCOMPARE(reopenedSelector->currentData().toString(), QStringLiteral("ar"));
    QVERIFY(!Localization::setPreferredLanguage(QStringLiteral("unsupported")));
    QSettings settings(QStringLiteral("9NS"), QStringLiteral("9NS"));
    settings.setValue(QStringLiteral("ui/language"), QStringLiteral("unsupported"));
    settings.sync();
    QCOMPARE(Localization::preferredLanguage(), QStringLiteral("en"));
    QVERIFY(Localization::setPreferredLanguage(QStringLiteral("en")));
}

void TestSettingsPages::languageDirectionSupportsRtlAndLtr() {
    const ApplicationLayoutDirectionGuard restoreDirection;
    for (const QString& code : {QStringLiteral("ar"), QStringLiteral("fa")}) {
        QCOMPARE(Localization::layoutDirection(code), Qt::RightToLeft);
        QApplication::setLayoutDirection(Localization::layoutDirection(code));
        SettingsPage page;
        QCOMPARE(page.layoutDirection(), Qt::RightToLeft);
        auto* address = page.findChild<QLineEdit*>("upstreamProxyAddress");
        QVERIFY(address);
        QCOMPARE(address->layoutDirection(), Qt::LeftToRight);
    }
    for (const QString& code : {QStringLiteral("en"), QStringLiteral("de"), QStringLiteral("zh_CN")}) {
        QCOMPARE(Localization::layoutDirection(code), Qt::LeftToRight);
    }
}

void TestSettingsPages::qtNumerusCatalogSelectsSingularAndPluralForms() {
    QTranslator translator;
    QVERIFY2(translator.load(QStringLiteral(":/i18n/qt_numerus_fr.qm")),
             "The synthetic French numerus catalog must be embedded in the test executable.");
    QVERIFY(QCoreApplication::installTranslator(&translator));
    const QString singular = QCoreApplication::translate(
        "NumerusFixture", "%n DNS record(s)", nullptr, 1);
    const QString plural = QCoreApplication::translate(
        "NumerusFixture", "%n DNS record(s)", nullptr, 2);
    QVERIFY(QCoreApplication::removeTranslator(&translator));
    QCOMPARE(singular, QStringLiteral("1 enregistrement DNS"));
    QCOMPARE(plural, QStringLiteral("2 enregistrements DNS"));
}

void TestSettingsPages::translationValidatorRejectsCatalogEdgeCases() {
    QString python = QStandardPaths::findExecutable(QStringLiteral("python3"));
    if (python.isEmpty()) python = QStandardPaths::findExecutable(QStringLiteral("python"));
    if (python.isEmpty()) QSKIP("Python is required to run translation-validator regression tests.");

    QTemporaryDir fixtureDir;
    QVERIFY(fixtureDir.isValid());
    const QString sourceRoot = QString::fromUtf8(NS9_SOURCE_DIR);
    const auto run = [&](ValidatorFault fault) {
        ValidatorRun result;
        if (!writeValidatorFixtures(fixtureDir.path(), fault)) return result;
        return runTranslationValidator(python, sourceRoot, fixtureDir.path());
    };
    const auto expectError = [&](ValidatorFault fault, const QString& expected) {
        const ValidatorRun result = run(fault);
        if (!result.started || !result.finished || result.exitCode == 0 ||
            !result.output.contains(expected)) {
            qWarning().noquote() << "Validator regression failed for" << expected << ":" << result.output;
            return false;
        }
        return true;
    };

    const ValidatorRun valid = run(ValidatorFault::None);
    QVERIFY(valid.started && valid.finished);
    QCOMPARE(valid.exitCode, 0);
    QVERIFY(valid.output.contains(QStringLiteral("Validated 13 catalogs against 4 extracted source messages.")));

    QVERIFY(expectError(ValidatorFault::MissingInventoryMessage,
                        QStringLiteral("missing source message")));
    QVERIFY(expectError(ValidatorFault::ExtraCatalogMessage,
                        QStringLiteral("source message not in inventory")));
    QVERIFY(expectError(ValidatorFault::DuplicateCatalogMessage,
                        QStringLiteral("duplicate active source message")));
    QVERIFY(expectError(ValidatorFault::MissingCatalog,
                        QStringLiteral("missing catalog: 9ns_fr.ts")));
    QVERIFY(expectError(ValidatorFault::WrongPluralFormCount,
                        QStringLiteral("expected 2 <numerusform> forms, got 1")));
    QVERIFY(expectError(ValidatorFault::PluralPlaceholderMismatch,
                        QStringLiteral("placeholder mismatch for ValidatorFixture / '%n DNS record(s)' (numerus), plural form 2")));
    QVERIFY(expectError(ValidatorFault::EmptyPluralForm,
                        QStringLiteral("empty translation for ValidatorFixture / '%n DNS record(s)' (numerus), plural form 2")));
    QVERIFY(expectError(ValidatorFault::NoPluralForms,
                        QStringLiteral("no <numerusform> forms")));
    QVERIFY(expectError(ValidatorFault::UnfinishedPluralForm,
                        QStringLiteral("unfinished numerus form 2")));
    QVERIFY(expectError(ValidatorFault::UnfinishedTranslation,
                        QStringLiteral("unfinished translation for ValidatorFixture / '%n DNS record(s)'")));
    QVERIFY(expectError(ValidatorFault::IncorrectLanguage,
                        QStringLiteral("expected TS language 'de_DE', got 'de'")));
    QVERIFY(expectError(ValidatorFault::MisnestedMarkup,
                        QStringLiteral("malformed rich text for ValidatorFixture / '<b><i>Secure DNS</i></b>'")));
}

void TestSettingsPages::settingsActionsAreIndependentSignals() {
    SettingsPage page;
    QSignalSpy save(&page, &SettingsPage::saveRequested);
    QSignalSpy reload(&page, &SettingsPage::reloadRequested);
    QSignalSpy install(&page, &SettingsPage::installServiceRequested);
    QSignalSpy uninstall(&page, &SettingsPage::uninstallServiceRequested);
    QSignalSpy start(&page, &SettingsPage::startServiceRequested);
    QSignalSpy stop(&page, &SettingsPage::stopServiceRequested);
    QSignalSpy enableAutostart(&page, &SettingsPage::enableServiceAutostartRequested);
    QSignalSpy disableAutostart(&page, &SettingsPage::disableServiceAutostartRequested);
    QSignalSpy refreshService(&page, &SettingsPage::refreshServiceStatusRequested);
    QSignalSpy folder(&page, &SettingsPage::openDataFolderRequested);
    QVERIFY(save.isValid() && reload.isValid() && install.isValid() && uninstall.isValid() &&
            start.isValid() && stop.isValid() && enableAutostart.isValid() &&
            disableAutostart.isValid() && refreshService.isValid() && folder.isValid());
    auto* installButton = button(page, "Install Windows Service");
    auto* uninstallButton = button(page, "Uninstall Windows Service");
    auto* startButton = button(page, "Start Service");
    auto* stopButton = button(page, "Stop Service");
    auto* enableButton = button(page, "Enable Automatic Start");
    auto* disableButton = button(page, "Disable Automatic Start");
    auto* refreshButton = button(page, "Refresh");
    auto* saveButton = button(page, "Save Changes");
    auto* reloadButton = button(page, "Reload from Disk");
    auto* folderButton = button(page, "Open Data Folder");
    QVERIFY(installButton && uninstallButton && startButton && stopButton && enableButton &&
            disableButton && refreshButton && saveButton && reloadButton && folderButton);
    installButton->click();
    QCOMPARE(install.count(), 1);
    QCOMPARE(uninstall.count(), 0);
    QCOMPARE(save.count(), 0);
    uninstallButton->click();
    QCOMPARE(uninstall.count(), 1);
    QCOMPARE(install.count(), 1);
    QCOMPARE(save.count(), 0);
    startButton->click();
    stopButton->click();
    enableButton->click();
    disableButton->click();
    refreshButton->click();
    QCOMPARE(start.count(), 1);
    QCOMPARE(stop.count(), 1);
    QCOMPARE(enableAutostart.count(), 1);
    QCOMPARE(disableAutostart.count(), 1);
    QCOMPARE(refreshService.count(), 1);
    auto* status = page.findChild<QLabel*>("windowsServiceStatus");
    QVERIFY(status);
    page.setServiceStatus(QStringLiteral("Windows service: Running — Automatic start"));
    QCOMPARE(status->text(), QStringLiteral("Windows service: Running — Automatic start"));
    reloadButton->click();
    folderButton->click();
    QCOMPARE(reload.count(), 1);
    QCOMPARE(folder.count(), 1);
    QCOMPARE(save.count(), 0);
    saveButton->click();
    QCOMPARE(save.count(), 1);
    QCOMPARE(install.count(), 1);
    QCOMPARE(uninstall.count(), 1);
}

void TestSettingsPages::serviceStatusShowsEnabledAndErrorStates() {
    SettingsPage page;
    auto* status = page.findChild<QLabel*>("windowsServiceStatus");
    QVERIFY(status);
    ServiceStatus running;
    running.state = ServiceStatus::State::Running;
    running.queryOk = true;
    running.installed = true;
    running.running = true;
    running.autostartEnabled = true;
    running.stateText = QStringLiteral("Running");
    running.startTypeText = QStringLiteral("Automatic start (enabled)");
    running.summary = QStringLiteral("Windows service: Running — Automatic start (enabled)");
    running.footerText = QStringLiteral("Service: Running — Automatic start (enabled)");
    page.setServiceStatus(running);
    QCOMPARE(status->text(), running.summary);
    QCOMPARE(status->toolTip(), QString());
    QVERIFY(status->styleSheet().contains(QStringLiteral("color: %1").arg(Theme::success().name())));

    ServiceStatus manualStopped;
    manualStopped.state = ServiceStatus::State::Stopped;
    manualStopped.queryOk = true;
    manualStopped.installed = true;
    manualStopped.stateText = QStringLiteral("Stopped");
    manualStopped.startTypeText = QStringLiteral("Manual start (disabled)");
    manualStopped.summary = QStringLiteral("Windows service: Stopped — Manual start (disabled)");
    page.setServiceStatus(manualStopped);
    QCOMPARE(status->text(), manualStopped.summary);
    QVERIFY(status->styleSheet().contains(QStringLiteral("color: %1").arg(Theme::textMuted().name())));

    ServiceStatus failed;
    failed.queryOk = false;
    failed.error = QStringLiteral("access denied");
    failed.summary = QStringLiteral("Service status unavailable: access denied");
    page.setServiceStatus(failed);
    QCOMPARE(status->text(), failed.summary);
    QCOMPARE(status->toolTip(), failed.error);
    QVERIFY(status->styleSheet().contains(QStringLiteral("color: %1").arg(Theme::danger().name())));
}

void TestSettingsPages::footerServiceStatusShowsRunningNotice() {
    const SettingsIsolation isolation;
    QStatusBar bar;
    StatusPresenter presenter(&bar, nullptr);
    auto* footer = bar.findChild<QLabel*>(QStringLiteral("footerServiceStatus"));
    QVERIFY(footer);
    QVERIFY(footer->isHidden());

    ServiceStatus running;
    running.state = ServiceStatus::State::Running;
    running.queryOk = true;
    running.installed = true;
    running.running = true;
    running.footerText = QStringLiteral("Service: Running — Automatic start (enabled)");
    running.summary = QStringLiteral("Windows service: Running — Automatic start (enabled)");
    presenter.setServiceStatus(running);
    QVERIFY(!footer->isHidden());
    QCOMPARE(footer->text(),
             QStringLiteral("Service: Running — Automatic start (enabled) (Engine inapp unavailable)"));
    QCOMPARE(footer->accessibleName(), footer->text());
    QVERIFY(footer->styleSheet().contains(Theme::success().name()));

    running.running = false;
    running.footerText = QStringLiteral("Service: Stopped — Manual start (disabled)");
    presenter.setServiceStatus(running);
    QVERIFY(!footer->isHidden());
    QCOMPARE(footer->text(), QStringLiteral("Service: Stopped — Manual start (disabled)"));
}

void TestSettingsPages::unresponsiveServersAndPoolsAreRed() {
    const SettingsIsolation isolation;
    ServersPoolsPage page;
    page.setUpstreams({{"offline", "plain", "192.0.2.1"}, {"online", "plain", "192.0.2.2"}});
    page.setPools({{"mixed", "failover", {"offline", "online"}},
                    {"healthy", "random", {"online"}}});
    auto* upstreams = accessibleChild<QTableWidget>(page, "Upstream servers");
    auto* pools = accessibleChild<QTableWidget>(page, "Server pools");
    QVERIFY(upstreams && pools);
    const auto rowFor = [](QTableWidget* table, const QString& name) {
        for (int row = 0; row < table->rowCount(); ++row) {
            if (table->item(row, 1) && table->item(row, 1)->text() == name) return row;
        }
        return -1;
    };
    const int offlineRow = rowFor(upstreams, QStringLiteral("offline"));
    const int onlineRow = rowFor(upstreams, QStringLiteral("online"));
    const int mixedRow = rowFor(pools, QStringLiteral("mixed"));
    const int healthyRow = rowFor(pools, QStringLiteral("healthy"));
    QVERIFY(offlineRow >= 0 && onlineRow >= 0 && mixedRow >= 0 && healthyRow >= 0);
    QCOMPARE(pools->item(mixedRow, 1)->foreground().style(), Qt::NoBrush);

    page.setUpstreamStatus(QStringLiteral("offline"), QStringLiteral("Failed"), true);
    QCOMPARE(upstreams->item(offlineRow, 1)->foreground().color(), Theme::danger());
    QCOMPARE(upstreams->item(offlineRow, 6)->text(), QStringLiteral("Failed"));
    QCOMPARE(upstreams->item(offlineRow, 6)->foreground().color(), Theme::danger());
    QCOMPARE(upstreams->item(onlineRow, 1)->foreground().style(), Qt::NoBrush);
    QCOMPARE(pools->item(mixedRow, 1)->foreground().color(), Theme::danger());
    QCOMPARE(pools->item(mixedRow, 2)->foreground().color(), Theme::danger());
    QCOMPARE(pools->item(healthyRow, 1)->foreground().style(), Qt::NoBrush);

    page.setUpstreamStatus(QStringLiteral("offline"), QStringLiteral("21 ms"), false);
    QCOMPARE(upstreams->item(offlineRow, 1)->foreground().style(), Qt::NoBrush);
    QCOMPARE(upstreams->item(offlineRow, 6)->text(), QStringLiteral("21 ms"));
    QCOMPARE(upstreams->item(offlineRow, 6)->foreground().color(), Theme::success());
    QCOMPARE(pools->item(mixedRow, 1)->foreground().style(), Qt::NoBrush);

    page.setUpstreamStatus(QStringLiteral("online"), QStringLiteral("Failed"), true);
    QCOMPARE(pools->item(mixedRow, 1)->foreground().color(), Theme::danger());
    QCOMPARE(pools->item(healthyRow, 1)->foreground().color(), Theme::danger());
}

void TestSettingsPages::rulesSelectionAndMoveSignals() {
    RulesPage page;
    auto* edit = button(page, QString::fromUtf8("Edit…"));
    auto* remove = button(page, "Delete");
    auto* up = button(page, "Move Up");
    auto* down = button(page, "Move Down");
    QVERIFY(edit && remove && up && down);
    QVERIFY(!edit->isEnabled() && !remove->isEnabled() && !up->isEnabled() && !down->isEnabled());
    auto rules = routingConfig().rules;
    rules[0].action = "block";
    rules[0].blockMode = "nxdomain";
    rules[0].hostnames = {"*.example", "long.example.test"};
    page.setRules(rules);
    auto* ruleTable = accessibleChild<QTableWidget>(page, "Rule list (first match wins)");
    QVERIFY(ruleTable);
    QCOMPARE(ruleTable->item(0, 2)->text(),
             QCoreApplication::translate("RuleDialog", "Block Query"));
    QCOMPARE(ruleTable->item(0, 3)->text(),
             QCoreApplication::translate("RuleDialog", "NXDOMAIN (Domain not found)"));
    const auto tooltipWithHostsFile = QStringLiteral("*.example\nlong.example.test\n") +
                                      QCoreApplication::translate("RulesPage", "[Hosts File]");
    QCOMPARE(ruleTable->item(0, 1)->toolTip(), tooltipWithHostsFile);
    QCOMPARE(page.selectedRow(), -1);
    QVERIFY(!edit->isEnabled() && !remove->isEnabled());
    QSignalSpy moves(&page, &RulesPage::moveRequested);
    QSignalSpy edits(&page, &RulesPage::editRequested);
    QSignalSpy deletes(&page, &RulesPage::deleteRequested);
    QVERIFY(moves.isValid() && edits.isValid() && deletes.isValid());
    page.selectRow(0);
    QVERIFY(edit->isEnabled() && remove->isEnabled());
    QVERIFY(!up->isEnabled() && down->isEnabled());
    up->click();
    QCOMPARE(moves.count(), 0);
    page.selectRow(1);
    QVERIFY(up->isEnabled() && down->isEnabled());
    up->click();
    down->click();
    QCOMPARE(moves.count(), 2);
    QCOMPARE(moves.at(0).at(0).toInt(), 1);
    QCOMPARE(moves.at(0).at(1).toInt(), -1);
    QCOMPARE(moves.at(1).at(0).toInt(), 1);
    QCOMPARE(moves.at(1).at(1).toInt(), 1);
    QCOMPARE(page.selectedRow(), 1);
    page.selectRow(2);
    QVERIFY(up->isEnabled() && !down->isEnabled());
    edit->click();
    remove->click();
    QCOMPARE(edits.count(), 1);
    QCOMPARE(edits.at(0).at(0).toInt(), 2);
    QCOMPARE(deletes.count(), 1);
    QCOMPARE(deletes.at(0).at(0).toInt(), 2);
    page.setRules({});
    QCOMPARE(page.selectedRow(), -1);
    QVERIFY(!edit->isEnabled() && !remove->isEnabled() && !up->isEnabled() && !down->isEnabled());
}

void TestSettingsPages::poolMoveButtonsTrackSelectionBoundaries() {
    PoolConfig pool;
    pool.name = "priority";
    pool.strategy = "failover";
    pool.servers = {"first", "second", "third"};
    std::vector<UpstreamConfig> upstreams(3);
    upstreams[0].name = "first";
    upstreams[1].name = "second";
    upstreams[2].name = "third";

    PoolDialog dialog(pool, upstreams);
    auto* list = dialog.findChild<QListWidget*>(QStringLiteral("poolServerList"));
    auto* moveUp = dialog.findChild<QPushButton*>(QStringLiteral("poolMoveUp"));
    auto* moveDown = dialog.findChild<QPushButton*>(QStringLiteral("poolMoveDown"));
    QVERIFY(list && moveUp && moveDown);
    QVERIFY(!moveUp->isEnabled() && !moveDown->isEnabled());

    list->setCurrentRow(0);
    QVERIFY(!moveUp->isEnabled() && moveDown->isEnabled());
    moveDown->click();
    QCOMPARE(list->currentRow(), 1);
    QVERIFY(moveUp->isEnabled() && moveDown->isEnabled());

    moveDown->click();
    QCOMPARE(list->currentRow(), 2);
    QVERIFY(moveUp->isEnabled() && !moveDown->isEnabled());
    moveUp->click();
    QCOMPARE(list->currentRow(), 1);
    QVERIFY(moveUp->isEnabled() && moveDown->isEnabled());
}

void TestSettingsPages::poolMemberPickerSupportsSearchAndBulkSelection() {
    PoolConfig pool;
    pool.name = "searchable";
    std::vector<UpstreamConfig> upstreams(3);
    upstreams[0].name = "alpha";
    upstreams[0].type = "doh";
    upstreams[1].name = "beta";
    upstreams[1].type = "dot";
    upstreams[2].name = "gamma";
    upstreams[2].type = "dnscrypt";

    PoolDialog dialog(pool, upstreams);
    auto* list = dialog.findChild<QListWidget*>(QStringLiteral("poolServerList"));
    auto* search = dialog.findChild<QLineEdit*>(QStringLiteral("poolServerSearch"));
    auto* selectAll = dialog.findChild<QPushButton*>(QStringLiteral("poolSelectAllServers"));
    auto* clearSelection = dialog.findChild<QPushButton*>(QStringLiteral("poolClearServerSelection"));
    auto* summary = dialog.findChild<QLabel*>(QStringLiteral("poolSelectionSummary"));
    QVERIFY(list && search && selectAll && clearSelection && summary);
    QCOMPARE(summary->text(), QStringLiteral("0 of 3 servers selected"));

    const QIcon selectedIcon(QStringLiteral(":/icons/resolver-checked.svg"));
    const QImage selectedImage = selectedIcon.pixmap(16, 16).toImage();
    const auto isSelected = [&selectedImage](QListWidgetItem* item) {
        return !item->icon().isNull() &&
               item->icon().pixmap(16, 16).toImage() == selectedImage;
    };
    selectAll->click();
    QVERIFY(isSelected(list->item(0)));
    QCOMPARE(list->item(0)->foreground().style(), Qt::NoBrush);
    QVERIFY(isSelected(list->item(1)));
    QCOMPARE(list->item(1)->foreground().style(), Qt::NoBrush);
    QVERIFY(isSelected(list->item(2)));
    QCOMPARE(list->item(2)->foreground().style(), Qt::NoBrush);
    QCOMPARE(summary->text(), QStringLiteral("3 of 3 servers selected"));

    search->setText(QStringLiteral("DNSCRYPT"));
    QVERIFY(list->item(0)->isHidden());
    QVERIFY(list->item(1)->isHidden());
    QVERIFY(!list->item(2)->isHidden());
    search->setText(QStringLiteral("beta"));
    QVERIFY(list->item(0)->isHidden());
    QVERIFY(!list->item(1)->isHidden());
    QVERIFY(list->item(2)->isHidden());

    clearSelection->click();
    QVERIFY(list->item(1)->icon().isNull());
    QVERIFY(!list->item(1)->text().startsWith(QStringLiteral("✓ ")));
    QCOMPARE(summary->text(), QStringLiteral("0 of 3 servers selected"));
    dialog.show();
    QVERIFY(QTest::qWaitForWindowExposed(&dialog));
    QTest::mouseClick(list->viewport(), Qt::LeftButton, Qt::NoModifier,
                      list->visualItemRect(list->item(1)).center());
    QVERIFY(isSelected(list->item(1)));
    QVERIFY(!list->item(1)->text().startsWith(QStringLiteral("✓ ")));
    QCOMPARE(summary->text(), QStringLiteral("1 of 3 servers selected"));

    auto* buttons = dialog.findChild<QDialogButtonBox*>();
    QVERIFY(buttons && buttons->button(QDialogButtonBox::Save));
    buttons->button(QDialogButtonBox::Save)->click();
    QCOMPARE(dialog.result(), static_cast<int>(QDialog::Accepted));
    QCOMPARE(pool.servers, (std::vector<std::string>{"beta"}));
}

void TestSettingsPages::poolMemberGreenCheckReplacesCheckbox() {
    PoolConfig pool;
    pool.name = "edit-me";
    pool.strategy = "failover";
    pool.servers = {"beta", "ghost"};
    std::vector<UpstreamConfig> upstreams(3);
    upstreams[0].name = "alpha";
    upstreams[0].type = "doh";
    upstreams[1].name = "beta";
    upstreams[1].type = "dot";
    upstreams[2].name = "gamma";
    upstreams[2].type = "dnscrypt";

    PoolDialog dialog(pool, upstreams);
    auto* list = dialog.findChild<QListWidget*>(QStringLiteral("poolServerList"));
    auto* summary = dialog.findChild<QLabel*>(QStringLiteral("poolSelectionSummary"));
    auto* selectAll = dialog.findChild<QPushButton*>(QStringLiteral("poolSelectAllServers"));
    auto* clearSelection = dialog.findChild<QPushButton*>(QStringLiteral("poolClearServerSelection"));
    QVERIFY(list && summary && selectAll && clearSelection);
    dialog.show();
    QVERIFY(QTest::qWaitForWindowExposed(&dialog));
    QCOMPARE(list->count(), 4);
    QCOMPARE(summary->text(), QStringLiteral("2 of 4 servers selected"));
    for (int row = 0; row < list->count(); ++row) {
        QVERIFY(!(list->item(row)->flags() & Qt::ItemIsUserCheckable));
    }
    const QIcon selectedIcon(QStringLiteral(":/icons/resolver-checked.svg"));
    const QImage selectedImage = selectedIcon.pixmap(16, 16).toImage();
    const auto isSelected = [&selectedImage](QListWidgetItem* item) {
        return !item->icon().isNull() &&
               item->icon().pixmap(16, 16).toImage() == selectedImage;
    };
    QVERIFY(isSelected(list->item(0)));
    QCOMPARE(list->item(0)->foreground().style(), Qt::NoBrush);
    QVERIFY(isSelected(list->item(1)));
    QVERIFY(list->item(1)->text().contains(QStringLiteral("(missing)")));
    QCOMPARE(list->item(1)->foreground().style(), Qt::NoBrush);
    QVERIFY(list->item(2)->icon().isNull());
    QVERIFY(!list->item(2)->text().startsWith(QStringLiteral("✓ ")));
    QVERIFY(list->item(2)->foreground().style() == Qt::NoBrush);
    QVERIFY(list->item(3)->icon().isNull());
    QVERIFY(!list->item(3)->text().startsWith(QStringLiteral("✓ ")));
    QTest::mouseClick(list->viewport(), Qt::LeftButton, Qt::NoModifier,
                      list->visualItemRect(list->item(2)).center());
    QVERIFY(isSelected(list->item(2)));
    QCOMPARE(list->item(2)->foreground().style(), Qt::NoBrush);
    QCOMPARE(summary->text(), QStringLiteral("3 of 4 servers selected"));
    QTest::mouseClick(list->viewport(), Qt::LeftButton, Qt::NoModifier,
                      list->visualItemRect(list->item(2)).center());
    QVERIFY(list->item(2)->icon().isNull());
    QVERIFY(!list->item(2)->text().startsWith(QStringLiteral("✓ ")));
    QCOMPARE(summary->text(), QStringLiteral("2 of 4 servers selected"));
    list->setCurrentRow(3);
    list->setFocus();
    QTest::keyClick(list, Qt::Key_Space);
    QVERIFY(isSelected(list->item(3)));
    selectAll->click();
    for (int row = 0; row < list->count(); ++row) {
        QVERIFY(isSelected(list->item(row)));
        QCOMPARE(list->item(row)->foreground().style(), Qt::NoBrush);
    }
    QCOMPARE(summary->text(), QStringLiteral("4 of 4 servers selected"));
    clearSelection->click();
    for (int row = 0; row < list->count(); ++row) {
        QVERIFY(list->item(row)->icon().isNull());
        QVERIFY(!list->item(row)->text().startsWith(QStringLiteral("✓ ")));
    }
    QCOMPARE(summary->text(), QStringLiteral("0 of 4 servers selected"));
    QTest::mouseClick(list->viewport(), Qt::LeftButton, Qt::NoModifier,
                      list->visualItemRect(list->item(0)).center());
    auto* buttons = dialog.findChild<QDialogButtonBox*>();
    QVERIFY(buttons && buttons->button(QDialogButtonBox::Save));
    buttons->button(QDialogButtonBox::Save)->click();
    QCOMPARE(dialog.result(), static_cast<int>(QDialog::Accepted));
    QCOMPARE(pool.servers, (std::vector<std::string>{"beta"}));
}

void TestSettingsPages::footerForwardProxyStatusShowsBothStates() {
    QStatusBar statusBar;
    ForwardProxyStatusWidget proxy(&statusBar);
    StatusMetricsWidget metrics(&statusBar);
    statusBar.addPermanentWidget(&proxy);
    auto* spacer = new QWidget(&statusBar);
    statusBar.addPermanentWidget(spacer, 1);
    statusBar.addPermanentWidget(&metrics);
    statusBar.resize(820, 32);
    statusBar.show();
    QCoreApplication::processEvents();
    QVERIFY(proxy.isVisible());
    QVERIFY(proxy.x() < metrics.x());

    proxy.setForwardProxy(true, true, true, 1080);
    QCOMPARE(proxy.text(), QStringLiteral("Forward proxy: loopback port 1080"));
    proxy.setForwardProxy(true, false, true, 1080);
    QCOMPARE(proxy.text(), QStringLiteral("Forward proxy: failed (see Log)"));
    proxy.setForwardProxy(true, false, false, 1080);
    QCOMPARE(proxy.text(), QStringLiteral("Forward proxy: enabled (engine stopped)"));
    proxy.setForwardProxy(false, false, false, 1080);
    QCOMPARE(proxy.text(), QStringLiteral("Forward proxy: disabled"));
}

void TestSettingsPages::footerMetricsAdaptToNarrowWidths() {
    QStatusBar statusBar;
    StatusMetricsWidget metrics(&statusBar);
    metrics.setMetrics(1234, 17, 5, 82.5);
    QCOMPARE(metrics.sizePolicy().horizontalPolicy(), QSizePolicy::Preferred);
    statusBar.addPermanentWidget(&metrics);
    statusBar.resize(900, 28);
    statusBar.show();

    QTRY_VERIFY(!metrics.isCompact());
    QVERIFY(metrics.width() > 0);
    QCOMPARE(metrics.displayText(),
             QStringLiteral("Queries: 1234   Blocked: 17   QPS: 5   Cache hit: 82.5%"));
    QCOMPARE(metrics.toolTip(), metrics.displayText());

    statusBar.resize(320, 28);
    QTRY_VERIFY(metrics.isCompact());
    QVERIFY(metrics.width() > 0);
    QCOMPARE(metrics.displayText(), QStringLiteral("Q 1234   B 17   5/s   C 82.5%"));
    QCOMPARE(metrics.accessibleDescription(),
             QStringLiteral("Queries: 1234   Blocked: 17   QPS: 5   Cache hit: 82.5%"));

    metrics.setMetrics(1235, 18, 6, 83.5);
    QCOMPARE(metrics.displayText(), QStringLiteral("Q 1235   B 18   6/s   C 83.5%"));
    QCOMPARE(metrics.toolTip(), QStringLiteral("Queries: 1235   Blocked: 18   QPS: 6   Cache hit: 83.5%"));
}

void TestSettingsPages::defaultTargetPopulationIsSilent() {
    const SettingsIsolation isolation;
    ServersPoolsPage page;
    auto* combo = accessibleChild<QComboBox>(page, "Default upstream or pool");
    QVERIFY(combo);
    QSignalSpy changed(&page, &ServersPoolsPage::defaultTargetChanged);
    QVERIFY(changed.isValid());
    const QList<QPair<QString, QString>> targets = {
        {"Server: Offline", "offline"}, {"Pool: Priority", "priority"}};
    page.setDefaultTargets(targets, "priority");
    QCOMPARE(combo->count(), 2);
    QCOMPARE(page.defaultTarget(), std::string("priority"));
    QCOMPARE(changed.count(), 0);
    page.setDefaultTargets(targets, "offline");
    QCOMPARE(page.defaultTarget(), std::string("offline"));
    QCOMPARE(changed.count(), 0);
    page.show();
    combo->setFocus();
    QTest::keyClick(combo, Qt::Key_Down);
    QCOMPARE(changed.count(), 1);
    QCOMPARE(changed.at(0).at(0).toString(), QStringLiteral("priority"));
    QCOMPARE(page.defaultTarget(), std::string("priority"));
    page.setDefaultTargets({}, "");
    QCOMPARE(combo->count(), 0);
    QVERIFY(page.defaultTarget().empty());
    QCOMPARE(changed.count(), 1);
}

void TestSettingsPages::serverAndPoolSelection() {
    const SettingsIsolation isolation;
    ServersPoolsPage page;
    auto* upstreams = accessibleChild<QTableWidget>(page, "Upstream servers");
    auto* pools = accessibleChild<QTableWidget>(page, "Server pools");
    QVERIFY(upstreams && pools);
    auto* editUpstream = page.findChild<QPushButton*>("editUpstreamButton");
    auto* deleteUpstream = page.findChild<QPushButton*>("deleteUpstreamButton");
    auto* testUpstream = page.findChild<QPushButton*>("testUpstreamButton");
    auto* clearUpstream = page.findChild<QPushButton*>("clearUpstreamSelectionButton");
    auto* editPool = page.findChild<QPushButton*>("editPoolButton");
    auto* deletePool = page.findChild<QPushButton*>("deletePoolButton");
    auto* upstreamCount = page.findChild<QLabel*>("upstreamSelectionCount");
    QVERIFY(editUpstream && deleteUpstream && testUpstream && clearUpstream && editPool &&
            deletePool && upstreamCount);
    // Nothing selected: every action disabled and the counter reads 0 (rule 7).
    QVERIFY(!editUpstream->isEnabled() && !deleteUpstream->isEnabled() && !testUpstream->isEnabled());
    QVERIFY(!clearUpstream->isEnabled());
    QVERIFY(!editPool->isEnabled() && !deletePool->isEnabled());
    QCOMPARE(upstreamCount->text(), QStringLiteral("0 row(s) selected"));

    const Config config = routingConfig();
    page.setUpstreams(config.upstreams);
    page.setPools(config.pools);
    QCOMPARE(upstreams->item(0, 6)->text(), QStringLiteral("Not tested"));
    page.setUpstreamStatus(QStringLiteral("offline"), QStringLiteral("21 ms"), false);
    QCOMPARE(upstreams->item(0, 6)->text(), QStringLiteral("21 ms"));
    page.setUpstreams(config.upstreams);
    QCOMPARE(upstreams->item(0, 6)->text(), QStringLiteral("Not tested"));
    UpstreamConfig withEdns = config.upstreams.front();
    withEdns.edns.enabled = true;
    withEdns.edns.payloadSize = 1400;
    withEdns.edns.clientSubnet = true;
    withEdns.edns.clientSubnetPrefixV4 = 20;
    withEdns.edns.nsid = true;
    withEdns.edns.options = {{65001, "cafe"}};
    page.setUpstreams({withEdns});
    QCOMPARE(upstreams->item(0, 5)->text(), QStringLiteral("1400 · ECS/20 · NSID · +1"));
    page.setUpstreams(config.upstreams);
    QCOMPARE(upstreams->item(0, 5)->text(), QString::fromUtf8("—"));
    QCOMPARE(pools->item(0, 2)->text(),
             QCoreApplication::translate("PoolDialog", "Failover (Priority order)"));

    QSignalSpy edits(&page, &ServersPoolsPage::editUpstreamRequested);
    QSignalSpy deletes(&page, &ServersPoolsPage::deleteUpstreamsRequested);
    QSignalSpy tests(&page, &ServersPoolsPage::testUpstreamsRequested);
    QSignalSpy poolEdits(&page, &ServersPoolsPage::editPoolRequested);
    QSignalSpy poolDeletes(&page, &ServersPoolsPage::deletePoolsRequested);
    QVERIFY(edits.isValid() && deletes.isValid() && tests.isValid() &&
            poolEdits.isValid() && poolDeletes.isValid());

    page.selectUpstream(QStringLiteral("offline"));
    QCOMPARE(page.selectedUpstreamIds(), QStringList{QStringLiteral("offline")});
    QCOMPARE(upstreamCount->text(), QStringLiteral("1 row(s) selected"));
    QVERIFY(editUpstream->isEnabled() && deleteUpstream->isEnabled() && testUpstream->isEnabled());
    QVERIFY(clearUpstream->isEnabled());
    QVERIFY(!editPool->isEnabled() && !deletePool->isEnabled());
    editUpstream->click();
    deleteUpstream->click();
    testUpstream->click();
    QCOMPARE(edits.count(), 1);
    QCOMPARE(edits.at(0).at(0).toString(), QStringLiteral("offline"));
    QCOMPARE(deletes.count(), 1);
    QCOMPARE(deletes.at(0).at(0).toStringList(), QStringList{QStringLiteral("offline")});
    QCOMPARE(tests.count(), 1);
    QCOMPARE(tests.at(0).at(0).toStringList(), QStringList{QStringLiteral("offline")});

    pools->selectRow(0);
    QCOMPARE(page.selectedPoolIds(), QStringList{QStringLiteral("priority")});
    QVERIFY(editPool->isEnabled() && deletePool->isEnabled());
    editPool->click();
    deletePool->click();
    QCOMPARE(poolEdits.at(0).at(0).toString(), QStringLiteral("priority"));
    QCOMPARE(poolDeletes.at(0).at(0).toStringList(), QStringList{QStringLiteral("priority")});

    clearUpstream->click();
    QCOMPARE(page.selectedUpstreamIds(), QStringList());
    QVERIFY(!editUpstream->isEnabled() && !deleteUpstream->isEnabled() && !testUpstream->isEnabled());
    QCOMPARE(upstreamCount->text(), QStringLiteral("0 row(s) selected"));

    page.setUpstreams({});
    page.setPools({});
    QVERIFY(!editUpstream->isEnabled() && !deleteUpstream->isEnabled() && !testUpstream->isEnabled());
    QVERIFY(!editPool->isEnabled() && !deletePool->isEnabled());
}

void TestSettingsPages::serversFormIncludesRulesTab() {
    const SettingsIsolation isolation;
    ServersPoolsPage page;
    auto* tabs = page.findChild<QTabWidget*>(QStringLiteral("serversPoolsTabs"));
    QVERIFY(tabs);
    QCOMPARE(tabs->count(), 3);
    QCOMPARE(tabs->tabText(0), QStringLiteral("DNS Servers"));
    QCOMPARE(tabs->tabText(1), QStringLiteral("Pools"));
    QCOMPARE(tabs->tabText(2), QStringLiteral("Rules"));
    QVERIFY(page.rulesPage());

    page.showDnsServersTab();
    QCOMPARE(page.currentTab(), 0);
    page.showPoolsTab();
    QCOMPARE(page.currentTab(), 1);
    page.showRulesTab();
    QCOMPARE(page.currentTab(), 2);

    RuleConfig work;
    work.name = "work";
    work.hostnames = {"work.example"};
    work.action = "block";
    work.blockMode = "nxdomain";
    page.rulesPage()->setRules({work});
    QSignalSpy edits(page.rulesPage(), &RulesPage::editRequested);
    QVERIFY(edits.isValid());
    auto* ruleTable = page.rulesPage()->findChild<QTableWidget*>();
    QVERIFY(ruleTable);
    QCOMPARE(ruleTable->rowCount(), 1);
    ruleTable->selectRow(0);
    ruleTable->cellDoubleClicked(0, 0);
    QCOMPARE(edits.count(), 1);
    QCOMPARE(edits.at(0).at(0).toInt(), 0);
}

void TestSettingsPages::editPrefersTheSelectedRecord() {
    const SettingsIsolation isolation;
    ServersPoolsPage page;
    page.resize(900, 700);
    page.setUpstreams({{"z", "plain", "192.0.2.1"}, {"a", "dot", "192.0.2.2", "", 853}});
    page.show();
    QCoreApplication::processEvents();
    auto* u = accessibleChild<QTableWidget>(page, "Upstream servers");
    auto* edit = page.findChild<QPushButton*>("editUpstreamButton");
    QVERIFY(u && edit);
    QSignalSpy edits(&page, &ServersPoolsPage::editUpstreamRequested);
    QVERIFY(edits.isValid());
    auto lastEdit = [&edits] { return edits.last().at(0).toString(); };
    page.selectUpstream(QStringLiteral("a"));
    edit->click();
    QCOMPARE(lastEdit(), QStringLiteral("a"));
    u->sortItems(1, Qt::AscendingOrder);
    u->selectRow(0);
    edit->click();
    QCOMPARE(lastEdit(), QStringLiteral("a"));
    page.clearUpstreamSelection();
    QTest::mouseClick(u->viewport(), Qt::LeftButton, Qt::NoModifier, checkIndicatorPoint(u, 0));
    QTest::mouseClick(u->viewport(), Qt::LeftButton, Qt::NoModifier, checkIndicatorPoint(u, 1));
    QCOMPARE(page.selectedUpstreamIds(), (QStringList{QStringLiteral("a"), QStringLiteral("z")}));
    QVERIFY(!edit->isEnabled());  // two selected: Edit is for exactly one
    QTest::mouseClick(u->viewport(), Qt::LeftButton, Qt::NoModifier, checkIndicatorPoint(u, 0));
    QCOMPARE(page.selectedUpstreamIds(), QStringList{QStringLiteral("z")});
    edit->click();
    QCOMPARE(lastEdit(), QStringLiteral("z"));
    page.setUpstreamStatus(QStringLiteral("z"), QStringLiteral("12 ms"), false);
    edit->click();
    QCOMPARE(lastEdit(), QStringLiteral("z"));
    page.setUpstreams({{"a", "dot", "192.0.2.2", "", 853}, {"z", "plain", "192.0.2.1"}});
    QCOMPARE(page.selectedUpstreamIds(), QStringList{QStringLiteral("z")});
    edit->click();
    QCOMPARE(lastEdit(), QStringLiteral("z"));
}

void TestSettingsPages::sortedRoutingRows() {
    const SettingsIsolation isolation;
    ServersPoolsPage page;
    auto* u = accessibleChild<QTableWidget>(page, "Upstream servers");
    auto* p = accessibleChild<QTableWidget>(page, "Server pools");
    QVERIFY(u && p);
    const std::vector<UpstreamConfig> servers{{"z", "plain", "192.0.2.1", "", 53},
                                              {"a", "plain", "192.0.2.2", "", 443}};
    page.setUpstreams(servers);
    page.setPools({{"zpool", "failover", {"z"}}, {"apool", "random", {"a"}}});
    for (auto* t : {u, p}) {
        QVERIFY(t->isSortingEnabled());
        t->sortItems(1, Qt::AscendingOrder);
        t->selectRow(0);
    }
    QCOMPARE(page.selectedUpstreamIds(), QStringList{QStringLiteral("a")});
    QCOMPARE(page.selectedPoolIds(), QStringList{QStringLiteral("apool")});
    page.setUpstreamStatus(QStringLiteral("a"), QStringLiteral("7 ms"), false);
    QCOMPARE(u->item(0, 6)->text(), QStringLiteral("7 ms"));
    page.selectUpstream(QStringLiteral("z"));
    QCOMPARE(page.selectedUpstreamIds(), QStringList{QStringLiteral("z")});
    u->sortItems(4, Qt::AscendingOrder);
    QCOMPARE(u->item(0, 1)->text(), QStringLiteral("z"));
    page.setUpstreams({servers[1], servers[0]});
    QCOMPARE(page.selectedUpstreamIds(), QStringList{QStringLiteral("z")});
}

void TestSettingsPages::selectAllShortcut() {
    const SettingsIsolation isolation;
    ServersPoolsPage page;
    page.resize(900, 700);
    page.setUpstreams({{"z", "plain", "192.0.2.1"}, {"a", "plain", "192.0.2.2"}});
    page.setPools({{"zpool", "failover", {"z"}}, {"apool", "random", {"a"}}});
    page.show();
    QCoreApplication::processEvents();
    auto* u = accessibleChild<QTableWidget>(page, "Upstream servers");
    auto* p = accessibleChild<QTableWidget>(page, "Server pools");
    QVERIFY(u && p);
    for (auto* t : {u, p}) {
        t->setFocus();
        QTRY_VERIFY(t->hasFocus());
        QTest::keyClick(t, Qt::Key_A, Qt::ControlModifier);
        QCOMPARE(t == u ? page.selectedUpstreamIds().size() : page.selectedPoolIds().size(), 2);
        auto* edit = page.findChild<QPushButton*>(t == u ? "editUpstreamButton" : "editPoolButton");
        auto* remove = page.findChild<QPushButton*>(t == u ? "deleteUpstreamButton" : "deletePoolButton");
        QVERIFY(edit && remove);
        QVERIFY(!edit->isEnabled());
        QVERIFY(remove->isEnabled());
        if (t == u) {
            QVERIFY(page.findChild<QPushButton*>("testUpstreamButton")->isEnabled());
            QVERIFY(page.selectedPoolIds().isEmpty());
        }
        QTest::keyClick(t, Qt::Key_Escape);
        QVERIFY((t == u ? page.selectedUpstreamIds() : page.selectedPoolIds()).isEmpty());
    }
}

void TestSettingsPages::checkboxSelectionUsesAssetAndSurvivesSort() {
    const SettingsIsolation isolation;
    ServersPoolsPage page;
    page.resize(900, 700);
    page.setUpstreams({{"z", "plain", "192.0.2.1"}, {"a", "plain", "192.0.2.2"}});
    page.setPools({{"zpool", "failover", {"z"}}, {"apool", "random", {"a"}}});
    page.show();
    QCoreApplication::processEvents();
    // Only SelectableTable views use the asset checkbox. RulesPage's plain
    // QTableWidget is also a child of the DNS form and is out of scope.
    const auto selectableTables = page.findChildren<SelectableTable*>();
    QCOMPARE(selectableTables.size(), 2);
    for (auto* selectable : selectableTables) {
        auto* t = selectable->tableWidget();
        QVERIFY(t);
        auto click = [t](int row) {
            QStyleOptionViewItem opt;
            opt.initFrom(t);
            opt.widget = t;
            opt.features = QStyleOptionViewItem::HasCheckIndicator | QStyleOptionViewItem::HasDisplay;
            opt.rect = t->visualItemRect(t->item(row, 0));
            const auto box = t->style()->subElementRect(QStyle::SE_ItemViewItemCheckIndicator, &opt, t);
            QTest::mouseClick(t->viewport(), Qt::LeftButton, Qt::NoModifier, box.center());
        };
        QVERIFY(t->styleSheet().contains(QStringLiteral(":/icons/resolver-checked.svg")));
        QVERIFY(t->item(0, 0)->data(Qt::CheckStateRole).isValid());
        QVERIFY(!(t->item(0, 0)->flags() & Qt::ItemIsUserCheckable));
        click(0);
        click(1);
        QCOMPARE(t->selectionModel()->selectedRows().size(), 2);
        for (int i : {0, 1}) QCOMPARE(t->item(i, 0)->checkState(), Qt::Checked);
        click(0);
        QCOMPARE(t->selectionModel()->selectedRows().size(), 1);
        QCOMPARE(t->item(0, 0)->checkState(), Qt::Unchecked);
        const QString checkedId = t->item(1, 0)->data(Qt::UserRole).toString();
        t->sortItems(1, Qt::AscendingOrder);
        int checkedRow = -1;
        for (int r = 0; r < t->rowCount(); ++r) {
            if (t->item(r, 0)->data(Qt::UserRole).toString() == checkedId) checkedRow = r;
        }
        QVERIFY(checkedRow >= 0);
        QCOMPARE(t->item(checkedRow, 0)->checkState(), Qt::Checked);
        for (int r = 0; r < t->rowCount(); ++r) {
            if (r != checkedRow) QCOMPARE(t->item(r, 0)->checkState(), Qt::Unchecked);
        }
        t->setFocus();
        QTRY_VERIFY(t->hasFocus());
        QTest::keyClick(t, Qt::Key_A, Qt::ControlModifier);
        for (int i : {0, 1}) QCOMPARE(t->item(i, 0)->checkState(), Qt::Checked);
    }
}

void TestSettingsPages::bulkDeletePlanReportsDependents() {
    Config config = routingConfig();
    config.upstreams.push_back({"backup", "plain", "192.0.2.9", "", 53});
    auto plan = planUpstreamDeletion(config, {QStringLiteral("offline")});
    QCOMPARE(plan.size(), size_t(1));
    QCOMPARE(plan.front().id, QStringLiteral("offline"));
    QVERIFY(plan.front().dependents.contains(QStringLiteral("pool 'priority'")));
    QVERIFY(!plan.front().dependents.contains(QStringLiteral("the default target")));
    config.defaultTarget = "offline";
    plan = planUpstreamDeletion(config, {QStringLiteral("offline")});
    QVERIFY(plan.front().dependents.contains(QStringLiteral("the default target")));
    Config single = config;
    single.upstreams.resize(1);
    plan = planUpstreamDeletion(single, {QStringLiteral("offline")});
    QVERIFY(plan.front().dependents.contains(
        QStringLiteral("the last upstream cannot be removed")));
    Config poolConfig = routingConfig();
    const auto poolPlan = planPoolDeletion(poolConfig, {QStringLiteral("priority")});
    QCOMPARE(poolPlan.size(), size_t(1));
    QVERIFY(poolPlan.front().dependents.contains(QStringLiteral("the default target")));
    QVERIFY(poolPlan.front().dependents.contains(QStringLiteral("rule 'route'")));
}

void TestSettingsPages::bulkDeleteFlowEmitsWithIdsAndResets() {
    const SettingsIsolation isolation;
    ServersPoolsPage page;
    page.setUpstreams({{"z", "plain", "192.0.2.1"}, {"a", "plain", "192.0.2.2"}});
    auto* u = accessibleChild<QTableWidget>(page, "Upstream servers");
    auto* remove = page.findChild<QPushButton*>("deleteUpstreamButton");
    QVERIFY(u && remove);
    QSignalSpy deletes(&page, &ServersPoolsPage::deleteUpstreamsRequested);
    QVERIFY(deletes.isValid());
    u->selectionModel()->select(u->model()->index(0, 0),
                                QItemSelectionModel::Select | QItemSelectionModel::Rows);
    u->selectionModel()->select(u->model()->index(1, 0),
                                QItemSelectionModel::Select | QItemSelectionModel::Rows);
    QCOMPARE(page.selectedUpstreamIds(), (QStringList{QStringLiteral("z"), QStringLiteral("a")}));
    remove->click();
    QCOMPARE(deletes.count(), 1);
    QCOMPARE(deletes.at(0).at(0).toStringList(),
             (QStringList{QStringLiteral("z"), QStringLiteral("a")}));
    page.clearUpstreamSelection();
    QCOMPARE(page.selectedUpstreamIds(), QStringList());
    QVERIFY(!remove->isEnabled());
}

void TestSettingsPages::bulkTestKeepsSelectionAndReportsPerRow() {
    const SettingsIsolation isolation;
    ServersPoolsPage page;
    page.setUpstreams({{"z", "plain", "192.0.2.1"}, {"a", "plain", "192.0.2.2"}});
    auto* u = accessibleChild<QTableWidget>(page, "Upstream servers");
    auto* test = page.findChild<QPushButton*>("testUpstreamButton");
    QVERIFY(u && test);
    QSignalSpy tests(&page, &ServersPoolsPage::testUpstreamsRequested);
    QVERIFY(tests.isValid());
    u->selectRow(0);
    u->selectionModel()->select(u->model()->index(1, 0),
                                QItemSelectionModel::Select | QItemSelectionModel::Rows);
    test->click();
    QCOMPARE(tests.count(), 1);
    QCOMPARE(tests.at(0).at(0).toStringList(), (QStringList{QStringLiteral("z"), QStringLiteral("a")}));
    page.setUpstreamStatus(QStringLiteral("z"), QStringLiteral("Testing…"), false);
    u->sortItems(1, Qt::DescendingOrder);
    int zRow = -1;
    for (int r = 0; r < u->rowCount(); ++r) {
        if (u->item(r, 0)->data(Qt::UserRole).toString() == QStringLiteral("z")) zRow = r;
    }
    QVERIFY(zRow >= 0);
    QCOMPARE(u->item(zRow, 6)->text(), QStringLiteral("Testing…"));
    QCOMPARE(page.selectedUpstreamIds().size(), 2);
}

void TestSettingsPages::bulkTestSummaryAggregatesFailures() {
    const QVector<QPair<QString, bool>> results{
        {QStringLiteral("alpha"), true},
        {QStringLiteral("beta"), false},
        {QStringLiteral("gamma"), true}};
    const QString summary = summarizeTestResults(results);
    QVERIFY(summary.contains(QStringLiteral("Tested 3: 2 passed, 1 failed")));
    QVERIFY(summary.contains(QStringLiteral("beta")));
}

void TestSettingsPages::queryLogSettingPersistsAndApplies() {
    const SettingsIsolation isolation;
    SettingsPage page;
    auto* show = accessibleChild<QCheckBox>(page, "Show query log");
    auto* filter = accessibleChild<QComboBox>(page, "Default status filter");
    QVERIFY(show && filter);
    QSignalSpy display(&page, &SettingsPage::queryLogDisplayChanged);
    QVERIFY(display.isValid());
    page.setValues(Config{});
    QVERIFY(show->isChecked());
    QCOMPARE(filter->currentData().toString(), QString());
    show->setChecked(false);
    QCOMPARE(display.count(), 1);
    QCOMPARE(display.at(0).at(0).toBool(), false);
    QCOMPARE(loadQueryLogSettings().enabled, false);
    filter->setCurrentIndex(filter->findData(QStringLiteral("Blocked")));
    QCOMPARE(loadQueryLogSettings().statusFilter, QStringLiteral("Blocked"));
    SettingsPage reopened;
    reopened.setValues(Config{});
    QVERIFY(!accessibleChild<QCheckBox>(reopened, "Show query log")->isChecked());
    QCOMPARE(accessibleChild<QComboBox>(reopened, "Default status filter")->currentData().toString(),
             QStringLiteral("Blocked"));
    saveQueryLogSettings(QueryLogSettings{});  // do not leak into later tests
}

void TestSettingsPages::overviewLatencyTransitions() {
    OverviewPage page;
    for (auto* group : page.findChildren<QGroupBox*>()) {
        QVERIFY(group->title() != QStringLiteral("Protection"));
    }
    QVERIFY(!button(page, QStringLiteral("Start / Stop")));
    QVERIFY(!button(page, QStringLiteral("Save Changes")));
    QVERIFY(!button(page, QStringLiteral("Flush Cache")));
    auto* table = accessibleChild<QTableWidget>(page, "Upstream latency table");
    QVERIFY(table);
    page.setUpstreamCount(2);
    page.setUpstreamRow(0, "offline", "dot", "resolver.example");
    page.setUpstreamRow(1, "backup", "plain", "192.0.2.2");
    QCOMPARE(table->item(0, 3)->text(), QStringLiteral("Not tested"));
    page.setLatency(0, OverviewPage::LatencyState::Testing, {});
    QCOMPARE(table->item(0, 3)->text(), QString::fromUtf8("Testing…"));
    QCOMPARE(table->item(0, 3)->foreground().color(), Theme::warning());
    page.setLatency(0, OverviewPage::LatencyState::Success, "12 ms");
    QCOMPARE(table->item(0, 3)->text(), QString::fromUtf8("Success — 12 ms"));
    QCOMPARE(table->item(0, 3)->foreground().color(), Theme::success());
    page.setLatency(0, OverviewPage::LatencyState::Failure, "timeout");
    QCOMPARE(table->item(0, 3)->text(), QString::fromUtf8("Failure — timeout"));
    QCOMPARE(table->item(0, 3)->foreground().color(), Theme::danger());
    page.setLatency(0, OverviewPage::LatencyState::Success, {});
    QCOMPARE(table->item(0, 3)->text(), QStringLiteral("Success"));
    page.setLatency(1, OverviewPage::LatencyState::Failure, {});
    QCOMPARE(table->item(1, 3)->text(), QStringLiteral("Failure"));
    page.clearLatency();
    for (int row = 0; row < table->rowCount(); ++row) {
        QCOMPARE(table->item(row, 3)->text(), QStringLiteral("Not tested"));
        QCOMPARE(table->item(row, 3)->foreground().color(), Theme::textMuted());
    }
    QCOMPARE(table->item(0, 0)->text(), QStringLiteral("offline"));
    QCOMPARE(table->item(1, 2)->text(), QStringLiteral("192.0.2.2"));
}

void TestSettingsPages::systemLogAppendAndClear() {
    SystemLogPage page;
    auto* log = accessibleChild<QPlainTextEdit>(page, "System diagnostics log");
    QVERIFY(log);
    QVERIFY(log->isReadOnly());
    QVERIFY(log->toPlainText().isEmpty());
    page.appendLine(QStringLiteral("first <literal>"));
    page.appendLine(QString::fromUtf8("second — diagnostics"));
    QCOMPARE(log->toPlainText(), QString::fromUtf8("first <literal>\nsecond — diagnostics"));
    page.resize(360, 180);
    page.show();
    for (int line = 0; line < 160; ++line) {
        page.appendLine(QStringLiteral("diagnostic line %1").arg(line));
    }
    QCoreApplication::processEvents();
    auto* scrollBar = log->verticalScrollBar();
    QVERIFY(scrollBar->maximum() > 0);
    scrollBar->setValue(0);
    page.appendLine(QStringLiteral("new line while reading history"));
    QCoreApplication::processEvents();
    QCOMPARE(scrollBar->value(), 0);
    auto* latest = button(page, "Latest");
    QVERIFY(latest && latest->isEnabled());
    latest->click();
    QCOMPARE(scrollBar->value(), scrollBar->maximum());
    page.appendLine(QStringLiteral("newest line while following"));
    QCoreApplication::processEvents();
    QCOMPARE(scrollBar->value(), scrollBar->maximum());
    auto* clear = button(page, "Clear Log");
    auto* folder = button(page, "Open Data Folder");
    QVERIFY(clear && folder);
    QSignalSpy open(&page, &SystemLogPage::openDataFolderRequested);
    QVERIFY(open.isValid());
    clear->click();
    QVERIFY(log->toPlainText().isEmpty());
    QCOMPARE(open.count(), 0);
    page.appendLine(QStringLiteral("after clear"));
    QCOMPARE(log->toPlainText(), QStringLiteral("after clear"));
    page.clear();
    QVERIFY(log->toPlainText().isEmpty());
    folder->click();
    QCOMPARE(open.count(), 1);
    auto* search = page.findChild<QLineEdit*>();
    auto* level = page.findChild<QComboBox*>();
    QVERIFY(search && level);
    level->setCurrentText(QStringLiteral("ERROR"));
    search->setText(QStringLiteral("dns"));
    const QString error = QStringLiteral("2026-12-13 12:10:20 [ERROR] DNS unavailable");
    page.appendLine(error);
    page.appendLine(QStringLiteral("2026-12-13 12:10:21 [INFO] DNS recovered after [ERROR]"));
    page.appendLine(QStringLiteral("2026-12-13 12:10:22 [ERROR] Timeout"));
    QCOMPARE(log->toPlainText(), error);
    for (int i = 0; i < 4998; ++i) page.appendLine(QStringLiteral("[DEBUG] other"));
    QVERIFY(log->toPlainText().isEmpty());
    search->clear();
    QVERIFY(log->toPlainText().endsWith(QStringLiteral("Timeout")));
    page.clear();
    level->setCurrentIndex(0);
    QVERIFY(log->toPlainText().isEmpty());
    page.hide();
}

void TestSettingsPages::dnsBehaviorInDnsTab() {
    SettingsPage page;
    auto* tabs = page.findChild<QTabWidget*>();
    QVERIFY(tabs && tabs->widget(0) && tabs->widget(1));
    QCOMPARE(tabs->tabText(0), QStringLiteral("General"));
    QCOMPARE(tabs->tabText(1), QStringLiteral("DNS"));
    auto* general = tabs->widget(0);
    auto* dns = tabs->widget(1);

    auto findCard = [&](const QString& heading) -> QWidget* {
        for (auto* title : page.findChildren<QLabel*>(QStringLiteral("settingsHeading"))) {
            if (title->text() == heading) {
                if (!dns->isAncestorOf(title)) return nullptr;
                return title->parentWidget();
            }
        }
        return nullptr;
    };
    QWidget* policyCard = findCard(QStringLiteral("DNS Protection"));
    QWidget* checksCard = findCard(QStringLiteral("Validation & Diagnostics"));
    QVERIFY(policyCard);
    QVERIFY(checksCard);
    QVERIFY(findCard(QStringLiteral("Listener & Cache")));
    QVERIFY(findCard(QStringLiteral("System Integration")));

    auto* host = checksCard->findChild<QLineEdit*>(QStringLiteral("testHostname"));
    auto* count = checksCard->findChild<QSpinBox*>(QStringLiteral("concurrentServerChecks"));
    QVERIFY(host && count);
    page.setValues(Config{});
    QCOMPARE(host->text(), QStringLiteral("example.com"));
    QCOMPARE(host->layoutDirection(), Qt::LeftToRight);
    QCOMPARE(count->value(), 10);
    QCOMPARE(count->minimum(), 1);
    QCOMPARE(count->maximum(), 64);
    host->setText(QStringLiteral(" probe.example "));
    count->setValue(3);
    Config changed;
    page.applyTo(changed);
    page.setValues(Config{});
    page.setValues(changed);
    QCOMPARE(host->text(), QStringLiteral("probe.example"));
    QCOMPARE(count->value(), 3);
    QSignalSpy save(&page, &SettingsPage::saveRequested);
    const char* names[] = {"clearDnsCacheOnChange", "interceptInjectedDns",
                           "blockSystemDnsTcp", "captivePortalAndLocalBypass"};
    bool Config::*fields[] = {&Config::clearDnsCacheOnChange, &Config::interceptInjectedDns,
                              &Config::blockSystemDnsTcp, &Config::captivePortalAndLocalBypass};
    for (int mask = 0; mask < 16; ++mask) {
        Config in;
        for (int i = 0; i < 4; ++i) in.*fields[i] = bool(mask & (1 << i));
        page.setValues(in);
        for (int i = 0; i < 4; ++i) {
            const auto name = QString::fromLatin1(names[i]);
            auto* box = dns->findChild<QCheckBox*>(name);
            QVERIFY2(box, names[i]);
            QVERIFY2(!general->findChild<QCheckBox*>(name), names[i]);
            QVERIFY2(policyCard->isAncestorOf(box) || box->parentWidget() == policyCard, names[i]);
            QCOMPARE(box->isChecked(), in.*fields[i]);
            QVERIFY2(box->isEnabled(), names[i]);
            box->click();
        }
        Config out;
        page.applyTo(out);
        for (int i = 0; i < 4; ++i) QCOMPARE(out.*fields[i], !(in.*fields[i]));
    }
    QCOMPARE(save.count(), 0);
}

QTEST_MAIN(TestSettingsPages)
#include "test_settingspages.moc"
