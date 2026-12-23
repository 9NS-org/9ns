#include "ui/dialogs/PublicResolversDialog.h"

#include <algorithm>
#include <cstdint>
#include <functional>
#include <string>
#include <stdexcept>
#include <utility>
#include <vector>

#include <QCheckBox>
#include <QClipboard>
#include <QColor>
#include <QComboBox>
#include <QByteArray>
#include <QFont>
#include <QFormLayout>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QIcon>
#include <QInputDialog>
#include <QItemSelectionModel>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QMetaObject>
#include <QProgressBar>
#include <QPushButton>
#include <QRunnable>
#include <QSignalBlocker>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QTextDocument>
#include <QVBoxLayout>

#include "ui/widgets/Donate.h"
#include "ui/theme/Theme.h"
#include "ui/widgets/LatencyTable.h"
#include "web/PublicResolverCatalog.h"
#include "web/PublicResolverImport.h"
#include "ui/models/ResolverJobs.h"

namespace {

QString qstr(const std::string& s) {
    return QString::fromStdString(s);
}

}

PublicResolversDialog::PublicResolversDialog(Config& config, Services services, QWidget* parent)
    : QDialog(parent), config_(config), services_(std::move(services)) {
    if (!services_.load || !services_.probe) throw std::invalid_argument("PublicResolversDialog requires a loader and probe");
    if (!services_.notice) services_.notice = [this](const QString& title, const QString& message, bool warning) {
        QMessageBox box(warning ? QMessageBox::Warning : QMessageBox::Information,
                        title, message, QMessageBox::Ok, this);
        box.setTextFormat(Qt::PlainText);
        box.exec();
    };
    if (!services_.poolName) services_.poolName = [this](QString& name) {
        bool ok = false;
        name = QInputDialog::getText(this, tr("Create DNS Server Pool"), tr("Enter a name for the new pool:"),
                                     QLineEdit::Normal, QStringLiteral("Fast-Public-Pool"), &ok);
        return ok;
    };
    connect(&catalog_, &PublicResolverCatalog::loaded, this, &PublicResolversDialog::onLoadFinished);
    jobs_ = new ResolverJobs(services_.probe, this);
    jobs_->setConcurrentChecks(config_.concurrentServerChecks);
    connect(jobs_, &ResolverJobs::pingFinished, this, &PublicResolversDialog::onPingFinished);
    buildUi();
    loadData(false);
}

PublicResolversDialog::~PublicResolversDialog() = default;

void PublicResolversDialog::done(int result) {
    catalog_.invalidate();
    ++pingGeneration_;
    jobs_->cancelAll();
    unsetCursor();
    refreshBtn_->setEnabled(true);
    if (progressBar_) {
        progressBar_->setVisible(false);
        progressBar_->setRange(0, 0);
        progressBar_->setValue(0);
    }
    QDialog::done(result);
}

void PublicResolversDialog::loadData(bool forceRefresh) {
    statusLabel_->setText(tr("Downloading & parsing resolvers from GitHub..."));
    refreshBtn_->setEnabled(false);
    setCursor(Qt::WaitCursor);
    progressBar_->setRange(0, 0);
    progressBar_->setValue(0);
    progressBar_->setVisible(true);
    catalog_.load(forceRefresh, services_.load);
}

void PublicResolversDialog::onLoadFinished(bool empty, const std::string& error) {
    unsetCursor();
    refreshBtn_->setEnabled(true);
    if (progressBar_) {
        progressBar_->setVisible(false);
        progressBar_->setRange(0, 0);
        progressBar_->setValue(0);
    }
    if (empty) {
        services_.notice(tr("Download Error"), tr("Failed to load public resolvers:\n%1").arg(qstr(error)), true);
        statusLabel_->setText(tr("Error loading public resolvers"));
        return;
    }
    ++pingGeneration_;
    jobs_->cancelAll();
    progressTotal_ = 0;
    progressDone_ = 0;
    table_->clearSelection();
    onFilterChanged();
}

void PublicResolversDialog::onRefreshFromWeb() {
    loadData(true);
}

