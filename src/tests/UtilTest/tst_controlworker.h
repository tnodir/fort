#pragma once

#include <googletest.h>

#include <conf/filtersimconn.h>
#include <control/controlworker.h>
#include <rpc/confmanagerrpc.h>

TEST(ControlWorkerTest, simulateConnArgs)
{
    const QVariantList args = ConfManagerRpc::simConnToVarList(FilterSimConn());

    ASSERT_FALSE(ControlWorker::buildCommandData(Control::Rpc_ConfManager_simulateConn, 1, args)
                    .isEmpty());
}
