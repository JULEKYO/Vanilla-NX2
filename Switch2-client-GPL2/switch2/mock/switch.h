#ifndef MOCK_LIBOUNCE_SWITCH
#define MOCK_LIBOUNCE_SWITCH
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
typedef uint32_t Result;
typedef struct { int valid; } Service;
typedef int NifmInternetConnectionType;
typedef int NifmInternetConnectionStatus;
#define NifmServiceType_User 0
#define NifmInternetConnectionType_Ethernet 2
#define R_SUCCEEDED(r) ((r)==0)
#define R_FAILED(r) ((r)!=0)
#define SfBufferAttr_HipcMapAlias 4
#define SfBufferAttr_Out 2

typedef struct {
    unsigned out_num_objects;
    Service *out_objects;
    unsigned buffer_attrs[8];
    struct {void *data; size_t size;} buffers[8];
} MockDispatchParams;
#define serviceDispatch(service,command,...) mock_dispatch((service),(command),NULL,0,(MockDispatchParams){__VA_ARGS__})
#define serviceDispatchOut(service,command,output,...) mock_dispatch((service),(command),&(output),sizeof(output),(MockDispatchParams){__VA_ARGS__})
void serviceAssumeDomain(Service*);
void serviceClose(Service*);
Result mock_dispatch(Service*, int, void*, size_t, MockDispatchParams);
Result nifmInitialize(int);
void nifmExit(void);
Result nifmIsWirelessCommunicationEnabled(bool*);
Result nifmGetInternetConnectionStatus(NifmInternetConnectionType*,uint32_t*,NifmInternetConnectionStatus*);
Result nifmGetCurrentIpAddress(uint32_t*);
Service *nifmGetServiceSession_GeneralService(void);
uint64_t armGetSystemTick(void);
uint64_t armTicksToNs(uint64_t);
void svcSleepThread(int64_t);
#endif
