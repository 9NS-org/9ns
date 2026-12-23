#pragma once
#include <QElapsedTimer>
#include <QPainterPath>
#include <QPixmap>
#include <QWidget>

class QSvgRenderer;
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
    void renderBackground();
    qreal phase() const;

    QSvgRenderer* renderer_ = nullptr;
    QTimer* timer_ = nullptr;
    QElapsedTimer clock_;
    QPixmap background_;
    QPainterPath orbit_;
};
