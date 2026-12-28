#include "ui/personal/Remote.h"
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QFile>
#include <QJsonDocument>
#include <QNetworkDatagram>
#include <QRegularExpression>
#include <QThread>
#include <QTcpServer>
#include <QTcpSocket>
#include <QElapsedTimer>
#include <QDeadlineTimer>
#include <memory>
#include <utility>
#include <QList>
#include <QUdpSocket>

namespace personal {
bool Target::validDomain() const {
    if (domain.isEmpty()) return true;
    static const QRegularExpression hostname(
        R"(^([a-z0-9](?:[a-z0-9-]{0,61}[a-z0-9])?\.)+[a-z](?:[a-z0-9-]{0,61}[a-z0-9])?\z)",
        QRegularExpression::CaseInsensitiveOption);
    return domain.size() <= 253 && hostname.match(domain).hasMatch();
}

bool Target::valid() const {
    QHostAddress ip(address);
    return validDomain() && port > 0 && port <= 65535 && !ip.isNull() && !ip.isMulticast() &&
           !ip.isLoopback() && !ip.isLinkLocal() && ip.scopeId().isEmpty() &&
           ip != QHostAddress::AnyIPv4 && ip != QHostAddress::AnyIPv6 &&
           ip != QHostAddress::Broadcast &&
           QRegularExpression("^[a-zA-Z_][a-zA-Z0-9_-]{0,63}\\z").match(user).hasMatch() &&
           QRegularExpression("^[0-9a-f]{32}\\z").match(id).hasMatch();
}

namespace {
const QByteArray unit = R"([Unit]
Description=9ns personal resolver
After=network.target

[Service]
Environment=LD_LIBRARY_PATH=/opt/9ns-personal
DynamicUser=yes
StateDirectory=9ns-personal
StateDirectoryMode=0700
WorkingDirectory=/var/lib/9ns-personal
ExecStartPre=-/usr/bin/cp -n /opt/9ns-personal/default.yaml config.yaml
ExecStartPre=/opt/9ns-personal/9ns --config=/var/lib/9ns-personal/config.yaml --check-config
ExecStart=/opt/9ns-personal/9ns --config=/var/lib/9ns-personal/config.yaml --work-dir=/var/lib/9ns-personal
Restart=on-failure
UMask=0077
ProtectSystem=strict
ProtectHome=yes
PrivateTmp=yes
PrivateDevices=yes
NoNewPrivileges=yes
CapabilityBoundingSet=
RestrictAddressFamilies=AF_INET AF_INET6 AF_UNIX AF_NETLINK

[Install]
WantedBy=multi-user.target
)";
const QByteArray config = R"(schema_version: 35
dns:
  addresses:
    - 127.0.0.1:15353
  upstream_dns:
    - udp://1.1.1.1
log:
  verbose: false
)";
QByteArray digest(const QByteArray& bytes) {
    return QCryptographicHash::hash(bytes, QCryptographicHash::Sha256).toHex();
}

QByteArray control(Remote& ssh, const QByteArray& operation, const QByteArray& body = {}) {
    return ssh.execute("/opt/9ns-personal/9ns --config=/var/lib/9ns-personal/config.yaml personal " + operation, body);
}

QJsonObject api(Remote& ssh, const QByteArray& path, const QJsonObject& patch = {}) {
    QByteArray operation;
    QByteArray body;
    if (path == "/health-check") operation = "health";
    else if (path == "/api/v2/system/info") operation = "info";
    else if (path == "/api/v2/settings/all") operation = "settings get";
    else if (path == "/api/v2/settings/dns") {
        operation = "settings patch-dns";
        body = QJsonDocument(patch).toJson(QJsonDocument::Compact);
    } else {
        throw QCoreApplication::translate("personal::Remote", "Management API rejected the request.");
    }
    auto doc = QJsonDocument::fromJson(control(ssh, operation, body));
    if (!doc.isObject()) throw QCoreApplication::translate("personal::Remote", "Unexpected management reply.");
    const auto object = doc.object();
    if (path == "/health-check") {
        if (!object["ok"].toBool()) throw QCoreApplication::translate("personal::Remote", "Management API rejected the request.");
        return {};
    }
    if (object.contains("msg")) throw QCoreApplication::translate("personal::Remote", "Management API rejected the request.");
    return object;
}

QByteArray exchange(Remote& ssh, const QByteArray& packet) {
    QByteArray frame(2, 0);
    frame[0] = char(packet.size() >> 8);
    frame[1] = char(packet.size());
    auto reply = ssh.forward(15353, frame + packet);
    if (reply.size() < 14 || reply.size() != 2 + 256 * uchar(reply[0]) + uchar(reply[1]) ||
        reply.mid(2,2) != packet.left(2) || !(reply[4] & 128))
        throw QCoreApplication::translate("personal::Remote", "Invalid DNS response.");
    return reply.mid(2);
}

