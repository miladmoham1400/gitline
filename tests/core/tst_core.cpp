#include "git_backend_version.h"

#include <QtTest>

class CoreTest final : public QObject
{
    Q_OBJECT

private slots:
    void linksPinnedLibgit2()
    {
        const auto version = gitlane::core::gitBackendVersion();
        QCOMPARE(version.major, 1);
        QCOMPARE(version.minor, 9);
        QCOMPARE(version.patch, 7);
    }
};

QTEST_APPLESS_MAIN(CoreTest)
#include "tst_core.moc"
