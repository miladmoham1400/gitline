#pragma once

#include <QObject>
#include <QString>

namespace gitlane {

class AppViewModel final : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString backendVersion READ backendVersion CONSTANT)

public:
    using QObject::QObject;

    QString backendVersion() const;
};

} // namespace gitlane
