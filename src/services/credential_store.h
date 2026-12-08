#pragma once

#include <qt5keychain/keychain.h>

template<class Job>
Job *keychainJob(QObject *parent, const QString &key)
{
    auto *job = new Job(QStringLiteral("GitLane"), parent);
    job->setKey(key);
    job->setInsecureFallback(false);
    return job;
}
