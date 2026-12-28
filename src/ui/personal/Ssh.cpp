#include "ui/personal/Remote.h"
#include <QCoreApplication>
#include <libssh/libssh.h>
#include <QDeadlineTimer>
#include <QHostInfo>
#include <QCryptographicHash>
#include <QStandardPaths>
#include <QDir>
#include <QSaveFile>
#include <QProcess>
#include <memory>

namespace personal {
namespace {
QString credentialName(const Target& t) {
    const auto identity = t.user + "@" + t.address + ":" + QString::number(t.port) + "|" + t.fingerprint;
    return "9ns-" + QString::fromLatin1(QCryptographicHash::hash(identity.toUtf8(), QCryptographicHash::Sha256).toHex());
}
QString credentialPath(const Target& t) {
    return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation)
        + "/9ns/credentials/" + credentialName(t) + ".cred";
}
#ifdef Q_OS_LINUX
QByteArray transform(const Target& t, const QByteArray& input, bool encrypt) {
    QProcess process;
    process.start("/usr/bin/systemd-creds", {"--user", "--name=" + credentialName(t),
                  encrypt ? "encrypt" : "decrypt", "-", "-"});
    if (!process.waitForStarted(3000) || process.write(input) != input.size()) return {};
    process.closeWriteChannel();
    if (!process.waitForFinished(8000) || process.exitStatus() != QProcess::NormalExit ||
        process.exitCode() != 0) return {};
    return process.readAllStandardOutput();
}
void loadPassword(const Target& target, Login& login) {
    QFile file(credentialPath(target));
    if (file.open(QIODevice::ReadOnly) && file.size() < 65536)
        login.password = transform(target, file.readAll(), false);
    if (login.password.isEmpty())
        throw QCoreApplication::translate("personal::Ssh", "Cannot unlock the saved password. Use Manage to forget it and sign in again.");
}
void storePassword(const Target& target, const QByteArray& password) {
    const auto ciphertext = transform(target, password, true);
    QSaveFile file(credentialPath(target));
    if (ciphertext.isEmpty() || !QDir().mkpath(QFileInfo(file.fileName()).absolutePath()) ||
        !file.open(QIODevice::WriteOnly) || !file.setPermissions(QFile::ReadOwner | QFile::WriteOwner) ||
        file.write(ciphertext) != ciphertext.size() || !file.commit())
        throw QCoreApplication::translate("personal::Ssh", "Cannot save the password. Retry without remembering it.");
}
#endif
using Channel = std::unique_ptr<ssh_channel_struct, decltype(&ssh_channel_free)>;
void check(bool ok) {
    if (!ok) throw QCoreApplication::translate("personal::Ssh", "SSH channel failed. Check permissions and connection.");
}

class Connection final : public Remote {
    std::unique_ptr<ssh_session_struct, decltype(&ssh_free)> session{ssh_new(), ssh_free};
    Channel guard{nullptr, ssh_channel_free};
    Job& job;
    bool recovering = false;

