#pragma once
#include <cstdint>
#include <functional>
#include <utility>
#include <QString>
class ForwardProxyStatusWidget;
struct ServiceStatus;
class QLabel;
class QPushButton;
class QTimer;
class QStatusBar;
class QWidget;
class StatusMetricsWidget;
class QueryMetricsStrip;
class StatusPresenter {
public:
    struct ViewState {
        bool running = false;
        unsigned short port = 0;
        bool systemDnsActive = false;
        bool systemDnsConfigured = false;
        bool forwardProxyEnabled = false;
        bool forwardProxyRunning = false;
        unsigned short forwardProxyPort = 0;
        bool savedProxyEnabled = false;
        uint64_t cacheHits = 0;
        uint64_t cacheMisses = 0;
    };

    StatusPresenter(QStatusBar* bar, QWidget* dialogParent);

    void bindStateControls(QLabel* statusBadge, QPushButton* toggleBtn) {
        statusBadge_ = statusBadge;
        toggleBtn_ = toggleBtn;
    }
    void setEmptyHintSink(std::function<void(const QString&)> sink) { emptyHint_ = std::move(sink); }
    void bindQueryMetrics(QueryMetricsStrip* metrics) { queryMetrics_ = metrics; }
    void setQueryLogActive(bool active);

    void showError(const QString& message);
    void showPlainInfo(const QString& title, const QString& message);
    void showStatus(const QString& message);
    void setServiceStatus(const ServiceStatus& status);
    void renderState(const ViewState& view);
    void updateForwardProxyStatus(bool savedProxyEnabled);
    void updateMetrics(uint64_t hits, uint64_t misses, bool savedProxyEnabled);

    void noteQuery(bool blocked) {
        totalQueries_++;
        if (blocked) blockedQueries_++;
    }

private:
    void updateEmptyHint();
    bool serviceRunning_ = false;
    QWidget* parent_;
    QLabel* footerServiceLabel_ = nullptr;
    QLabel* footerMessageLabel_ = nullptr;
    QTimer* footerMessageTimer_ = nullptr;
    StatusMetricsWidget* footerMetricsWidget_ = nullptr;
    QueryMetricsStrip* queryMetrics_ = nullptr;
    ForwardProxyStatusWidget* proxyWidget_ = nullptr;
    QLabel* statusBadge_ = nullptr;
    QPushButton* toggleBtn_ = nullptr;
    std::function<void(const QString&)> emptyHint_;
    ViewState state;
    uint64_t totalQueries_ = 0;
    uint64_t blockedQueries_ = 0;
    uint64_t lastSecondQueries_ = 0;
};
