#include "ui/widgets/QueryIdleArtwork.h"
#include <QPaintEvent>
#include <QPainter>
#include <QRegion>
#include <QShowEvent>
#include <QSvgRenderer>
#include <QTimer>
#include <QTransform>
#include <algorithm>
#include <cmath>

namespace {

constexpr qreal kViewOrigin = -160.0;
constexpr qreal kViewSize = 2240.0;
constexpr int kFrameIntervalMs = 40;
constexpr qreal kOrbitSeconds = 36.0;
constexpr int kNodeCount = 7;
const QRectF kWordmarkClearance(1028, 601, 848, 440);

const char* const kNodeIds[kNodeCount] = {
    "moving-node-1", "moving-node-2", "moving-node-3", "moving-node-4",
    "moving-node-5", "moving-node-6", "moving-node-7",
};

QPainterPath createOrbit() {
    QPainterPath orbit;
    orbit.moveTo(940, 174);
    orbit.cubicTo(489, 174, 136, 520, 136, 948);
    orbit.cubicTo(136, 1380, 489, 1730, 940, 1730);
    orbit.cubicTo(1335, 1730, 1659, 1438, 1703, 1127);
    orbit.cubicTo(1732, 1020, 1735, 815, 1669, 625);
    orbit.cubicTo(1596, 394, 1330, 174, 940, 174);
    orbit.closeSubpath();
    return orbit;
}

}

QueryIdleArtwork::QueryIdleArtwork(QWidget* parent)
    : QWidget(parent),
      renderer_(new QSvgRenderer(QStringLiteral(":/icons/query-idle.svg"), this)),
      timer_(new QTimer(this)),
      orbit_(createOrbit()) {
    setObjectName(QStringLiteral("queryIdleArtwork"));
    setAccessibleName(QStringLiteral("Idle query illustration"));
    setFixedSize(200, 96);
    timer_->setInterval(kFrameIntervalMs);
    connect(timer_, &QTimer::timeout, this, [this] { update(); });
}

bool QueryIdleArtwork::isAnimating() const {
    return timer_->isActive();
}

QSize QueryIdleArtwork::sizeHint() const {
    return QSize(200, 96);
}

QTransform QueryIdleArtwork::artworkTransform() const {
    const qreal side = std::min(width(), height());
    const qreal scale = side / kViewSize;
    QTransform transform;
    transform.translate((width() - side) / 2.0, (height() - side) / 2.0);
    transform.scale(scale, scale);
    transform.translate(-kViewOrigin, -kViewOrigin);
    return transform;
}

void QueryIdleArtwork::renderBackground() {
    const qreal ratio = devicePixelRatioF();
    background_ = QPixmap(size() * ratio);
    background_.setDevicePixelRatio(ratio);
    background_.fill(Qt::transparent);
    QPainter painter(&background_);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setTransform(artworkTransform());
    renderer_->render(&painter, QStringLiteral("continuous-globe-routes"));
    renderer_->render(&painter, QStringLiteral("wordmark"));
}

qreal QueryIdleArtwork::phase() const {
    if (!timer_->isActive() || !clock_.isValid()) return 0.0;
    return std::fmod(clock_.elapsed() / 1000.0 / kOrbitSeconds, 1.0);
}

void QueryIdleArtwork::paintEvent(QPaintEvent*) {
    if (!renderer_->isValid()) return;
    if (background_.isNull() || background_.deviceIndependentSize().toSize() != size()) renderBackground();
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.drawPixmap(0, 0, background_);

    const QTransform transform = artworkTransform();
    QRegion visible(rect());
    visible -= QRegion(transform.mapRect(kWordmarkClearance).toAlignedRect());
    painter.setClipRegion(visible);
    painter.setTransform(transform);

    const qreal start = phase();
    for (int index = 0; index < kNodeCount; ++index) {
        const qreal percent = std::fmod(start + qreal(index) / kNodeCount, 1.0);
        painter.save();
        painter.translate(orbit_.pointAtPercent(percent));
        renderer_->render(&painter, QLatin1String(kNodeIds[index]));
        painter.restore();
    }
}

void QueryIdleArtwork::showEvent(QShowEvent* event) {
    QWidget::showEvent(event);
    clock_.start();
    timer_->start();
    update();
}

void QueryIdleArtwork::hideEvent(QHideEvent* event) {
    timer_->stop();
    QWidget::hideEvent(event);
}
