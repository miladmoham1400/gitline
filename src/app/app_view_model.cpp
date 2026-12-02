#include "app_view_model.h"

#include "git_backend_version.h"

namespace gitlane {

QString AppViewModel::backendVersion() const
{
    const auto version = core::gitBackendVersion();
    return QStringLiteral("%1.%2.%3").arg(version.major).arg(version.minor).arg(version.patch);
}

} // namespace gitlane
