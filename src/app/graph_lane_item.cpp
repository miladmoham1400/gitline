#include "graph_lane_item.h"

#include <QImage>
#include <QPainter>
#include <QQuickWindow>
#include <QSGGeometryNode>
#include <QSGRendererInterface>
#include <QSGSimpleTextureNode>
#include <QSGVertexColorMaterial>

#include <algorithm>
#include <cmath>
#include <utility>

namespace gitlane {
namespace {

struct Stroke
{
    QColor color;
    QVector<QPointF> points;
};

struct LaneDrawing
{
    QVector<Stroke> strokes;
    QPointF dot;
    QColor dotColor;
};

LaneDrawing makeDrawing(const QVariantMap &lanes, const QVariantList &colors, int count,
                        qreal width, qreal height)
{
    const auto position = [width, count](int lane) {
        return 9.0 + lane * qBound(0.0, (width - 18.0) / qMax(1, count - 1), 14.0);
    };
    const auto color = [&colors](int lane) {
        return colors.isEmpty() ? QColor("#7161d7") : colors[lane % colors.size()].value<QColor>();
    };

    const int track = lanes.value(QStringLiteral("lane")).toInt();
    const qreal x = position(track);
    const qreal center = height / 2;
    LaneDrawing drawing{{}, QPointF(x, center), color(track)};

    for (const auto &through : lanes.value(QStringLiteral("through")).toList()) {
        const int lane = through.toInt();
        const qreal steady = position(lane);
        drawing.strokes.append({color(lane), {QPointF(steady, 0), QPointF(steady, height)}});
    }
    if (lanes.value(QStringLiteral("incoming")).toBool())
        drawing.strokes.append({color(track), {QPointF(x, 0), drawing.dot}});

    for (const auto &parent : lanes.value(QStringLiteral("parents")).toList()) {
        const int lane = parent.toInt();
        const qreal target = position(lane);
        Stroke stroke{color(lane), {drawing.dot}};
        if (lane != track) {
            for (int step = 1; step < 12; ++step) {
                const qreal t = step / 12.0;
                const qreal u = 1.0 - t;
                stroke.points.append(QPointF(
                    x + (target - x) * t * t * (3 - 2 * t),
                    u * u * u * center + 3 * u * u * t * (center + 9)
                        + 3 * u * t * t * (height - 8) + t * t * t * height));
            }
        }
        stroke.points.append(QPointF(target, height));
        drawing.strokes.append(std::move(stroke));
    }
    return drawing;
}

QSGNode *softwareNode(QSGNode *oldNode, QQuickWindow *window, const LaneDrawing &drawing, const QRectF &rect)
{
    const qreal scale = window->effectiveDevicePixelRatio();
    QImage image((rect.size() * scale).toSize().expandedTo(QSize(1, 1)), QImage::Format_ARGB32_Premultiplied);
    image.setDevicePixelRatio(scale);
    image.fill(Qt::transparent);

    QPainter painter(&image);
    painter.setRenderHint(QPainter::Antialiasing);
    for (const auto &stroke : drawing.strokes) {
        painter.setPen(QPen(stroke.color, 1.6, Qt::SolidLine, Qt::FlatCap, Qt::RoundJoin));
        painter.drawPolyline(stroke.points.constData(), stroke.points.size());
    }
    painter.setPen(Qt::NoPen);
    painter.setBrush(drawing.dotColor);
    painter.drawEllipse(drawing.dot, 4, 4);
    painter.end();

    delete oldNode;
    auto *node = new QSGSimpleTextureNode;
    node->setOwnsTexture(true);
    node->setTexture(window->createTextureFromImage(image));
    node->setRect(rect);
    return node;
}

QSGNode *geometryNode(QSGNode *oldNode, const LaneDrawing &drawing)
{
    using Vertex = QSGGeometry::ColoredPoint2D;
    QVector<Vertex> vertices;
    auto add = [&vertices](QPointF point, const QColor &color) {
        Vertex vertex;
        vertex.set(static_cast<float>(point.x()), static_cast<float>(point.y()),
                   color.red(), color.green(), color.blue(), color.alpha());
        vertices.append(vertex);
    };
    for (const auto &stroke : drawing.strokes) {
        for (int i = 1; i < stroke.points.size(); ++i) {
            const QPointF a = stroke.points[i - 1];
            const QPointF b = stroke.points[i];
            const QPointF delta = b - a;
            const auto length = std::hypot(delta.x(), delta.y());
            if (length == 0)
                continue;
            const QPointF normal = QPointF(-delta.y(), delta.x()) * (0.8 / length);
            add(a + normal, stroke.color);
            add(a - normal, stroke.color);
            add(b + normal, stroke.color);
            add(b + normal, stroke.color);
            add(a - normal, stroke.color);
            add(b - normal, stroke.color);
        }
    }

    constexpr int circleSegments = 16;
    constexpr qreal circleRadians = 6.283185307179586;
    auto dotPoint = [&](int segment) {
        const qreal theta = segment * circleRadians / circleSegments;
        return drawing.dot + 4.0 * QPointF(std::cos(theta), std::sin(theta));
    };
    for (int i = 0; i < circleSegments; ++i) {
        add(drawing.dot, drawing.dotColor);
        add(dotPoint(i), drawing.dotColor);
        add(dotPoint(i + 1), drawing.dotColor);
    }

    auto *node = static_cast<QSGGeometryNode *>(oldNode);
    if (!node) {
        node = new QSGGeometryNode;
        auto *geometry = new QSGGeometry(QSGGeometry::defaultAttributes_ColoredPoint2D(), 0);
        geometry->setDrawingMode(QSGGeometry::DrawTriangles);
        node->setGeometry(geometry);
        node->setMaterial(new QSGVertexColorMaterial);
        node->setFlag(QSGNode::OwnsGeometry);
        node->setFlag(QSGNode::OwnsMaterial);
    }

    auto *geometry = node->geometry();
    geometry->allocate(vertices.size());
    std::copy(vertices.begin(), vertices.end(), geometry->vertexDataAsColoredPoint2D());
    node->markDirty(QSGNode::DirtyGeometry);
    return node;
}

} // namespace

GraphLaneItem::GraphLaneItem(QQuickItem *parent) : QQuickItem(parent)
{
    setFlag(ItemHasContents);
}

void GraphLaneItem::setLanes(const QVariantMap &value)
{
    if (lanes_ == value)
        return;
    lanes_ = value;
    emit lanesChanged();
    update();
}

void GraphLaneItem::setColors(const QVariantList &value)
{
    if (colors_ == value)
        return;
    colors_ = value;
    emit colorsChanged();
    update();
}

void GraphLaneItem::setLaneCount(int value)
{
    if (laneCount_ == value)
        return;
    laneCount_ = value;
    emit laneCountChanged();
    update();
}

void GraphLaneItem::geometryChanged(const QRectF &geometry, const QRectF &oldGeometry)
{
    QQuickItem::geometryChanged(geometry, oldGeometry);
    if (geometry.size() != oldGeometry.size())
        update();
}

QSGNode *GraphLaneItem::updatePaintNode(QSGNode *node, UpdatePaintNodeData *)
{
    if (lanes_.isEmpty() || width() <= 0 || height() <= 0) {
        delete node;
        return nullptr;
    }
    const auto drawing = makeDrawing(lanes_, colors_, laneCount_, width(), height());
    if (window()->rendererInterface()->graphicsApi() == QSGRendererInterface::Software)
        return softwareNode(node, window(), drawing, boundingRect());
    return geometryNode(node, drawing);
}

} // namespace gitlane