    Channel channel() {
        Channel ch(ssh_channel_new(session.get()), ssh_channel_free);
        check(bool(ch));
        return ch;
    }
    Channel command(const QByteArray& text) {
        auto ch = channel();
        check(ssh_channel_open_session(ch.get()) == SSH_OK);
        check(ssh_channel_request_exec(ch.get(), text.constData()) == SSH_OK);
        return ch;
    }
    void send(ssh_channel ch, const QByteArray& input) {
        QDeadlineTimer deadline(180000);
        for (qsizetype sent = 0; sent < input.size();) {
            check(!deadline.hasExpired() && !job.isCanceled());
            int n = ssh_channel_write(ch, input.constData() + sent, qMin<qsizetype>(32768, input.size()-sent));
            check(n > 0);
            sent += n;
        }
    }
    QByteArray read(ssh_channel ch, bool dns = false, bool upload = false, bool cancellable = true) {
        QByteArray output;
        QDeadlineTimer deadline(dns ? 5000 : (upload ? 120000 : 45000));
        while (!ssh_channel_is_eof(ch) || ssh_channel_poll(ch, 0) > 0) {
            check(!deadline.hasExpired() && (!cancellable || !job.isCanceled()));
            char buf[8192];
            if (ssh_channel_poll(ch, 1) > 0)
                check(ssh_channel_read_nonblocking(ch, buf, sizeof(buf), 1) >= 0);
            int n = ssh_channel_read_timeout(ch, buf, sizeof(buf), 0, 500);
            check(n >= 0 || n == SSH_AGAIN);
            if (n > 0) output.append(buf, n);
            check(output.size() <= 262144);
            if (dns && output.size() >= 2 && output.size() >= 2 + int(uchar(output[0]))*256 + uchar(output[1])) break;
        }
        return output;
    }
public:
    explicit Connection(Job& promise) : job(promise) {}
    QString connectHost(const Target& target) {
        auto s = session.get();
        unsigned port = unsigned(target.port);
        long timeout = 10;
        int config = 0;
        check(s && ssh_options_set(s, SSH_OPTIONS_PROCESS_CONFIG, &config) == SSH_OK &&
              ssh_options_set(s, SSH_OPTIONS_HOST, target.address.toUtf8().constData()) == SSH_OK &&
              ssh_options_set(s, SSH_OPTIONS_USER, target.user.toUtf8().constData()) == SSH_OK &&
              ssh_options_set(s, SSH_OPTIONS_PORT, &port) == SSH_OK &&
              ssh_options_set(s, SSH_OPTIONS_TIMEOUT, &timeout) == SSH_OK);
        if (ssh_connect(s) != SSH_OK) throw QCoreApplication::translate("personal::Ssh", "Cannot connect. Check SSH address and port.");
        timeout = 45;
        check(ssh_options_set(s, SSH_OPTIONS_TIMEOUT, &timeout) == SSH_OK);
        ssh_key key = nullptr;
        check(ssh_get_server_publickey(s, &key) == SSH_OK);
        unsigned char* hash = nullptr;
        size_t size = 0;
        int rc = ssh_get_publickey_hash(key, SSH_PUBLICKEY_HASH_SHA256, &hash, &size);
        ssh_key_free(key);
        check(rc == SSH_OK);
        auto fingerprint = QStringLiteral("SHA256:") + QString::fromLatin1(
            QByteArray(reinterpret_cast<const char*>(hash), size).toBase64(QByteArray::OmitTrailingEquals));
        ssh_clean_pubkey_hash(&hash);
        return fingerprint;
    }
    void authenticate(const Login& login) {
        int rc;
        if (login.agent) {
            rc = ssh_userauth_agent(session.get(), nullptr);
        } else if (login.key.isEmpty()) {
            if (login.password.isEmpty()) throw QCoreApplication::translate("personal::Ssh", "Enter your SSH password.");
            rc = ssh_userauth_password(session.get(), nullptr, login.password.constData());
        } else {
            ssh_key key = nullptr;
            if (ssh_pki_import_privkey_base64(login.key.constData(), login.password.constData(),
                                               nullptr, nullptr, &key) != SSH_OK)
                throw QCoreApplication::translate("personal::Ssh", "Check your private key and passphrase.");
            rc = ssh_userauth_publickey(session.get(), nullptr, key);
            ssh_key_free(key);
        }
        if (rc != SSH_AUTH_SUCCESS) throw QCoreApplication::translate("personal::Ssh", "SSH authentication failed. Check your credentials.");
    }
    void beginRollback() override { recovering = true; }
    QByteArray execute(const QByteArray& text, const QByteArray& input) override {
        check(recovering || !job.isCanceled());
        if (guard) check(!ssh_channel_is_eof(guard.get()));
        auto ch = command(text + " 2>/dev/null");
        send(ch.get(), input);
        check(ssh_channel_send_eof(ch.get()) == SSH_OK);
        auto output = read(ch.get(), false, !input.isEmpty(), !input.isEmpty());
        ssh_channel_close(ch.get());
#if LIBSSH_VERSION_INT >= SSH_VERSION_INT(0, 11, 0)
        uint32_t status = 1;
        check(ssh_channel_get_exit_state(ch.get(), &status, nullptr, nullptr) == SSH_OK && status == 0);
#else
        check(ssh_channel_get_exit_status(ch.get()) == 0);
#endif
        return output.trimmed();
    }
    void lock() override {
        auto candidate = command("flock -w 10 /run/9ns-personal.lock timeout 900 cat");
        send(candidate.get(), "lock\n");
        char buf[5];
        if (ssh_channel_read_timeout(candidate.get(), buf, 5, 0, 20000) != 5 ||
            QByteArray(buf, 5) != "lock\n")
            throw QCoreApplication::translate("personal::Ssh", "Server busy or flock unavailable. Retry later.");
        guard = std::move(candidate);
    }
    QByteArray forward(int port, const QByteArray& bytes) override {
        auto ch = channel();
        check(ssh_channel_open_forward(ch.get(), "127.0.0.1", port, "127.0.0.1", 0) == SSH_OK);
        send(ch.get(), bytes);
        return read(ch.get(), port == 15353);
    }
};
}

bool hasPassword(const Target& target) {
#ifdef Q_OS_LINUX
    return !target.fingerprint.isEmpty() && QFileInfo::exists(credentialPath(target));
#else
    Q_UNUSED(target);
    return false;
#endif
}
bool forgetPassword(const Target& target) {
    return !hasPassword(target) || QFile::remove(credentialPath(target));
}
void run(Job& job, Request request) {
    job.setProgressRange(0, 100);
    Result result;
    try {
        if (!request.target.valid()) throw QCoreApplication::translate("personal::Ssh", "Invalid SSH endpoint or profile.");
        if (!request.target.domain.isEmpty()) {
            job.setProgressValueAndText(1, QCoreApplication::translate("personal::Ssh", "Checking domain"));
            const auto lookup = QHostInfo::fromName(request.target.domain + ".");
            if (!lookup.addresses().contains(QHostAddress(request.target.address)))
                throw QCoreApplication::translate("personal::Ssh", "The domain does not resolve to the saved IP. Check DNS or edit the domain.");
        }
        job.setProgressValueAndText(2, QCoreApplication::translate("personal::Ssh", "Connecting"));
        Connection ssh(job);
        QString fingerprint = ssh.connectHost(request.target);
        if (request.action == Action::Fingerprint) {
            result.status = fingerprint;
        } else {
            if (fingerprint != request.target.fingerprint)
                throw QCoreApplication::translate("personal::Ssh", "SSH host key changed. Verify the server identity before reconnecting.");
            job.setProgressValueAndText(6, QCoreApplication::translate("personal::Ssh", "Authenticating"));
#ifdef Q_OS_LINUX
            if (!request.login.agent && request.login.password.isEmpty() && request.login.key.isEmpty()
                && hasPassword(request.target)) loadPassword(request.target, request.login);
#endif
            ssh.authenticate(request.login);
#ifdef Q_OS_LINUX
            if (request.login.remember && request.login.key.isEmpty() && !request.login.password.isEmpty())
                storePassword(request.target, request.login.password);
#endif
            request.login = {};
            result = operate(ssh, request, job);
        }
    } catch (const QString& error) {
        result.error = error;
    }
    job.addResult(result);
}
}
