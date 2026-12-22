#include "web/PublicResolverCatalog.h"
#include <exception>
#include <utility>
#include <QMetaObject>
#include <QRunnable>
#include <QThreadPool>
#include "core/config/Stamp.h"
PublicResolverCatalog::~PublicResolverCatalog() {
    cancelCurrentLoad();
}
void PublicResolverCatalog::cancelCurrentLoad() {
    if (!activeLoad_) return;
    std::shared_ptr<LoadContext> context = std::move(activeLoad_);
    activeLoad_.reset();
    std::lock_guard<std::mutex> lock(context->mutex);
    context->cancelled.store(true, std::memory_order_release);
    context->catalog = nullptr;
}
void PublicResolverCatalog::invalidate() {
    ++loadGeneration_;
    cancelCurrentLoad();
}

void PublicResolverCatalog::load(bool forceRefresh, Fetch fetch) {
    cancelCurrentLoad();
    auto context = std::make_shared<LoadContext>();
    context->catalog = this;
    context->generation = ++loadGeneration_;
    activeLoad_ = context;

    auto work = [context, forceRefresh, fetch = std::move(fetch)]() {
        if (context->cancelled.load(std::memory_order_acquire)) return;
        std::string error;
        std::vector<PublicDnsItem> items;
        try {
            if (fetch) items = fetch(forceRefresh, error);
            else error = "resolver loader is not configured";
        } catch (const std::exception& ex) {
            error = ex.what();
            items.clear();
        } catch (...) {
            error = "unknown error while loading resolvers";
            items.clear();
        }
        if (context->cancelled.load(std::memory_order_acquire)) return;
        std::lock_guard<std::mutex> lock(context->mutex);
        if (context->cancelled.load(std::memory_order_acquire) || context->catalog == nullptr) return;
        PublicResolverCatalog* catalog = context->catalog;
        QMetaObject::invokeMethod(
            catalog,
            [catalog, context, items = std::move(items), error]() mutable {
                if (context->cancelled.load(std::memory_order_acquire)) return;
                if (context->generation != catalog->loadGeneration_) return;  // superseded
                catalog->setItems(std::move(items));
                emit catalog->loaded(catalog->items_.empty(), error);
            },
            Qt::QueuedConnection);
    };
    QThreadPool::globalInstance()->start(QRunnable::create(std::move(work)));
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
