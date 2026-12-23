#pragma once
#include <QByteArray>
#include <QElapsedTimer>
#include <QPainterPath>
#include <QWidget>

class QTimer;

class QueryIdleArtwork final : public QWidget {
    Q_OBJECT

public:
    explicit QueryIdleArtwork(QWidget* parent = nullptr);

    bool isAnimating() const;
    QSize sizeHint() const override;

protected:
    void paintEvent(QPaintEvent* event) override;
    void showEvent(QShowEvent* event) override;
    void hideEvent(QHideEvent* event) override;

private:
    QTransform artworkTransform() const;
    qreal phase() const;

    QTimer* timer_ = nullptr;
    QElapsedTimer clock_;
    QByteArray svg_;
    QPainterPath orbit_;
};
