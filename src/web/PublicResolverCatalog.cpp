#include "web/PublicResolverCatalog.h"
#include <utility>
#include <QMetaObject>
#include <QRunnable>
#include "core/config/Stamp.h"
namespace {
class WorkRunnable : public QRunnable {
public:
    explicit WorkRunnable(std::function<void()> work) : work_(std::move(work)) {}

    void run() override { work_(); }

private:
    std::function<void()> work_;
};

}

void PublicResolverCatalog::load(bool forceRefresh, Fetch fetch) {
    const quint64 generation = ++loadGeneration_;
    loadPool_.start(new WorkRunnable([this, forceRefresh, fetch = std::move(fetch), generation]() {
        std::string err;
        auto items = fetch(forceRefresh, err);
        QMetaObject::invokeMethod(
            this,
            [this, generation, items = std::move(items), err]() mutable {
                if (generation != loadGeneration_) {
                    return;  // superseded by a newer load
                }
                setItems(std::move(items));
                emit loaded(items_.empty(), err);
            },
            Qt::QueuedConnection);
    }));
}

void PublicResolverCatalog::setItems(std::vector<PublicDnsItem> items) {
    for (auto& item : items) {
        DnsStamp stamp;
        std::string parseError;
        item.protocol = parseStamp(item.stamp, stamp, parseError) ? resolvers::protocolName(stamp.protocol) : "Invalid";
    }
    items_ = std::move(items);
}

void PublicResolverCatalog::applyFilter(const Filter& filter) {
    visible_.clear();
    const QString query = filter.query.trimmed().toLower();
    for (size_t i = 0; i < items_.size(); ++i) {
        if (!matches(static_cast<int>(i), filter)) continue;
        visible_.push_back(static_cast<int>(i));
    }
}

bool PublicResolverCatalog::matches(int itemIndex, const Filter& filter) const {
    const auto& item = items_[static_cast<size_t>(itemIndex)];
    if (!filter.protocol.isEmpty() && QString::fromStdString(item.protocol) != filter.protocol) return false;
    if (filter.dnssec && !item.dnssec) return false;
    if (filter.noLog && !item.noLog) return false;
    if (filter.noFilter && !item.noFilter) return false;
    const QString query = filter.query.trimmed().toLower();
    if (!query.isEmpty()) {
        const QString name = QString::fromStdString(item.name).toLower();
        const QString desc = QString::fromStdString(item.description).toLower();
        const QString proto = QString::fromStdString(item.protocol).toLower();
        if (!name.contains(query) && !desc.contains(query) && !proto.contains(query)) {
            return false;
        }
    }
    return true;
}

int PublicResolverCatalog::visibleRowForItem(int itemIndex) const {
    for (int row = 0; row < static_cast<int>(visible_.size()); ++row) {
        if (visible_[static_cast<size_t>(row)] == itemIndex) return row;
    }
    return -1;
}
