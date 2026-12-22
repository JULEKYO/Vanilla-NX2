// SPDX-License-Identifier: GPL-2.0-only
#include "motion_sensor.h"
#include <math.h>
#include <string.h>

static int16_t fixed(float f, float scale)
{
    float v=f*scale;
    return v>=32767.0f?32767:v<=-32768.0f?-32768:(int16_t)lroundf(v);
}
static void reset_motion(LanInput *out)
{
    out->motion_valid=false;
    out->motion_time_us=0;
    memset(out->accel,0,sizeof out->accel);
    memset(out->gyro,0,sizeof out->gyro);
}
bool motion_convert_sample(const float accel[3],const float gyro_rps[3],uint64_t time_us,LanInput *out)
{
    if(!out)return false;
    reset_motion(out);
    if(!accel||!gyro_rps||!time_us)return false;
    for(unsigned i=0;i<3;i++){
        /* Impossible ranges indicate corrupted/uninitialized samples. */
        if(!isfinite(accel[i])||!isfinite(gyro_rps[i])||
           fabsf(accel[i])>100.0f||fabsf(gyro_rps[i])>100.0f)return false;
    }
    /* Inverse of DSU -> Switch mapping used by Eden:
       accel=(x,-z,y), gyro=(pitch,roll,-yaw). Native flat gravity
       (0,0,-1) therefore becomes DSU (0,-1,0). Native angular
       velocity is revolutions/s, not accumulated rotation or rad/s. */
    out->accel[0]=fixed(accel[0],2048.0f);
    out->accel[1]=fixed(accel[2],2048.0f);
    out->accel[2]=fixed(-accel[1],2048.0f);
    out->gyro[0]=fixed(gyro_rps[0],360.0f*16.0f);
    out->gyro[1]=fixed(-gyro_rps[2],360.0f*16.0f);
    out->gyro[2]=fixed(gyro_rps[1],360.0f*16.0f);
    out->motion_valid=true;
    out->motion_time_us=time_us;
    return true;
}

#if defined(__SWITCH__)
#define RETRY_US 500000ULL
#define STALE_US 100000ULL
typedef struct {
    HidNpadIdType id;
    HidNpadStyleTag style;
    unsigned right; /* JoyDual handle index (0 left,1 right) */
} Source;
static Source current;
static HidSixAxisSensorHandle handle;
static bool selected,started,baseline,last_valid;
static uint64_t next_attempt,last_number,last_fresh;
static LanInput cached;

static bool equal(Source a,Source b)
{
    return a.id==b.id&&a.style==b.style&&a.right==b.right;
}
static bool source(const PadState *pad,Source *out)
{
    if(!pad||!padIsConnected(pad))return false;
    if(padIsHandheld(pad)){
        *out=(Source){HidNpadIdType_Handheld,HidNpadStyleTag_NpadHandheld,0};
        return true;
    }
    if(!padIsNpadActive(pad,HidNpadIdType_No1))return false;
    const HidNpadIdType id=HidNpadIdType_No1;
    const uint32_t style=hidGetNpadStyleSet(id);
    if(style&HidNpadStyleTag_NpadFullKey){
        *out=(Source){id,HidNpadStyleTag_NpadFullKey,0};return true;
    }
    if(style&HidNpadStyleTag_NpadJoyDual){
        /* Right is preferred consistently; use left if only left remains. */
        const uint32_t attrs=padGetAttributes(pad);
        if(!(attrs&(HidNpadAttribute_IsLeftConnected|HidNpadAttribute_IsRightConnected)))return false;
        *out=(Source){id,HidNpadStyleTag_NpadJoyDual,(attrs&HidNpadAttribute_IsRightConnected)?1u:0u};
        return true;
    }
    if(style&HidNpadStyleTag_NpadJoyLeft){
        *out=(Source){id,HidNpadStyleTag_NpadJoyLeft,0};return true;
    }
    if(style&HidNpadStyleTag_NpadJoyRight){
        *out=(Source){id,HidNpadStyleTag_NpadJoyRight,0};return true;
    }
    return false;
}
static void clear_sample(void)
{
    baseline=last_valid=false;
    last_number=last_fresh=0;
    reset_motion(&cached);
}
void motion_sensor_stop(void)
{
    if(started)(void)hidStopSixAxisSensor(handle);
    started=selected=false;
    next_attempt=0;
    clear_sample();
}
static bool activate(Source src,uint64_t now_us)
{
    if(!selected||!equal(current,src)){
        motion_sensor_stop();
        selected=true;
        current=src;
    }
    if(started)return true;
    if(now_us<next_attempt)return false;
    next_attempt=now_us+RETRY_US;
    HidSixAxisSensorHandle h[2]={0};
    const int count=src.style==HidNpadStyleTag_NpadJoyDual?2:1;
    if(R_FAILED(hidGetSixAxisSensorHandles(h,count,src.id,src.style)))return false;
    handle=h[src.right];
    if(R_FAILED(hidStartSixAxisSensor(handle)))return false;
    started=true;
    clear_sample();
    return true;
}
void motion_sensor_read(const PadState *pad,uint64_t now_us,LanInput *out)
{
    if(!out)return;
    out->motion_report=true;
    reset_motion(out);
    Source src;
    if(!source(pad,&src)){motion_sensor_stop();return;}
    if(!activate(src,now_us))return;

    HidSixAxisSensorState state={0};
    if(hidGetSixAxisSensorStates(handle,&state,1)!=1||
       !(state.attributes&HidSixAxisSensorAttribute_IsConnected)||
       !state.delta_time){
        last_valid=false;
        return;
    }
    /* The first observation after starting can be stale shared-memory data
     * from an old session. Wait for a new hardware sampling number. */
    if(!baseline){
        baseline=true;
        last_number=state.sampling_number;
        last_fresh=now_us;
        return;
    }
    if(state.sampling_number!=last_number){
        last_number=state.sampling_number;
        last_fresh=now_us;
        const float a[]={state.acceleration.x,state.acceleration.y,state.acceleration.z};
        const float g[]={state.angular_velocity.x,state.angular_velocity.y,state.angular_velocity.z};
        last_valid=motion_convert_sample(a,g,now_us,&cached);
    }
    if(!last_valid||now_us-last_fresh>STALE_US)return;
    /* Repeated polls retain the original sample timestamp; the DSU bridge
     * will not integrate a single hardware sample as multiple measurements. */
    out->motion_time_us=cached.motion_time_us;
    out->motion_valid=true;
    memcpy(out->accel,cached.accel,sizeof out->accel);
    memcpy(out->gyro,cached.gyro,sizeof out->gyro);
}
#endif
