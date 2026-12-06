#pragma once

#include <QVariantMap>
#include <atomic>

namespace gitlane {

struct WriteTarget;
QVariantMap readRepositoryHealth(const WriteTarget &target, const std::atomic_bool *cancelled = nullptr);

}
