#pragma once

#include <cstdint>

#include <QLabel>

class ForwardProxyStatusWidget final : public QLabel {
    Q_OBJECT

public:
    explicit ForwardProxyStatusWidget(QWidget* parent = nullptr);
    void setForwardProxy(bool enabled, bool running, bool engineRunning, uint16_t port);
};
