#ifndef SWITCH_MOTION_MOCK
#define SWITCH_MOTION_MOCK
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
typedef uint32_t Result;
typedef enum {HidNpadIdType_No1=0,HidNpadIdType_Handheld=32} HidNpadIdType;
typedef enum {
    HidNpadStyleTag_NpadFullKey=1,
    HidNpadStyleTag_NpadHandheld=2,
    HidNpadStyleTag_NpadJoyDual=4,
    HidNpadStyleTag_NpadJoyLeft=8,
    HidNpadStyleTag_NpadJoyRight=16
} HidNpadStyleTag;
enum {HidNpadAttribute_IsLeftConnected=2,HidNpadAttribute_IsRightConnected=4,HidSixAxisSensorAttribute_IsConnected=1};
typedef struct {uint32_t id;} HidSixAxisSensorHandle;
typedef struct {float x,y,z;} MotionMockVector;
typedef struct {uint64_t delta_time,sampling_number;MotionMockVector acceleration,angular_velocity;uint32_t attributes;} HidSixAxisSensorState;
typedef struct {bool connected,handheld,active;uint32_t attributes;} PadState;
static inline bool padIsConnected(const PadState*p){return p->connected;}
static inline bool padIsHandheld(const PadState*p){return p->handheld;}
static inline bool padIsNpadActive(const PadState*p,HidNpadIdType id){(void)id;return p->active;}
static inline uint32_t padGetAttributes(const PadState*p){return p->attributes;}
uint32_t hidGetNpadStyleSet(HidNpadIdType id);
Result hidGetSixAxisSensorHandles(HidSixAxisSensorHandle*,int,HidNpadIdType,HidNpadStyleTag);
Result hidStartSixAxisSensor(HidSixAxisSensorHandle h);
Result hidStopSixAxisSensor(HidSixAxisSensorHandle h);
size_t hidGetSixAxisSensorStates(HidSixAxisSensorHandle,HidSixAxisSensorState*,size_t);
#define R_FAILED(x) ((x)!=0)
#endif