Result verify(Remote& ssh) {
    api(ssh, "/health-check");
    auto info = api(ssh, "/api/v2/system/info");
    auto answer = exchange(ssh, QByteArray::fromHex("923401000001000000000000076578616d706c6503636f6d0000010001"));
    if ((answer[3] & 15) || (!answer[6] && !answer[7]) || !info["version"].isString())
        throw QCoreApplication::translate("personal::Remote", "DNS verification failed. Check upstream connectivity.");
    return {QCoreApplication::translate("personal::Remote", "Running"), {}, info};
}

Result tunnel(Remote& ssh, Job& job, quint16 port) {
    QUdpSocket socket;
    QTcpServer tcp;
    if (port < 1024 || !socket.bind(QHostAddress::LocalHost, port, QUdpSocket::DontShareAddress)
        || !tcp.listen(QHostAddress::LocalHost, port))
        throw QCoreApplication::translate("personal::Remote", "Local DNS port already in use.");
    verify(ssh);
    job.setProgressValueAndText(100, QCoreApplication::translate("personal::Remote", "Connected"));
    QElapsedTimer heartbeat;
    heartbeat.start();
    while (!job.isCanceled()) {
        if (heartbeat.elapsed() >= 30000) {
            api(ssh, "/health-check");
            heartbeat.restart();
        }
        // The plain resolver retries truncated UDP answers over TCP.
        if (tcp.hasPendingConnections() || tcp.waitForNewConnection(0)) {
            std::unique_ptr<QTcpSocket> client(tcp.nextPendingConnection());
            if (!client) continue;
            client->setReadBufferSize(4098);
            QByteArray frame;
            QDeadlineTimer deadline(1000);
            int length = 2;
            while (frame.size() < length && !deadline.hasExpired()) {
                if (!client->bytesAvailable() && !client->waitForReadyRead(int(deadline.remainingTime()))) break;
                frame += client->read(length - frame.size());
                if (frame.size() == 2) {
                    length = 2 + 256 * uchar(frame[0]) + uchar(frame[1]);
                    if (length < 14 || length > 4098) break;
                }
            }
            if (frame.size() < 14 || frame.size() != length || (frame[4] & 128)) continue;
            auto answer = exchange(ssh, frame.mid(2));
            QByteArray response(2, 0);
            response[0] = char(answer.size() >> 8);
            response[1] = char(answer.size());
            client->write(response + answer);
            client->waitForBytesWritten(1000);
        }
        if (!socket.hasPendingDatagrams() && !socket.waitForReadyRead(50)) continue;
        auto datagram = socket.receiveDatagram();
        auto query = datagram.data();
        if (query.size() < 12 || query.size() > 4096 || (query[2] & 128)) continue;
        auto answer = exchange(ssh, query);
        if (answer.size() > 4096) {
            answer.truncate(12);
            answer[2] = char(answer[2] | 2);
            answer.replace(4, 8, QByteArray(8, 0));
        }
        socket.writeDatagram(datagram.makeReply(answer));
    }
    return {};
}

void upload(Remote& ssh, const QByteArray& name, const QByteArray& bytes, Job* progress = nullptr) {
    // Only fixed installation paths are passed here.
    QByteArray path = "/opt/9ns-personal/" + name;
    if (progress) {
        // Resume only after verifying the entire remote prefix against the trusted artifact.
        const auto partial = path + ".pending";
        auto offset = ssh.execute("stat -c %s " + partial + " 2>/dev/null || printf 0").toLongLong();
        if (offset <= 0 || offset > bytes.size() ||
            ssh.execute("sha256sum " + partial).left(64) != digest(bytes.left(offset))) offset = 0;
        while (offset < bytes.size()) {
            if (progress->isCanceled()) throw QCoreApplication::translate("personal::Remote", "Upload interrupted. Deploy again to resume.");
            auto chunk = bytes.mid(offset, 128 * 1024);
            ssh.execute("dd status=none of=" + partial +
                        (offset ? " oflag=append conv=notrunc" : ""), chunk);
            offset += chunk.size();
            progress->setProgressValueAndText(20 + int(50 * offset / bytes.size()), QCoreApplication::translate("personal::Remote", "Uploading resolver"));
        }
    } else {
        ssh.execute("dd status=none of=" + path + ".pending", bytes);
    }
    if (ssh.execute("sha256sum " + path + ".pending").left(64) != digest(bytes))
        throw QCoreApplication::translate("personal::Remote", "Upload checksum mismatch. Retry deployment.");
    ssh.execute((progress ? "chmod 755 " : "chmod 644 ") + path + ".pending");
}
}