void PublicResolversDialog::onImportFromFile() {
    const QString path = QFileDialog::getOpenFileName(
        this, tr("Public Resolvers & Relays Browser"), QString(),
        tr("Resolver lists (*.md *.markdown *.csv *.txt);;All files (*)"));
    if (path.isEmpty()) return;

    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        services_.notice(tr("Public Resolvers & Relays Browser"), file.errorString(), true);
        return;
    }
    std::string content;
    std::string error;
    resolvers::ListErrorCode errorCode = resolvers::ListErrorCode::None;
    const auto localizedError = [this](
        resolvers::ListErrorCode code, const std::string& detail) {
        switch (code) {
        case resolvers::ListErrorCode::SizeLimitExceeded:
            return tr("The selected file exceeds the 8 MiB size limit.");
        case resolvers::ListErrorCode::EmptyInput:
            return tr("The selected file is empty.");
        case resolvers::ListErrorCode::ReadFailed: {
            const QString summary = tr("The selected file could not be read.");
            const QString rawDetail = qstr(detail);
            if (rawDetail.isEmpty()) return summary;
            return summary + QStringLiteral("\n") + rawDetail;
        }
        case resolvers::ListErrorCode::ReadMadeNoProgress:
            return tr("The selected file could not be read.");
        case resolvers::ListErrorCode::CsvUnterminatedQuotedField:
            return tr("The CSV file contains an unterminated quoted field.");
        case resolvers::ListErrorCode::NoEntries:
            return tr("No resolver or relay entries were found in the selected file.");
        case resolvers::ListErrorCode::UnsupportedFileType:
            return tr("Choose a Markdown (.md or .markdown), CSV (.csv), or TXT (.txt) file.");
        case resolvers::ListErrorCode::None:
            break;
        }
        return qstr(detail);
    };
    if (!resolvers::readBounded([&file](std::string& chunk, bool& eof, std::string& readError) {
            const QByteArray bytes = file.read(65536);
            if (file.error() != QFile::NoError) {
                readError = file.errorString().toStdString();
                return false;
            }
            chunk.assign(bytes.constData(), static_cast<size_t>(bytes.size()));
            eof = file.atEnd();
            return true;
        }, content, error, &errorCode)) {
        services_.notice(tr("Public Resolvers & Relays Browser"),
                         localizedError(errorCode, error), true);
        return;
    }

    auto items = resolvers::parseUserFile(
        content, QFileInfo(path).suffix().toStdString(), error, &errorCode);
    if (items.empty()) {
        services_.notice(tr("Public Resolvers & Relays Browser"),
                         localizedError(errorCode, error), true);
        return;
    }
    catalog_.invalidate();
    ++pingGeneration_;
    jobs_->cancelAll();
    progressTotal_ = 0;
    progressDone_ = 0;
    progressBar_->setVisible(false);
    progressBar_->setRange(0, 0);
    progressBar_->setValue(0);
    unsetCursor();
    refreshBtn_->setEnabled(true);
    table_->clearSelection();
    catalog_.replaceItems(std::move(items));
    searchEdit_->clear();
    protocolCombo_->setCurrentIndex(0);
    dnssecCheck_->setChecked(false);
    noLogCheck_->setChecked(false);
    noFilterCheck_->setChecked(false);
    onFilterChanged();
}

void PublicResolversDialog::onFilterChanged() {
    PublicResolverCatalog::Filter filter;
    filter.query = searchEdit_->text();
    filter.protocol = protocolCombo_->currentData().toString();
    filter.dnssec = dnssecCheck_->isChecked();
    filter.noLog = noLogCheck_->isChecked();
    filter.noFilter = noFilterCheck_->isChecked();
    catalog_.applyFilter(filter);
    populateTable();
}

void PublicResolversDialog::onCopyStamp() {
    const auto indices = selectedItemIndices();
    if (indices.size() == 1 && indices[0] < static_cast<int>(catalog_.items().size())) {
        QGuiApplication::clipboard()->setText(qstr(catalog_.items()[indices[0]].stamp));
    }
}

