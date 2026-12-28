#include "ui/pages/ServersPoolsPage.h"
#include "ui/personal/PersonalPage.h"

#include <QApplication>
#include <QDialog>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QMenu>
#include <QMessageBox>
#include <QPushButton>
#include <QScopeGuard>
#include <QSettings>
#include <QSpinBox>
#include <QTabWidget>
#include <QTableWidget>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QTemporaryFile>
#include <QTimer>
#include <QUdpSocket>
#include <QtTest>
#include <functional>
#include <thread>

using namespace personal;

namespace {
struct MenuCapture {
    QString objectName;
    QStringList entries;
    QStringList disabled;
};

MenuCapture openContextMenu(QWidget& owner, QTableWidget* view, const QPoint& pos,
                             const QString& choose, const std::function<void()>& afterClick = {}) {
    MenuCapture capture;
    QTimer::singleShot(0, &owner, [&] {
        auto* menu = qobject_cast<QMenu*>(QApplication::activePopupWidget());
        if (!menu) return;
        capture.objectName = menu->objectName();
        for (QAction* action : menu->actions()) {
            capture.entries << (action->isSeparator() ? QStringLiteral("-") : action->text());
            if (!action->isSeparator() && action->isVisible() && !action->isEnabled())
                capture.disabled << action->text();
        }
        if (!choose.isEmpty()) {
            for (QAction* action : menu->actions()) {
                if (action->isSeparator() || action->text() != choose) continue;
                if (!action->isEnabled()) {
                    menu->close();
                    return;
                }
                if (afterClick) QTimer::singleShot(0, &owner, afterClick);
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

namespace {
const QByteArray kControlPrefix =
    "/opt/9ns-personal/9ns --config=/var/lib/9ns-personal/config.yaml personal ";
}  // namespace

class FakeHost : public Remote {
public:
    bool owned = false, active = false, conflict = false, fail = false;
    QByteArray owner = QByteArray(32, 'a');
    QList<QByteArray> commands;
    QByteArray upload;
    QByteArray partial;
    QByteArray failCommand;
    QByteArray controlDns =
        "{\"ratelimit\":0,\"cache_size\":0,\"dnssec\":false,"
        "\"upstream_servers\":[\"udp://1.1.1.1\"]}";
    bool locked = false;

    void lock() override { locked = true; }
    QByteArray execute(const QByteArray& cmd, const QByteArray& input) override {
        commands << cmd;
        if (!failCommand.isEmpty() && cmd.startsWith(failCommand)) throw QStringLiteral("Injected failure");
        if (cmd == "id -u") return "0";
        if (cmd.startsWith(kControlPrefix)) {
            if (fail) throw QStringLiteral("Unavailable");
            const QByteArray words = cmd.mid(kControlPrefix.size());
            if (words == "health") return "{\"ok\":true}";
            if (words == "info") return "{\"version\":\"1.2\",\"os\":\"linux\"}";
            if (words == "settings get") return "{\"dns\":" + controlDns + "}";
            if (words == "settings patch-dns") {
                QJsonParseError error;
                const auto patch = QJsonDocument::fromJson(input, &error);
                if (error.error != QJsonParseError::NoError || !patch.isObject())
                    return "{\"code\":\"\",\"msg\":\"decoding: expected JSON object\"}";
                auto obj = QJsonDocument::fromJson(controlDns).object();
                const auto patchObj = patch.object();
                for (auto it = patchObj.begin(); it != patchObj.end(); ++it)
                    obj.insert(it.key(), it.value());
                controlDns = QJsonDocument(obj).toJson(QJsonDocument::Compact);
                return QByteArray("{\"dns\":") + controlDns + "}";
            }
            return "{\"code\":\"\",\"msg\":\"unknown operation\"}";
        }
        if (!locked) throw QStringLiteral("Mutation outside lock");
        if (cmd == "uname -m") return "x86_64";
        if (cmd.contains("LoadState")) return owned ? "loaded" : "not-found";
        if (cmd.contains("ActiveState")) return active ? "active" : "inactive";
        if (cmd.contains("FragmentPath")) return "/etc/systemd/system/9ns-personal.service";
        if (cmd.startsWith("readlink -f ")) return "/opt/9ns-personal/9ns-personal.service";
        if (cmd.startsWith("find /opt")) return owned ? "/opt/9ns-personal" : "";
        if (cmd.startsWith("cat ")) return owner;
        if (cmd.startsWith("ss ")) return conflict ? "busy" : "";
        if (cmd.startsWith("df ")) return "Available\n999999999";
        if (cmd.startsWith("stat -c %s")) {
            upload = partial;
            return QByteArray::number(partial.size());
        }
        if (cmd.startsWith("dd ")) {
            if (cmd.contains("oflag=append")) upload += input;
            else upload = input;
        }
        if (cmd.startsWith("sha256sum")) return QCryptographicHash::hash(upload, QCryptographicHash::Sha256).toHex();
        return {};
    }
    QByteArray forward(int port, const QByteArray& request) override {
        if (fail) throw QStringLiteral("Unavailable");
        Q_ASSERT(port == 15353);
        auto packet = request;
        packet[4] = char(0x81);
        packet[9] = 1;
        return packet;
    }
};

class PersonalTests : public QObject {
    Q_OBJECT
    const Target target{"192.0.2.1", "root", "test", QString(32,'a'), 22};
private slots:
    void endpoint() {
        auto t = target;
        QVERIFY(t.valid());
        t.domain = "dns.example.org";
        QVERIFY(t.valid());
        for (auto bad : {"https://dns.example.org", "example.org:22", "a..example", "127.0.0.1", "-a.example"}) {
            t.domain = bad;
            QVERIFY(!t.valid());
        }
        t.domain.clear();
        t.address = "2001:db8::7";
        QVERIFY(t.valid());
        for (auto bad : {"127.0.0.1", "::1", "169.254.169.254", "server; ls", "0.0.0.0"}) {
            t.address = bad;
            QVERIFY(!t.valid());
        }
        t = target;
        t.user = "root; echo";
        QVERIFY(!t.valid());
    }
    void preflight() {
        Job job;
        FakeHost host;
        Request req{target, {}, Action::Check};
        QCOMPARE(operate(host, req, job).status, "Ready");
        QVERIFY(host.commands.contains("ss -H -lntu '( sport = :15353 )'"));
        for (const auto& command : host.commands) QVERIFY(!command.contains("3000"));
        host.conflict = true;
        QVERIFY_THROWS_EXCEPTION(QString, operate(host, req, job));
        host.owned = true;
        host.owner = "someone else";
        req.action = Action::Remove;
        QVERIFY_THROWS_EXCEPTION(QString, operate(host, req, job));
        for (auto cmd : host.commands) QVERIFY(!cmd.startsWith("rm ") && !cmd.startsWith("systemctl disable"));
    }
    void deployment() {
        QTemporaryFile binary;
        QVERIFY(binary.open());
        auto bytes = QByteArray::fromHex("7f454c460201") + QByteArray(100,0);
        bytes[18] = 62;
        binary.write(bytes);
        binary.close();
        Request req{target, {}, Action::Deploy, binary.fileName(), "invalid"};
        Job job;
        FakeHost host;
        QVERIFY_THROWS_EXCEPTION(QString, operate(host, req, job));
        QVERIFY(!host.commands.contains("mkdir -m 755 /opt/9ns-personal"));
        req.digest = QCryptographicHash::hash(bytes, QCryptographicHash::Sha256).toHex();
        host.partial = bytes.left(40);
        QCOMPARE(operate(host, req, job).status, "Running");
        QCOMPARE(host.upload, bytes);
        QVERIFY(host.commands.contains("dd status=none of=/opt/9ns-personal/9ns.pending oflag=append conv=notrunc"));
        QVERIFY(host.commands.contains("systemctl restart 9ns-personal.service"));
        host.partial = "corrupted";
        host.commands.clear();
        QCOMPARE(operate(host, req, job).status, "Running");
        QVERIFY(!host.commands.contains("dd status=none of=/opt/9ns-personal/9ns.pending oflag=append conv=notrunc"));
        host.owned = host.active = host.fail = true;
        QVERIFY_THROWS_EXCEPTION(QString, operate(host, req, job));
        QVERIFY(host.commands.contains("mv -fT /opt/9ns-personal/9ns.previous /opt/9ns-personal/9ns"));
        QVERIFY(host.commands.contains("systemctl start 9ns-personal.service"));
        for (const QByteArray name : {"default.yaml", "9ns-personal.service"}) {
            const auto path = "/opt/9ns-personal/" + name;
            QVERIFY(host.commands.contains("mv -fT " + path + ".previous " + path));
        }
        for (const QByteArray name : {"default.yaml", "9ns-personal.service", "9ns"}) {
            FakeHost interrupted;
            interrupted.owned = interrupted.active = true;
            interrupted.failCommand = "dd status=none of=/opt/9ns-personal/" + name + ".pending";
            QVERIFY_THROWS_EXCEPTION(QString, operate(interrupted, req, job));
            for (const auto& cmd : interrupted.commands) {
                QVERIFY(!cmd.startsWith("mv -fT "));
                QVERIFY(!cmd.startsWith("systemctl restart"));
            }
        }
        FakeHost partiallyPromoted;
        partiallyPromoted.owned = partiallyPromoted.active = true;
        partiallyPromoted.failCommand = "mv -fT /opt/9ns-personal/9ns.pending";
        QVERIFY_THROWS_EXCEPTION(QString, operate(partiallyPromoted, req, job));
        QVERIFY(partiallyPromoted.commands.contains("mv -fT /opt/9ns-personal/default.yaml.previous /opt/9ns-personal/default.yaml"));
        QVERIFY(!partiallyPromoted.commands.contains("systemctl restart 9ns-personal.service"));
        FakeHost fresh;
        fresh.failCommand = "dd status=none of=/opt/9ns-personal/owner.pending";
        QVERIFY_THROWS_EXCEPTION(QString, operate(fresh, req, job));
        QVERIFY(fresh.commands.contains("rm -rf /opt/9ns-personal"));
    }
    void settingsBoundary() {
        FakeHost host;
        host.owned = true;
        Job job;
        Request req{target, {}, Action::Settings};
        req.patch.insert("addresses", "0.0.0.0");
        QVERIFY_THROWS_EXCEPTION(QString, operate(host, req, job));
    }
    void settingsRoundTrip() {
        FakeHost host;
        host.owned = true;
        Job job;
        Request req{target, {}, Action::Settings};
        auto result = operate(host, req, job);
        QCOMPARE(result.details["ratelimit"].toInt(), 0);
        req.patch.insert("ratelimit", 12);
        req.patch.insert("cache_size", 4096);
        req.patch.insert("dnssec", true);
        req.patch.insert("upstream_servers", QJsonArray{"udp://9.9.9.9"});
        result = operate(host, req, job);
        QCOMPARE(result.details["ratelimit"].toInt(), 12);
        QCOMPARE(result.details["cache_size"].toInt(), 4096);
        QVERIFY(result.details["dnssec"].toBool());
        QCOMPARE(result.details["upstream_servers"].toArray().first().toString(),
                 QStringLiteral("udp://9.9.9.9"));
        bool sawPatch = false;
        for (const auto& command : host.commands) {
            QVERIFY(!command.contains("3000"));
            if (command == kControlPrefix + "settings patch-dns") sawPatch = true;
        }
        QVERIFY(sawPatch);
    }
    void privateTunnel() {
        FakeHost host;
        Request req{target, {}, Action::Tunnel};
        QUdpSocket udp;
        QVERIFY(udp.bind(QHostAddress::LocalHost, 0));
        req.localPort = udp.localPort();
        udp.close();
        Job job;
        job.start();
        job.setProgressRange(0, 100);
        auto future = job.future();
        std::thread thread([&] {
            try { operate(host, req, job); } catch (const QString&) {}
            job.finish();
        });
        {
            auto cleanup = qScopeGuard([&] { future.cancel(); thread.join(); });
            QTRY_COMPARE_WITH_TIMEOUT(future.progressValue(), 100, 2000);
            auto query = QByteArray::fromHex("923401000001000000000000076578616d706c6503636f6d0000010001");
            QCOMPARE(udp.writeDatagram(query, QHostAddress::LocalHost, req.localPort), query.size());
            QVERIFY(udp.waitForReadyRead(2000));
            QByteArray response(512, 0);
            QCOMPARE(udp.readDatagram(response.data(), response.size()), query.size());
            QCOMPARE(response.left(2), query.left(2));
            QTcpSocket tcp;
            tcp.connectToHost(QHostAddress::LocalHost, req.localPort);
            QVERIFY(tcp.waitForConnected(2000));
            QByteArray frame(2, 0);
            frame[1] = char(query.size());
            tcp.write(frame + query);
            QVERIFY(tcp.waitForReadyRead(2000));
            QCOMPARE(tcp.read(4), frame + query.left(2));
        }
        for (const auto& command : host.commands) QVERIFY(!command.contains("3000"));
    }
    void setupFromDnsServers() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        // SelectableTable saves column state using the default format on destruction.
        const auto format = QSettings::defaultFormat();
        const auto restore = qScopeGuard([format] { QSettings::setDefaultFormat(format); });
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, dir.path());
        ServersPoolsPage page;
        page.showDnsServersTab();
        page.show();
        auto* tabs = page.findChild<QTabWidget*>("serversPoolsTabs");
        auto* setup = page.findChild<QPushButton*>("setupPersonalServerButton");
        QVERIFY(tabs && setup && setup->isVisible() && setup->isEnabled());
        bool opened = false;
        QTimer::singleShot(0, &page, [&] {
            auto* dialog = qobject_cast<QDialog*>(QApplication::activeModalWidget());
            if (!dialog) return;
            auto* port = dialog->findChild<QSpinBox*>();
            opened = dialog->windowTitle() == "Create DNS Server" && port && port->value() == 22;
            dialog->reject();
        });
        setup->click();
        QVERIFY(opened);
        auto* personal = qobject_cast<PersonalPage*>(tabs->currentWidget());
        QVERIFY(personal);
        auto* profiles = personal->findChild<QTableWidget*>();
        QVERIFY(profiles);
        QCOMPARE(profiles->rowCount(), 0);
    }
    void emptyPage() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, dir.path());
        PersonalPage page(nullptr);
        QCOMPARE(page.findChild<QTableWidget*>()->rowCount(), 0);
        int enabled = 0;
        for (auto* button : page.findChildren<QPushButton*>()) if (button->isEnabled()) ++enabled;
        QCOMPARE(enabled, 1);
    }
    void contextMenuOffersProfileActions() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, dir.path());
        QSettings store(QSettings::IniFormat, QSettings::UserScope, "9ns", "personal");
        QJsonArray servers;
        servers.append(QJsonObject{
            {"name", "edge"}, {"address", "192.0.2.1"}, {"user", "root"},
            {"port", 22}, {"pin", QString(64, 'a')}, {"id", QString(32, 'b')},
            {"local", 53530}, {"status", "Ready"}, {"created", "2026-01-01 00:00:00"},
            {"history", QJsonArray{QStringLiteral("2026-01-01 00:00:00  Ready")}}});
        servers.append(QJsonObject{
            {"name", "fresh"}, {"address", "192.0.2.2"}, {"user", "root"},
            {"port", 22}, {"pin", QString()}, {"id", QString(32, 'c')},
            {"local", 53531}, {"status", "Unverified"}, {"created", "2026-01-01 00:00:00"},
            {"history", QJsonArray{}}});
        store.setValue("servers", QJsonDocument(servers).toJson(QJsonDocument::Compact));
        store.sync();

        PersonalPage page(nullptr);
        page.show();
        auto* table = page.findChild<QTableWidget*>();
        QVERIFY(table);
        QCOMPARE(table->rowCount(), 2);
        QCOMPARE(table->contextMenuPolicy(), Qt::CustomContextMenu);
        auto* manageMenu = page.findChild<QMenu*>(QStringLiteral("personalManageMenu"));
        QVERIFY(manageMenu);
        QStringList manageEntries;
        for (QAction* action : manageMenu->actions()) {
            manageEntries << (action->isSeparator() ? QStringLiteral("-") : action->text());
        }
        QVERIFY(manageEntries.contains(QStringLiteral("Edit domain…")));
        QVERIFY(manageEntries.contains(QStringLiteral("Forget profile…")));
        QVERIFY(!manageEntries.contains(QStringLiteral("Test SSH")));

        const auto rowFor = [table](const QString& name) {
            for (int row = 0; row < table->rowCount(); ++row) {
                if (table->item(row, 0)->text() == name) return row;
            }
            return -1;
        };
        const int freshRow = rowFor(QStringLiteral("fresh"));
        const int edgeRow = rowFor(QStringLiteral("edge"));
        QVERIFY(freshRow >= 0 && edgeRow >= 0);
        table->clearSelection();
        const QPoint freshPos = table->visualItemRect(table->item(freshRow, 0)).center();
        const MenuCapture unpinned = openContextMenu(page, table, freshPos, QString());
        QCOMPARE(unpinned.objectName, QStringLiteral("personalContextMenu"));
        QStringList expectedEntries{
            QStringLiteral("Test SSH"), QStringLiteral("Deploy…"), QStringLiteral("Connect DNS"),
            QStringLiteral("-")};
#ifdef Q_OS_LINUX
        expectedEntries << QStringLiteral("Forget saved password…");
#endif
        expectedEntries << QStringLiteral("Edit domain…") << QStringLiteral("Check health")
                         << QStringLiteral("DNS settings…")
                         << QStringLiteral("Add connected resolver to DNS Servers")
                         << QStringLiteral("-") << QStringLiteral("Start service")
                         << QStringLiteral("Restart service…") << QStringLiteral("Stop service…")
                         << QStringLiteral("History") << QStringLiteral("-")
                         << QStringLiteral("Uninstall service…") << QStringLiteral("Forget profile…")
                         << QStringLiteral("-") << QStringLiteral("Create DNS Server…");
        QCOMPARE(unpinned.entries, expectedEntries);
        QCOMPARE(unpinned.disabled,
                 QStringList({QStringLiteral("Deploy…"), QStringLiteral("Connect DNS")}));
        QVERIFY(table->item(freshRow, 0)->isSelected());

        const QPoint edgePos = table->visualItemRect(table->item(edgeRow, 0)).center();
        const MenuCapture pinned = openContextMenu(page, table, edgePos, QString());
        QCOMPARE(pinned.disabled, QStringList());
        QVERIFY(table->item(edgeRow, 0)->isSelected());

        QPoint blank(2, table->viewport()->height() - 2);
        QVERIFY(!table->indexAt(blank).isValid());
        bool createOpened = false;
        const MenuCapture blankMenu = openContextMenu(page, table, blank, QStringLiteral("Create DNS Server…"),
                                                      [&createOpened] {
            auto* dialog = qobject_cast<QDialog*>(QApplication::activeModalWidget());
            if (dialog) {
                createOpened = dialog->windowTitle() == QStringLiteral("Create DNS Server");
                dialog->reject();
            }
        });
        QCOMPARE(blankMenu.objectName, QStringLiteral("personalContextMenu"));
        QCOMPARE(blankMenu.entries, QStringList({QStringLiteral("Create DNS Server…")}));
        QVERIFY(createOpened);

        bool forgotConfirmed = false;
        openContextMenu(page, table, edgePos, QStringLiteral("Forget profile…"), [&forgotConfirmed] {
            if (auto* box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget())) {
                forgotConfirmed = box->text().contains(QStringLiteral("Delete the local profile"));
                if (auto* yes = box->button(QMessageBox::Yes)) yes->click();
            }
        });
        QVERIFY(forgotConfirmed);
        QCOMPARE(table->rowCount(), 1);
        QCOMPARE(table->item(0, 0)->text(), QStringLiteral("fresh"));
    }
};
QTEST_MAIN(PersonalTests)
#include "test_personal.moc"
