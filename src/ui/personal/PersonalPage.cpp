#include <QCheckBox>
#include <QRegularExpression>
#include <algorithm>
#include "ui/personal/PersonalPage.h"
#include <QtConcurrentRun>
#include <QComboBox>
#include <QDateTime>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QHeaderView>
#include <QHostAddress>
#include <QInputDialog>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QProgressBar>
#include <QPushButton>
#include <QRandomGenerator>
#include <QSettings>
#include <QSpinBox>
#include <QTableWidget>
#include <QUuid>

namespace personal {
namespace {
QString now() { return QDateTime::currentDateTime().toString("yyyy-MM-dd HH:mm:ss"); }
QSettings registry() { return QSettings(QSettings::IniFormat, QSettings::UserScope, "9ns", "personal"); }
void buttons(QDialog& dialog, QFormLayout& form, const QString& title) {
    auto* box = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    box->button(QDialogButtonBox::Ok)->setText(title);
    QObject::connect(box, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    QObject::connect(box, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    form.addRow(box);
}

bool authenticate(QWidget* parent, Request& req) {
    QDialog dialog(parent);
    dialog.setWindowTitle(QObject::tr("SSH authentication"));
    QFormLayout form(&dialog);
    form.addRow(QObject::tr("Host"), new QLabel(req.target.user + "@" + req.target.address));
    QComboBox method;
    method.addItems({QObject::tr("Password"), QObject::tr("Private key"), QObject::tr("SSH agent")});
    QLineEdit secret;
    secret.setEchoMode(QLineEdit::Password);
    QPlainTextEdit key;
    key.setPlaceholderText(QObject::tr("Paste a private key or choose a file"));
    QPushButton load(QObject::tr("Choose private key…"));
    form.addRow(QObject::tr("Sign in with"), &method);
    form.addRow(&key);
    form.addRow(&load);
    QLabel label(QObject::tr("Password"));
    form.addRow(&label, &secret);
    key.hide();
    load.hide();
    QObject::connect(&method, &QComboBox::currentIndexChanged, [&](int index) {
        secret.clear();
        key.clear();
        key.setVisible(index == 1);
        label.setVisible(index != 2);
        secret.setVisible(index != 2);
        load.setVisible(index == 1);
        label.setText(index ? QObject::tr("Passphrase (optional)") : QObject::tr("Password"));
    });
    QObject::connect(&load, &QPushButton::clicked, [&] {
        QFile file(QFileDialog::getOpenFileName(&dialog, QObject::tr("SSH private key")));
        if (file.fileName().isEmpty()) return;
        if (!file.open(QIODevice::ReadOnly) || file.size() > 65536) {
            QMessageBox::warning(&dialog, dialog.windowTitle(), QObject::tr("Cannot read key or file exceeds 64 KiB."));
            return;
        }
        key.setPlainText(QString::fromUtf8(file.readAll()));
    });
    QCheckBox remember(QObject::tr("Remember password on this computer"));
#ifdef Q_OS_LINUX
    if (QFileInfo::exists("/usr/bin/systemd-creds")) {
        form.addRow(&remember);
        QObject::connect(&method, &QComboBox::currentIndexChanged, &remember,
                         [&](int index) { remember.setVisible(index == 0); });
    }
#endif
    buttons(dialog, form, QObject::tr("Connect"));
    while (dialog.exec()) {
        if (method.currentIndex() == 2) {
            req.login.agent = true;
            return true;
        }
        if (method.currentIndex() ? key.toPlainText().trimmed().isEmpty() || key.toPlainText().size() > 65536
                                  : secret.text().isEmpty()) {
            QMessageBox::warning(&dialog, dialog.windowTitle(), QObject::tr("Enter valid SSH credentials."));
            continue;
        }
        req.login.password = secret.text().toUtf8();
        req.login.remember = method.currentIndex() == 0 && remember.isChecked();
        if (method.currentIndex()) req.login.key = key.toPlainText().toUtf8();
        return true;
    }
    return false;
}
}

PersonalPage::PersonalPage(QWidget* parent) : QWidget(parent) {
    auto* layout = new QVBoxLayout(this);
    auto* bar = new QHBoxLayout;
    auto* add = new QPushButton(tr("Create DNS Server…"));
    check = new QPushButton(tr("Test SSH"));
    deploy = new QPushButton(tr("Deploy…"));
    use = new QPushButton(tr("Connect DNS"));
    manage = new QPushButton(tr("Manage"));
    bar->addWidget(add);
    bar->addStretch();
    for (auto* button : {check, deploy, use, manage}) bar->addWidget(button);
    layout->addLayout(bar);
    table = new QTableWidget(0, 6);
    table->setHorizontalHeaderLabels({tr("Server"), tr("Address"), tr("Last result"), tr("Version"),
                                      tr("Last check"), tr("DNS tunnel")});
    table->setSelectionBehavior(QAbstractItemView::SelectRows);
    table->setSelectionMode(QAbstractItemView::SingleSelection);
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table->verticalHeader()->hide();
    table->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    table->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    layout->addWidget(table, 1);
    progress = new QProgressBar;
    layout->addWidget(progress);
    detail = new QLabel;
    detail->setWordWrap(true);
    detail->setTextFormat(Qt::PlainText);
    detail->setTextInteractionFlags(Qt::TextSelectableByMouse);
    layout->addWidget(detail);
    auto* menu = new QMenu(manage);
    menu->setObjectName(QStringLiteral("personalManageMenu"));
    manage->setMenu(menu);
    populateMenu(*menu, false);
    table->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(table, &QWidget::customContextMenuRequested, this, [this](const QPoint& pos) {
        const QModelIndex index = table->indexAt(pos);
        if (index.isValid()) table->selectRow(index.row());
        QMenu menu(this);
        menu.setObjectName(QStringLiteral("personalContextMenu"));
        if (index.isValid()) {
            populateMenu(menu, true);
        } else {
            menu.addAction(tr("Create DNS Server…"), this, &PersonalPage::createServer);
        }
        menu.exec(table->viewport()->mapToGlobal(pos));
    });
    connect(add, &QPushButton::clicked, this, &PersonalPage::createServer);
    connect(check, &QPushButton::clicked, this, [this]{ start(Action::Check); });
    connect(deploy, &QPushButton::clicked, this, [this]{ start(Action::Deploy); });
    connect(use, &QPushButton::clicked, this, &PersonalPage::toggleTunnel);
    connect(table, &QTableWidget::itemSelectionChanged, this, &PersonalPage::refresh);
    for (auto value : QJsonDocument::fromJson(registry().value("servers").toByteArray()).array()) {
        auto o = value.toObject();
        Profile p;
        p.target = {o["address"].toString(), o["user"].toString(), o["pin"].toString(),
                    o["id"].toString(), o["port"].toInt()};
        p.target.domain = o["domain"].toString();
        if (!p.target.valid()) continue;
        p.name = o["name"].toString();
        p.version = o["version"].toString();
        p.checked = o["checked"].toString();
        p.created = o["created"].toString();
        p.status = o["pending"].toBool() ? tr("Interrupted • check health") : o["status"].toString();
        p.localPort = quint16(o["local"].toInt());
        p.history = o["history"].toVariant().toStringList();
        profiles.append(p);
    }
    refresh();
    if (!profiles.isEmpty()) table->selectRow(0);
}

PersonalPage::~PersonalPage() {
    for (auto& p : profiles) if (p.worker) p.worker->cancel();
}

int PersonalPage::selected() const { return table->currentRow(); }
int PersonalPage::find(const QString& id) const {
    for (int i = 0; i < profiles.size(); ++i) if (profiles[i].target.id == id) return i;
    return -1;
}

void PersonalPage::save() {
    QJsonArray data;
    for (const auto& p : profiles) {
        data.append(QJsonObject{{"name", p.name}, {"address", p.target.address}, {"user", p.target.user},
            {"domain", p.target.domain},
            {"port", p.target.port}, {"pin", p.target.fingerprint}, {"id", p.target.id}, {"local", p.localPort},
            {"version", p.version}, {"checked", p.checked}, {"created", p.created}, {"status", p.status},
            {"pending", p.worker && !p.tunnel}, {"history", QJsonArray::fromStringList(p.history)}});
    }
    auto store = registry();
    store.setValue("servers", QJsonDocument(data).toJson(QJsonDocument::Compact));
    store.sync();
    if (store.status() != QSettings::NoError) detail->setText(tr("Could not save profiles. Check local permissions."));
}

void PersonalPage::record(Profile& p, const QString& text) {
    p.history.prepend(now() + "  " + text);
    while (p.history.size() > 40) p.history.removeLast();
    save();
    refresh();
}

void PersonalPage::refresh() {
    QSignalBlocker block(table);
    table->setRowCount(profiles.size());
    for (int i = 0; i < profiles.size(); ++i) {
        const auto& p = profiles.at(i);
        const auto endpoint = p.target.domain.isEmpty() ? p.target.address : p.target.domain;
        QStringList fields{p.name, endpoint, p.worker ? p.worker->progressText() : p.status,
                           p.version, p.checked, p.tunnel && p.worker->progressValue() == 100 ?
                           QStringLiteral("127.0.0.1:%1").arg(p.localPort) : tr("Disconnected")};
        for (int j = 0; j < fields.size(); ++j) {
            if (!table->item(i,j)) table->setItem(i,j,new QTableWidgetItem);
            table->item(i,j)->setText(fields[j]);
        }
    }
    const auto* p = selected() < 0 ? nullptr : &profiles.at(selected());
    bool idle = p && !p->worker;
    check->setEnabled(idle);
    deploy->setEnabled(idle && !p->target.fingerprint.isEmpty());
    use->setEnabled(p && (idle || p->tunnel) && !p->target.fingerprint.isEmpty());
    use->setText(p && p->tunnel ? tr("Disconnect DNS") : tr("Connect DNS"));
    manage->setEnabled(idle || (p && p->tunnel));
    progress->setVisible(p && p->worker && !p->tunnel);
    if (p && p->worker) progress->setValue(p->worker->progressValue());
    detail->setText(p ? tr("%1@%2 • SSH port %3 • Created %4\n%5\n%6")
        .arg(p->target.user, p->target.address).arg(p->target.port).arg(p->created, p->target.fingerprint,
             p->tunnel ? tr("Keep 9ns open. Choose Manage to add this private resolver to DNS Servers.") : p->history.value(0))
        : tr("Create a profile for a Linux server you administer. No changes are made until you confirm deployment."));
}

void PersonalPage::createServer() {
    QDialog dialog(this);
    dialog.setWindowTitle(tr("Create DNS Server"));
    QFormLayout form(&dialog);
    QLineEdit name, address, domain, user("root");
    domain.setPlaceholderText(tr("dns.example.com"));
    domain.setMaxLength(253);
    QSpinBox port;
    port.setRange(1,65535);
    port.setValue(22);
    form.addRow(tr("Server name"), &name);
    form.addRow(tr("IPv4 or IPv6 address"), &address);
    form.addRow(tr("Domain (optional)"), &domain);
    form.addRow(new QLabel(tr("If supplied, the domain must resolve to this IP.")));
    form.addRow(tr("SSH port"), &port);
    form.addRow(tr("SSH username"), &user);
    form.addRow(new QLabel(tr("Requires Linux, systemd and root for installation.")));
    buttons(dialog, form, tr("Verify host"));
    while (dialog.exec()) {
        Profile p;
        p.target = {QHostAddress(address.text().trimmed()).toString(), user.text().trimmed(), {},
                    QUuid::createUuid().toString(QUuid::Id128), port.value()};
        p.target.domain = domain.text().trimmed().toLower();
        if (!p.target.validDomain()) {
            QMessageBox::warning(this, tr("Invalid domain"), tr("Enter a hostname without a protocol, port or path."));
            continue;
        }
        p.name = name.text().trimmed();
        p.created = now();
        p.localPort = quint16(QRandomGenerator::global()->bounded(49152,65536));
        p.status = tr("Unverified");
        if (!p.target.valid() || p.name.isEmpty() || p.name.size() > 64 ||
            std::any_of(profiles.cbegin(), profiles.cend(), [&](const Profile& other) {
                return other.name == p.name || (other.target.address == p.target.address && other.target.port == p.target.port);
            })) {
            QMessageBox::warning(this, dialog.windowTitle(), tr("Enter a unique name and remote IP, port and valid SSH username."));
            continue;
        }
        profiles.append(p);
        save();
        refresh();
        table->selectRow(profiles.size()-1);
        start(Action::Check);
        break;
    }
}

void PersonalPage::forget() {
    const int i = selected();
    if (i < 0 || profiles.at(i).worker) return;
    if (QMessageBox::question(this, tr("Forget profile"),
        tr("Delete the local profile and its ownership ID? Any remote service and saved upstream will remain. This profile cannot be recovered."),
        QMessageBox::Yes | QMessageBox::Cancel, QMessageBox::Cancel) != QMessageBox::Yes) return;
    if (!forgetPassword(profiles.at(i).target)) {
        QMessageBox::warning(this, tr("Forget profile"), tr("Could not remove the saved password."));
        return;
    }
    profiles.removeAt(i);
    save();
    refresh();
}

void PersonalPage::start(Action action, QJsonObject patch) {
    if (selected() < 0) return;
    const auto p = profiles.at(selected());
    if (p.worker) {
        QMessageBox::information(this, tr("Server busy"), tr("Disconnect DNS before changing this server."));
        return;
    }
    Request req{p.target, {}, action, {}, {}, patch, p.localPort};
    if (p.target.fingerprint.isEmpty()) {
        req.action = Action::Fingerprint;
        submit(req);
        return;
    }
    if (action == Action::Deploy) {
        req.binary = QFileDialog::getOpenFileName(this, tr("Select trusted Linux 9ns server executable"));
        if (req.binary.isEmpty()) return;
        QDialog dialog(this);
        dialog.setWindowTitle(tr("Deploy to %1").arg(p.target.address));
        QFormLayout form(&dialog);
        QLineEdit hash;
        hash.setMaxLength(64);
        form.addRow(tr("Trusted SHA-256"), &hash);
        QPushButton runtime(tr("Choose libstdc++.so.6…"));
        QLineEdit runtimeHash;
        runtimeHash.setPlaceholderText(tr("Trusted library SHA-256"));
        runtimeHash.setMaxLength(64);
        form.addRow(tr("Private runtime (optional)"), &runtime);
        form.addRow(&runtimeHash);
        runtimeHash.hide();
        connect(&runtime, &QPushButton::clicked, &dialog, [&] {
            req.runtime = QFileDialog::getOpenFileName(&dialog, tr("Trusted Linux libstdc++ for the server"));
            runtimeHash.clear();
            runtimeHash.setVisible(!req.runtime.isEmpty());
            runtime.setText(req.runtime.isEmpty() ? tr("Choose libstdc++.so.6…") : QFileInfo(req.runtime).fileName());
        });
        form.addRow(new QLabel(tr("Install or replace 9ns-personal and start it at boot.\n"
            "DNS and management stay on remote loopback.\nNew installations use 1.1.1.1 as the upstream.\n"
            "Existing personal configuration is preserved.")));
        buttons(dialog, form, tr("Confirm deployment"));
        if (!dialog.exec()) return;
        req.digest = hash.text().trimmed();
        req.runtimeDigest = runtimeHash.text().trimmed();
        const QRegularExpression sha("^[0-9A-Fa-f]{64}$");
        if (!sha.match(req.digest).hasMatch() || (!req.runtime.isEmpty() && !sha.match(req.runtimeDigest).hasMatch())) {
            QMessageBox::warning(this, tr("Deployment"), tr("A 64-character SHA-256 digest is required."));
            return;
        }
    }
    if (action == Action::Stop || action == Action::Restart || action == Action::Remove) {
        auto message = action == Action::Remove ? tr("Uninstall the service and binary from %1? Configuration and ownership will be retained.")
            : action == Action::Stop ? tr("Stop DNS on %1?") : tr("Restart DNS on %1?");
        if (QMessageBox::question(this, tr("Confirm operation"), message.arg(p.target.address),
            QMessageBox::Yes | QMessageBox::Cancel, QMessageBox::Cancel) != QMessageBox::Yes) return;
    }
    if (hasPassword(req.target) || authenticate(this, req)) submit(req);
}

void PersonalPage::submit(Request req) {
    auto id = req.target.id;
    auto action = req.action;
    const bool readSettings = req.patch.isEmpty();
    const int index = find(id);
    if (index < 0) return;
    auto& p = profiles[index];
    auto* worker = new QFutureWatcher<Result>(this);
    p.worker = worker;
    p.tunnel = action == Action::Tunnel;
    connect(worker, &QFutureWatcher<Result>::progressValueChanged, this, &PersonalPage::refresh);
    connect(worker, &QFutureWatcher<Result>::progressTextChanged, this, &PersonalPage::refresh);
    connect(worker, &QFutureWatcher<Result>::finished, this, [this, worker, id, action, readSettings]{
        worker->deleteLater();
        int i = find(id);
        if (i < 0) return;
        auto& profile = profiles[i];
        profile.worker = nullptr;
        profile.tunnel = false;
        if (worker->isCanceled()) {
            record(profile, tr("Disconnected"));
            return;
        }
        auto result = worker->result();
        if (!result.error.isEmpty()) {
            profile.status = tr("Failed");
            record(profile, result.error);
            return;
        }
        if (action == Action::Fingerprint) {
            table->selectRow(i);
            if (QMessageBox::question(this, tr("Verify SSH host key"),
                tr("Compare this fingerprint with the provider console for %1 before trusting it.\n\n%2")
                    .arg(profile.target.address, result.status), QMessageBox::Yes | QMessageBox::Cancel,
                    QMessageBox::Cancel) == QMessageBox::Yes) {
                profiles[i].target.fingerprint = result.status;
                record(profiles[i], tr("Host key pinned"));
                start(Action::Check);
            } else record(profiles[i], tr("Host key not accepted"));
            return;
        }
        profile.status = result.status;
        if (result.details.contains("version")) {
            profile.version = result.details["version"].toString().left(64);
            profile.checked = now();
        }
        const QString arch = result.details["arch"].toString().left(32);
        record(profile, arch.isEmpty() ? result.status : result.status + " " + arch);
        if (readSettings && action == Action::Settings && !result.details.isEmpty()) {
            table->selectRow(i);
            settings(result.details);
        }
    });
    record(p, tr("Connecting"));
    worker->setFuture(QtConcurrent::run(&run, std::move(req)));
}

void PersonalPage::settings(const QJsonObject& values) {
    QDialog dialog(this);
    dialog.setWindowTitle(tr("DNS settings"));
    QFormLayout form(&dialog);
    QStringList lines;
    for (const auto& value : values["upstream_servers"].toArray()) lines.append(value.toString());
    QPlainTextEdit upstreams(lines.join('\n'));
    upstreams.setPlaceholderText(tr("One address per line"));
    QSpinBox limit, cache;
    limit.setRange(0, 10000000);
    limit.setSpecialValueText(tr("Unlimited"));
    limit.setValue(values["ratelimit"].toInt());
    cache.setRange(0, 2147483647);
    cache.setSpecialValueText(tr("Disabled"));
    cache.setValue(values["cache_size"].toInt());
    QCheckBox dnssec(tr("Validate DNSSEC"));
    dnssec.setChecked(values["dnssec"].toBool());
    form.addRow(tr("Upstream servers"), &upstreams);
    form.addRow(tr("Queries per second"), &limit);
    form.addRow(tr("Cache size (bytes)"), &cache);
    form.addRow(&dnssec);
    buttons(dialog, form, tr("Apply and restart DNS"));
    while (dialog.exec()) {
        auto updated = upstreams.toPlainText().trimmed().split('\n', Qt::SkipEmptyParts);
        for (auto& entry : updated) entry = entry.trimmed();
        if (updated.isEmpty() || updated.contains(QString()) || updated.size() > 64) {
            QMessageBox::warning(this, tr("DNS settings"), tr("Provide 1 to 64 upstream addresses."));
            continue;
        }
        QJsonObject patch;
        if (updated != lines) patch["upstream_servers"] = QJsonArray::fromStringList(updated);
        if (limit.value() != values["ratelimit"].toInt()) patch["ratelimit"] = limit.value();
        if (cache.value() != values["cache_size"].toInt()) patch["cache_size"] = cache.value();
        if (dnssec.isChecked() != values["dnssec"].toBool()) patch["dnssec"] = dnssec.isChecked();
        if (!patch.isEmpty()) start(Action::Settings, patch);
        break;
    }
}

void PersonalPage::toggleTunnel() {
    const int index = selected();
    if (index < 0) return;
    auto& profile = profiles[index];
    if (profile.worker && profile.tunnel) profile.worker->cancel();
    else start(Action::Tunnel);
}

void PersonalPage::editDomain() {
    const int index = selected();
    if (index < 0) return;
    auto target = profiles.at(index).target;
    bool accepted = false;
    target.domain = QInputDialog::getText(this, tr("Server domain"),
        tr("Optional domain resolving to %1. Leave blank to use the IP alone.").arg(target.address),
        QLineEdit::Normal, target.domain, &accepted).trimmed().toLower();
    if (!accepted) return;
    if (!target.validDomain()) {
        QMessageBox::warning(this, tr("Invalid domain"), tr("Enter a hostname without a protocol, port or path."));
        return;
    }
    profiles[index].target.domain = target.domain;
    record(profiles[index], tr("Domain updated. The next connection will verify the address."));
}

void PersonalPage::addConnectedResolver() {
    const int index = selected();
    if (index < 0) return;
    const auto& profile = profiles.at(index);
    if (profile.tunnel && profile.worker && profile.worker->progressValue() == 100) emit addResolver(profile.name, profile.localPort);
    else QMessageBox::information(this, tr("Private DNS"), tr("Connect DNS first. The tunnel requires 9ns to remain open."));
}

void PersonalPage::showHistory() {
    const int index = selected();
    if (index < 0) return;
    QMessageBox box(this);
    box.setTextFormat(Qt::PlainText);
    box.setText(profiles.at(index).history.join('\n'));
    box.exec();
}

void PersonalPage::populateMenu(QMenu& menu, bool includeQuickActions) {
    const int index = selected();
    const Profile* p = index < 0 ? nullptr : &profiles.at(index);
    const bool idle = p && !p->worker;
    const bool connected = p && p->tunnel;
    const bool canManage = idle || connected;
    const bool pinned = p && !p->target.fingerprint.isEmpty();

    if (includeQuickActions) {
        QAction* testAction = menu.addAction(tr("Test SSH"), this, [this]{ start(Action::Check); });
        testAction->setEnabled(idle);
        QAction* deployAction = menu.addAction(tr("Deploy…"), this, [this]{ start(Action::Deploy); });
        deployAction->setEnabled(idle && pinned);
        QAction* connectAction = menu.addAction(connected ? tr("Disconnect DNS") : tr("Connect DNS"),
                                                 this, &PersonalPage::toggleTunnel);
        connectAction->setEnabled(p && (idle || connected) && pinned);
        menu.addSeparator();
    }

#ifdef Q_OS_LINUX
    QAction* forgetSecret = menu.addAction(tr("Forget saved password…"), this, [this] {
        const int i = selected();
        if (i < 0) return;
        auto& profile = profiles[i];
        if (QMessageBox::question(this, tr("Forget password"), tr("Remove the saved SSH password from this computer?"),
                QMessageBox::Yes | QMessageBox::Cancel, QMessageBox::Cancel) == QMessageBox::Yes)
            record(profile, forgetPassword(profile.target) ? tr("Saved password removed") : tr("Cannot remove saved password"));
    });
    forgetSecret->setEnabled(canManage);
    connect(&menu, &QMenu::aboutToShow, this, [this, forgetSecret] {
        const int i = selected();
        forgetSecret->setVisible(i >= 0 && hasPassword(profiles.at(i).target));
    });
#endif

    const auto addProfileAction = [&](const QString& text, auto handler) {
        QAction* action = menu.addAction(text, this, handler);
        action->setEnabled(canManage);
        return action;
    };
    addProfileAction(tr("Edit domain…"), &PersonalPage::editDomain);
    addProfileAction(tr("Check health"), [this]{ start(Action::Health); });
    addProfileAction(tr("DNS settings…"), [this]{ start(Action::Settings); });
    addProfileAction(tr("Add connected resolver to DNS Servers"), &PersonalPage::addConnectedResolver);
    menu.addSeparator();
    addProfileAction(tr("Start service"), [this]{ start(Action::Start); });
    addProfileAction(tr("Restart service…"), [this]{ start(Action::Restart); });
    addProfileAction(tr("Stop service…"), [this]{ start(Action::Stop); });
    addProfileAction(tr("History"), &PersonalPage::showHistory);
    menu.addSeparator();
    addProfileAction(tr("Uninstall service…"), [this]{ start(Action::Remove); });
    addProfileAction(tr("Forget profile…"), &PersonalPage::forget);
    if (includeQuickActions) {
        menu.addSeparator();
        menu.addAction(tr("Create DNS Server…"), this, &PersonalPage::createServer);
    }
}
}