void PublicResolversDialog::onPingSelected() {
    const auto indices = selectedItemIndices();
    if (indices.empty()) {
        return;
    }
    ++pingGeneration_;
    jobs_->cancelAll();

    progressTotal_ = static_cast<int>(indices.size());
    progressDone_ = 0;
    progressBar_->setVisible(true);
    progressBar_->setRange(0, progressTotal_);
    progressBar_->setValue(0);
    pingBtn_->setEnabled(false);

    for (int idx : indices) {
        if (idx < 0 || idx >= static_cast<int>(catalog_.items().size())) {
            continue;
        }
        const auto& item = catalog_.items()[idx];
        UpstreamConfig cfg;
        std::string error;
        if (!resolvers::resolverCandidate(item, cfg, error)) {
            // Relays are never queried directly; they get no latency number.
            const int row = rowForItem(idx);
            if (row >= 0) {
                auto* latItem = table_->item(row, 5);
                if (!latItem) {
                    latItem = new LatencyTableWidgetItem();
                    table_->setItem(row, 5, latItem);
                }
                latItem->setText(tr("Not a resolver"));
                latItem->setToolTip(literalToolTip(qstr(error)));
                latItem->setForeground(Qt::gray);
            }
            ++progressDone_;
        } else {
            jobs_->startPing(cfg, pingGeneration_, idx);
        }
    }

    progressBar_->setValue(progressDone_);
    if (progressDone_ >= progressTotal_) {
        progressBar_->setVisible(false);
        pingBtn_->setEnabled(true);
    }
}

void PublicResolversDialog::onPingFinished(const PingResult& result) {
    if (result.generation != pingGeneration_) {
        return;
    }
    const int row = rowForItem(result.requestId);
    if (row >= 0) {
        auto* latItem = table_->item(row, 5);
        if (!latItem) {
            latItem = new LatencyTableWidgetItem();
            table_->setItem(row, 5, latItem);
        }
        if (result.ok) {
            const auto style = latencyStyle(result.rttMs);
            latItem->setText(QStringLiteral("%1 ms").arg(result.rttMs));
            latItem->setForeground(style.foreground);
            latItem->setBackground(style.background);
            latItem->setToolTip(QStringLiteral("%1 ms — %2").arg(result.rttMs).arg(style.range));
        } else {
            latItem->setText(result.error.isEmpty() ? tr("Timeout") : result.error);
            latItem->setForeground(Theme::danger());
            latItem->setBackground(QColor(254, 226, 226));
            latItem->setToolTip(literalToolTip(result.error.isEmpty() ? tr("Timeout") : result.error));
        }
    }

    if (progressTotal_ > 0) {
        ++progressDone_;
        progressBar_->setValue(progressDone_);
        if (progressDone_ >= progressTotal_) {
            progressBar_->setVisible(false);
            pingBtn_->setEnabled(true);
        }
    }
}

void PublicResolversDialog::onAddSelectedToServers() {
    std::vector<PublicDnsItem> selection;
    for (int index : selectedItemIndices()) selection.push_back(catalog_.items()[index]);
    if (selection.empty()) return;
    std::string error;
    size_t added = 0;
    if (!commitSelection(selection, std::nullopt, error, added)) {
        services_.notice(tr("Cannot Add Servers"), qstr(error), true);
        return;
    }
    emit configurationModified();
    services_.notice(tr("Servers Added"), tr("Added %1 public server(s).").arg(added), false);
}

void PublicResolversDialog::onCreatePoolFromSelected() {
    std::vector<PublicDnsItem> selection;
    for (int index : selectedItemIndices()) selection.push_back(catalog_.items()[index]);
    if (selection.size() < 2) {
        services_.notice(tr("Create Pool"), tr("Please select at least 2 distinct resolvers to create a pool."), true);
        return;
    }
    QString poolName;
    if (!services_.poolName(poolName)) return;
    std::string error;
    size_t members = 0;
    if (!commitSelection(selection, poolName.toStdString(), error, members)) {
        services_.notice(tr("Cannot Create Pool"), qstr(error), true);
        return;
    }
    emit configurationModified();
    services_.notice(tr("Pool Created"), tr("Pool '%1' created with %2 servers and 'fastest' strategy.")
                         .arg(poolName.trimmed()).arg(members), false);
}

bool PublicResolversDialog::commitSelection(const std::vector<PublicDnsItem>& selection,
                                            const std::optional<std::string>& poolName,
                                            std::string& error, size_t& count) {
    if (services_.commitSelection) {
        return services_.commitSelection(selection, poolName, error, count);
    }
    Config candidate;
    if (!resolvers::importCandidate(config_, selection, poolName, candidate, error)) {
        return false;
    }
    count = poolName ? candidate.pools.back().servers.size()
                     : candidate.upstreams.size() - config_.upstreams.size();
    config_ = std::move(candidate);
    return true;
}
