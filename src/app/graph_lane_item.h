#pragma once

#include <QQuickItem>
#include <QVariantList>
#include <QVariantMap>

namespace gitlane {

class GraphLaneItem : public QQuickItem
{
    Q_OBJECT
    Q_PROPERTY(QVariantMap lanes READ lanes WRITE setLanes NOTIFY lanesChanged)
    Q_PROPERTY(QVariantList colors READ colors WRITE setColors NOTIFY colorsChanged)
    Q_PROPERTY(int laneCount READ laneCount WRITE setLaneCount NOTIFY laneCountChanged)

public:
    explicit GraphLaneItem(QQuickItem *parent = nullptr);

    QVariantMap lanes() const { return lanes_; }
    QVariantList colors() const { return colors_; }
    int laneCount() const { return laneCount_; }
    void setLanes(const QVariantMap &value);
    void setColors(const QVariantList &value);
    void setLaneCount(int value);

signals:
    void lanesChanged();
    void colorsChanged();
    void laneCountChanged();

protected:
    void geometryChanged(const QRectF &newGeometry, const QRectF &oldGeometry) override;
    QSGNode *updatePaintNode(QSGNode *node, UpdatePaintNodeData *) override;

private:
    QVariantMap lanes_;
    QVariantList colors_;
    int laneCount_ = 0;
};

} // namespace gitlane
