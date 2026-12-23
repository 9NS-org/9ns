#include "ui/widgets/QueryIdleArtwork.h"

#include <QFile>
#include <QPaintEvent>
#include <QPainter>
#include <QShowEvent>
#include <QSvgRenderer>
#include <QTimer>
#include <cmath>

namespace {
constexpr int kFrameIntervalMs = 40;  // 25 fps
constexpr qreal kOrbitSeconds = 36.0;
constexpr int kNodeCount = 7;

QByteArray loadArtwork() {
    QFile file(QStringLiteral(":/icons/query-idle.svg"));
    if (!file.open(QIODevice::ReadOnly)) return {};
    QByteArray xml = file.readAll();
    xml.replace("<g class=\"stationary-fallback\"",
                "<g display=\"none\" class=\"stationary-fallback\"");
    return xml;
}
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
      timer_(new QTimer(this)),
      svg_(loadArtwork()),
      orbit_(createOrbit()) {
    setObjectName(QStringLiteral("queryIdleArtwork"));
    setAccessibleName(QStringLiteral("Idle query illustration"));
    setMinimumSize(96, 96);
    timer_->setInterval(kFrameIntervalMs);
    connect(timer_, &QTimer::timeout, this, [this] { update(); });
}

bool QueryIdleArtwork::isAnimating() const {
    return timer_->isActive();
}

QSize QueryIdleArtwork::sizeHint() const {
    return QSize(200, 200);
}

qreal QueryIdleArtwork::phase() const {
    if (!timer_->isActive() || !clock_.isValid()) return 0.0;
    return std::fmod(clock_.elapsed() / 1000.0 / kOrbitSeconds, 1.0);
}

void QueryIdleArtwork::paintEvent(QPaintEvent*) {
    if (svg_.isEmpty()) return;
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);

    QByteArray frame = svg_;
    const qreal start = phase();
    const qreal length = orbit_.length();
    for (int index = 0; index < kNodeCount; ++index) {
        const qreal fraction = std::fmod(start + qreal(index) / kNodeCount, 1.0);
        const QPointF position = orbit_.pointAtPercent(orbit_.percentAtLength(fraction * length));
        const QByteArray marker = "id=\"moving-node-" + QByteArray::number(index + 1) + "\"";
        frame.replace(marker, marker + " transform=\"translate(" +
                                   QByteArray::number(position.x(), 'f', 1) + " " +
                                   QByteArray::number(position.y(), 'f', 1) + ")\"");
    }
    QSvgRenderer renderer(frame);
    renderer.setAspectRatioMode(Qt::KeepAspectRatio);
    renderer.render(&painter, rect());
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