Result operate(Remote& ssh, const Request& req, Job& job) {
    auto action = req.action;
    if (action == Action::Tunnel) return tunnel(ssh, job, req.localPort);
    job.setProgressValueAndText(10, QCoreApplication::translate("personal::Remote", "Checking compatibility"));
    if (ssh.execute("id -u") != "0") throw QCoreApplication::translate("personal::Remote", "Provisioning and management require a root SSH session.");
    ssh.lock();
    auto arch = ssh.execute("uname -m");
    if (arch != "x86_64" && arch != "aarch64") throw QCoreApplication::translate("personal::Remote", "Unsupported CPU architecture.");
    ssh.execute("test -d /run/systemd/system");
    auto state = ssh.execute("systemctl show --property=LoadState --value 9ns-personal.service");
    auto existing = ssh.execute("find /opt -maxdepth 1 -name 9ns-personal -print");
    bool fresh = existing.isEmpty();
    if (fresh) {
        if ((action != Action::Check && action != Action::Deploy) || state != "not-found" ||
            !ssh.execute("find /var/lib -maxdepth 1 -name 9ns-personal -print").isEmpty())
            throw QCoreApplication::translate("personal::Remote", "Unrecognized installation. No changes made.");
    } else {
        ssh.execute("test ! -L /opt/9ns-personal");
        if (ssh.execute("cat /opt/9ns-personal/owner") != req.target.id.toLatin1())
            throw QCoreApplication::translate("personal::Remote", "Another profile owns this installation.");
        if (state != "not-found") {
            auto path = ssh.execute("systemctl show -p FragmentPath --value 9ns-personal.service");
            if (path == "/etc/systemd/system/9ns-personal.service")
                path = ssh.execute("readlink -f /etc/systemd/system/9ns-personal.service");
            if (path != "/opt/9ns-personal/9ns-personal.service")
                throw QCoreApplication::translate("personal::Remote", "Service name conflict.");
        }
    }
    bool active = ssh.execute("systemctl show -p ActiveState --value 9ns-personal.service") == "active";
    if (action == Action::Health)
        return active ? verify(ssh) : Result{QCoreApplication::translate("personal::Remote", "Inactive"), {}, {}};
    if (action == Action::Settings) {
        if (!req.patch.isEmpty()) {
            for (auto key : req.patch.keys())
                if (key != "ratelimit" && key != "cache_size" && key != "dnssec" && key != "upstream_servers")
                    throw QCoreApplication::translate("personal::Remote", "Unsupported DNS setting.");
            api(ssh, "/api/v2/settings/dns", req.patch);
        }
        return {QCoreApplication::translate("personal::Remote", "Settings"), {}, api(ssh, "/api/v2/settings/all")["dns"].toObject()};
    }
    if (action == Action::Remove) {
        if (state != "not-found") ssh.execute("systemctl disable --now 9ns-personal.service");
        ssh.execute("rm -f /opt/9ns-personal/9ns /opt/9ns-personal/9ns.previous /opt/9ns-personal/9ns-personal.service "
                    "/opt/9ns-personal/libstdc++.so.6 /opt/9ns-personal/libstdc++.so.6.previous "
                    "/opt/9ns-personal/libstdc++.so.6.pending /opt/9ns-personal/9ns.pending");
        ssh.execute("systemctl daemon-reload");
        return {QCoreApplication::translate("personal::Remote", "Uninstalled"), {}, {}};
    }
    if (action == Action::Stop) {
        ssh.execute("systemctl stop 9ns-personal.service");
        return {QCoreApplication::translate("personal::Remote", "Stopped"), {}, {}};
    }
    if (action == Action::Start || action == Action::Restart) {
        ssh.execute(action == Action::Start ? "systemctl start 9ns-personal.service" :
                                             "systemctl restart 9ns-personal.service");
        QThread::msleep(800);
        return verify(ssh);
    }
    if (!active && !ssh.execute("ss -H -lntu '( sport = :15353 )'").isEmpty())
        throw QCoreApplication::translate("personal::Remote", "Port 15353 is already in use.");
    if (action == Action::Check) return {fresh ? QCoreApplication::translate("personal::Remote", "Ready") : QCoreApplication::translate("personal::Remote", "Managed"), {},
                                        {{"arch", QString::fromLatin1(arch)}}};
    if (action != Action::Deploy) throw QCoreApplication::translate("personal::Remote", "Invalid operation.");
    QFile file(req.binary);
    if (!file.open(QIODevice::ReadOnly) || file.size() < 64 || file.size() > 128*1024*1024)
        throw QCoreApplication::translate("personal::Remote", "Select a Linux 9ns binary under 128 MiB.");
    auto bytes = file.readAll();
    if (digest(bytes) != req.digest.toLower().toLatin1() || !bytes.startsWith(QByteArray::fromHex("7f454c460201")) ||
        uchar(bytes[18]) != (arch == "x86_64" ? 62 : 183) || bytes[19] != 0)
        throw QCoreApplication::translate("personal::Remote", "Check the binary architecture and trusted SHA-256 digest.");
    QByteArray runtime;
    if (!req.runtime.isEmpty()) {
        QFile library(req.runtime);
        if (!library.open(QIODevice::ReadOnly) || library.size() > 64*1024*1024)
            throw QCoreApplication::translate("personal::Remote", "Cannot read runtime library or it exceeds 64 MiB.");
        runtime = library.readAll();
        if (runtime.size() < 64 || !runtime.startsWith(QByteArray::fromHex("7f454c460201")) ||
            runtime.mid(16,2) != QByteArray::fromHex("0300") || runtime.mid(18,2) != bytes.mid(18,2) ||
            digest(runtime) != req.runtimeDigest.toLower().toLatin1())
            throw QCoreApplication::translate("personal::Remote", "Check the C++ library architecture and SHA-256 digest.");
    }
    if (ssh.execute("df -B1 --output=avail /opt").split('\n').last().trimmed().toLongLong() < 2*(bytes.size()+runtime.size())+335544432)
        throw QCoreApplication::translate("personal::Remote", "Insufficient free space in /opt.");
    const bool enabled = !fresh &&
        ssh.execute("systemctl show -p UnitFileState --value 9ns-personal.service") == "enabled";
    struct Artifact { QByteArray path; bool existed; };
    QList<Artifact> staged;
    qsizetype promoted = 0;
    bool activating = false;
    if (fresh) ssh.execute("mkdir -m 755 /opt/9ns-personal");
    try {
        const auto stage = [&](const QByteArray& name, const QByteArray& data, Job* progress = nullptr) {
            const auto path = "/opt/9ns-personal/" + name;
            const bool exists = !fresh && !ssh.execute("find /opt/9ns-personal -maxdepth 1 -type f -name " + name).isEmpty();
            if (progress && exists && ssh.execute("sha256sum " + path).left(64) == digest(data)) return;
            upload(ssh, name, data, progress);
            staged.append(Artifact{path, exists});
        };
        if (fresh) stage("owner", req.target.id.toLatin1());
        stage("default.yaml", config);
        stage("9ns-personal.service", unit);
        if (!runtime.isEmpty()) stage("libstdc++.so.6", runtime, &job);
        stage("9ns", bytes, &job);
        for (const auto& file : std::as_const(staged)) {
            if (file.existed) ssh.execute("cp -pT " + file.path + " " + file.path + ".previous");
        }
        for (const auto& file : std::as_const(staged)) {
            ssh.execute("mv -fT " + file.path + ".pending " + file.path);
            ++promoted;
        }
        activating = true;
        ssh.execute("systemctl daemon-reload");
        job.setProgressValueAndText(78, QCoreApplication::translate("personal::Remote", "Starting service"));
        ssh.execute("systemctl enable /opt/9ns-personal/9ns-personal.service");
        ssh.execute("systemctl restart 9ns-personal.service");
        job.setProgressValueAndText(90, QCoreApplication::translate("personal::Remote", "Verifying DNS and management"));
        for (int attempt = 0; attempt < 5; ++attempt) {
            QThread::msleep(600);
            try { return verify(ssh); } catch (const QString&) { if (attempt == 4) throw; }
        }
    } catch (const QString&) {
        // Try each recovery step even if systemd has not loaded the new unit yet.
        ssh.beginRollback();
        QString rollbackError;
        const auto recover = [&](const QByteArray& command) {
            try { ssh.execute(command); }
            catch (const QString& error) { rollbackError = error; }
        };
        if (activating) recover(enabled ? "systemctl stop 9ns-personal.service" :
                                          "systemctl disable --now 9ns-personal.service");
        if (fresh && !activating) {
            recover("rm -rf /opt/9ns-personal");
        } else {
            while (promoted > (fresh ? 1 : 0)) {
                const auto& file = staged.at(--promoted);
                if (file.existed) recover("mv -fT " + file.path + ".previous " + file.path);
                else recover("rm -f " + file.path);
            }
        }
        if (activating) {
            recover("systemctl daemon-reload");
            if (active) recover("systemctl start 9ns-personal.service");
        }
        if (!rollbackError.isEmpty()) throw rollbackError;
        if (!activating) throw;
        throw QCoreApplication::translate("personal::Remote", "Verification failed. Previous binary restored if present. Check runtime dependencies and DNS.");
    }
    throw QCoreApplication::translate("personal::Remote", "Deployment failed.");
}
}
