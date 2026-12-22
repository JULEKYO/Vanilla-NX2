// SPDX-License-Identifier: GPL-2.0-only
#include "motion_sensor.h"
#include <assert.h>
#include <stdio.h>
static int starts,stops,gets;
static uint32_t current_style=HidNpadStyleTag_NpadFullKey;
static bool fail_start;
static uint32_t active_handle;
static HidSixAxisSensorState sample={.delta_time=5000000,.sampling_number=100,.acceleration={0,0,-1},.angular_velocity={.1,.2,-.3},.attributes=1};
uint32_t hidGetNpadStyleSet(HidNpadIdType id){assert(id==HidNpadIdType_No1);return current_style;}
Result hidGetSixAxisSensorHandles(HidSixAxisSensorHandle *h,int n,HidNpadIdType id,HidNpadStyleTag style){
    gets++;assert(n==(style==HidNpadStyleTag_NpadJoyDual?2:1));
    if(id==HidNpadIdType_Handheld)assert(style==HidNpadStyleTag_NpadHandheld);
    for(int i=0;i<n;i++)h[i].id=(uint32_t)style*2+i;
    return 0;
}
Result hidStartSixAxisSensor(HidSixAxisSensorHandle h){starts++;if(fail_start)return 1;assert(!active_handle);active_handle=h.id;return 0;}
Result hidStopSixAxisSensor(HidSixAxisSensorHandle h){stops++;assert(active_handle==h.id);active_handle=0;return 0;}
size_t hidGetSixAxisSensorStates(HidSixAxisSensorHandle h,HidSixAxisSensorState*s,size_t n){assert(active_handle==h.id&&n==1);*s=sample;return 1;}
int main(void){
    PadState pad={.connected=true,.handheld=true,.active=true};
    LanInput in={.buttons=1};
    motion_sensor_read(&pad,1000,&in);assert(in.motion_report&&!in.motion_valid&&active_handle==4&&starts==1);
    motion_sensor_read(&pad,5000,&in);assert(!in.motion_valid);
    sample.sampling_number++;
    motion_sensor_read(&pad,10000,&in);assert(in.motion_valid&&in.motion_time_us==10000&&in.buttons==1&&in.gyro[1]==1728);
    motion_sensor_read(&pad,20000,&in);assert(in.motion_valid&&in.motion_time_us==10000);
    motion_sensor_read(&pad,200000,&in);assert(!in.motion_valid);
    sample.sampling_number++;sample.delta_time=0;
    motion_sensor_read(&pad,210000,&in);assert(!in.motion_valid);
    sample.delta_time=5000000;sample.sampling_number++;
    motion_sensor_read(&pad,220000,&in);assert(in.motion_valid);
    pad.handheld=false;current_style=HidNpadStyleTag_NpadJoyDual;pad.attributes=HidNpadAttribute_IsLeftConnected|HidNpadAttribute_IsRightConnected;
    motion_sensor_read(&pad,230000,&in);assert(stops==1&&starts==2&&active_handle==9&&!in.motion_valid);
    sample.sampling_number++;motion_sensor_read(&pad,240000,&in);assert(in.motion_valid);
    pad.attributes=HidNpadAttribute_IsLeftConnected;
    motion_sensor_read(&pad,250000,&in);assert(stops==2&&starts==3&&active_handle==8&&!in.motion_valid);
    pad.connected=false;motion_sensor_read(&pad,260000,&in);assert(stops==3&&!active_handle&&!in.motion_valid);
    motion_sensor_stop();assert(stops==3);
    pad.connected=true;fail_start=true;
    motion_sensor_read(&pad,270000,&in);int n=starts;assert(!in.motion_valid&&!active_handle);
    motion_sensor_read(&pad,300000,&in);assert(starts==n);
    fail_start=false;
    motion_sensor_read(&pad,800000,&in);assert(starts==n+1&&!in.motion_valid);
    motion_sensor_stop();assert(!active_handle&&stops==4);
    puts("PASS: HID sensor lifecycle, active JoyDual side, disconnect, stale sample, retry and stop");
}
