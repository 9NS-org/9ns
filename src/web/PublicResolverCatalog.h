#pragma once
#include <atomic>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <vector>
#include <QObject>
#include <QString>
#include "web/PublicResolversLoader.h"

class PublicResolverCatalog : public QObject {
    Q_OBJECT
public:
    using Fetch = std::function<std::vector<PublicDnsItem>(bool forceRefresh, std::string& error)>;

    struct Filter {
        QString query;
        QString protocol;
        bool dnssec = false;
        bool noLog = false;
        bool noFilter = false;
    };

    explicit PublicResolverCatalog(QObject* parent = nullptr) : QObject(parent) {}
    ~PublicResolverCatalog() override;

    void invalidate();
    void load(bool forceRefresh, Fetch fetch);
    void setItems(std::vector<PublicDnsItem> items);
    void replaceItems(std::vector<PublicDnsItem> items) { items_ = std::move(items); }
    void applyFilter(const Filter& filter);

    const std::vector<PublicDnsItem>& items() const { return items_; }
    const std::vector<int>& visible() const { return visible_; }
    int itemAtVisibleRow(int row) const {
        return (row >= 0 && row < static_cast<int>(visible_.size())) ? visible_[static_cast<size_t>(row)] : -1;
    }
    int visibleRowForItem(int itemIndex) const;
    bool matches(int itemIndex, const Filter& filter) const;
    quint64 loadGeneration() const { return loadGeneration_; }

signals:
    void loaded(bool empty, const std::string& error);

private:
    struct LoadContext {
        std::mutex mutex;
        PublicResolverCatalog* catalog = nullptr;
        std::atomic<bool> cancelled{false};
        quint64 generation = 0;
    };
    void cancelCurrentLoad();
    std::vector<PublicDnsItem> items_;
    std::vector<int> visible_;
    std::shared_ptr<LoadContext> activeLoad_;
    quint64 loadGeneration_ = 0;
};
