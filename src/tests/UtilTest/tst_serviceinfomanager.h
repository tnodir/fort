#pragma once

#include <googletest.h>

#include <manager/serviceinfomanager.h>
#include <util/service/serviceinfo.h>

class ServiceInfoManagerTest : public Test
{
    // Test interface
protected:
    void SetUp() { }
    void TearDown() { }

    static ServiceInfo stoppedService(const QString &name)
    {
        ServiceInfo info;
        info.serviceType = ServiceInfo::TypeWin32ShareProcess;
        info.serviceName = name;
        return info;
    }

    static ServiceInfo runningService(const QString &name, bool isProcessShared)
    {
        ServiceInfo info = stoppedService(name);
        info.hasProcess = true;
        info.isProcessShared = isProcessShared;
        return info;
    }

    static ServiceInfo trackedService(const QString &name, bool isProcessShared)
    {
        ServiceInfo info = runningService(name, isProcessShared);
        info.serviceType = ServiceInfo::TypeWin32OwnProcess;
        info.trackFlags = ServiceInfo::TrackImagePath | ServiceInfo::TrackType;
        return info;
    }

    static QStringList namesToTrack(const QVector<ServiceInfo> &serviceInfoList)
    {
        QStringList names;
        for (const ServiceInfo &info : ServiceInfoManager::servicesToTrack(serviceInfoList)) {
            names.append(info.serviceName);
        }
        return names;
    }
};

TEST_F(ServiceInfoManagerTest, servicesToTrackSplitHost)
{
    ASSERT_EQ(namesToTrack({ runningService("Dnscache", false), stoppedService("W32Time"),
                      runningService("CryptSvc", false) }),
            QStringList());

    // A service excluded from the split: running and stopped
    ServiceInfo stoppedInfo = stoppedService("W32Time");
    stoppedInfo.isHostSplitDisabled = true;

    ASSERT_EQ(namesToTrack({ runningService("Dnscache", false), stoppedInfo,
                      runningService("CryptSvc", true) }),
            QStringList({ "W32Time", "CryptSvc" }));
}

TEST_F(ServiceInfoManagerTest, servicesToTrackSharedHost)
{
    ASSERT_EQ(namesToTrack({ runningService("Dnscache", true), stoppedService("W32Time"),
                      runningService("CryptSvc", true) }),
            QStringList({ "Dnscache", "W32Time", "CryptSvc" }));
}

TEST_F(ServiceInfoManagerTest, servicesToTrackTracked)
{
    // Before the restart, which applies the tracking, and after it: the own processes of the
    // tracked services don't tell about the stopped one's
    for (const bool isProcessShared : { true, false }) {
        ASSERT_EQ(namesToTrack({ trackedService("Dnscache", isProcessShared),
                          stoppedService("W32Time"), trackedService("CryptSvc", isProcessShared) }),
                QStringList({ "W32Time" }));
    }
}

TEST_F(ServiceInfoManagerTest, servicesToTrackOwnProcess)
{
    ServiceInfo ownInfo = runningService("Own", false);
    ownInfo.serviceType = ServiceInfo::TypeWin32OwnProcess;

    ASSERT_EQ(namesToTrack({ ownInfo, stoppedService("W32Time") }), QStringList({ "W32Time" }));
}
