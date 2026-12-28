#include <QFile>
#include <QGuiApplication>
#include <QImage>
#include <QPainter>
#include <QPainterPath>
#include <QRegularExpression>
#include <QSvgRenderer>
#include <cmath>

int main(int argc, char** argv) {
    QGuiApplication app(argc, argv);
    if (argc != 4) return 1;
    QFile input(app.arguments().at(1));
    if (!input.open(QIODevice::ReadOnly)) return 1;
    QByteArray svg = input.readAll();
    svg.replace("<g class=\"stationary-fallback\"", "<g display=\"none\" class=\"stationary-fallback\"");
    const auto path = QString::fromUtf8(svg).section("id=\"globe-orbit\" d=\"", 1, 1).section('"', 0, 0);
    const auto points = path.split(QRegularExpression("[MCZ ,]+"), Qt::SkipEmptyParts);
    if (points.size() < 8 || (points.size() - 2) % 6) return 1;
    auto point = [&](int i) { return QPointF(points[i].toDouble(), points[i + 1].toDouble()); };
    QPainterPath orbit(point(0));
    for (int i = 2; i < points.size(); i += 6) orbit.cubicTo(point(i), point(i + 2), point(i + 4));
    orbit.setCachingEnabled(true);
    const int count = app.arguments().at(3).toInt();
    for (int frame = 0; frame < count; ++frame) {
        QByteArray xml = svg;
        for (int n = 0; n < 7; ++n) {
            const double phase = std::fmod(double(frame) / count + n / 7.0, 1.0);
            const QPointF pos = orbit.pointAtPercent(orbit.percentAtLength(phase * orbit.length()));
            const auto id = "id=\"moving-node-" + QByteArray::number(n + 1) + "\"";
            if (!xml.contains(id)) return 1;
            xml.replace(id, id + " transform=\"translate(" + QByteArray::number(pos.x()) + " " +
                            QByteArray::number(pos.y()) + ")\"");
        }
        QSvgRenderer renderer(xml);
        if (!renderer.isValid()) return 1;
        QImage image(240, 240, QImage::Format_ARGB32_Premultiplied);
        image.fill(Qt::transparent);
        QPainter painter(&image);
        renderer.render(&painter);
        painter.end();
        const QString base = app.arguments().at(2) + "/";
        if (count == 1) {
            QImage bitmap(image.size(), QImage::Format_RGB32);
            bitmap.fill(QColor(240, 240, 240));
            QPainter(&bitmap).drawImage(0, 0, image);
            if (!bitmap.save(base + "progress.bmp")) return 1;
        } else if (!image.save(base + QString::number(frame) + ".png")) return 1;
    }
}
