#include <os/log.h>

#include <DriverKit/IOLib.h>
#include <DriverKit/IOService.h>
#include <DriverKit/IOUserServer.h>

#include "ReconDriver.h"

kern_return_t
IMPL(ReconDriver, Start)
{
    kern_return_t ret = Start(provider, SUPERDISPATCH);
    os_log(OS_LOG_DEFAULT, "OpenRecon DriverKit: Start provider=%p result=0x%x", provider, ret);
    return ret;
}

kern_return_t
IMPL(ReconDriver, Stop)
{
    os_log(OS_LOG_DEFAULT, "OpenRecon DriverKit: Stop provider=%p", provider);
    return Stop(provider, SUPERDISPATCH);
}
