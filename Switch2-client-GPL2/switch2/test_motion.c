// SPDX-License-Identifier: GPL-2.0-only
#include "motion_sensor.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
int main(void)
{
    LanInput in={.buttons=0xdeadbeef,.motion_report=true};
    float a[3]={0,0,-1},g[3]={.25f,.5f,-1};
    assert(motion_convert_sample(a,g,1234567,&in));
    assert(in.motion_valid&&in.motion_report&&in.buttons==0xdeadbeef);
    assert(in.motion_time_us==1234567&&in.accel[0]==0&&in.accel[1]==-2048&&in.accel[2]==0);
    assert(in.gyro[0]==1440&&in.gyro[1]==5760&&in.gyro[2]==2880); // 90,360,180 deg/s times16
    a[0]=1;a[1]=-2;a[2]=3;g[0]=-1;g[1]=.125f;g[2]=.25f;
    assert(motion_convert_sample(a,g,1,&in));
    assert(in.accel[0]==2048&&in.accel[1]==6144&&in.accel[2]==4096);
    assert(in.gyro[0]==-5760&&in.gyro[1]==-1440&&in.gyro[2]==720);
    a[0]=20;a[1]=20;g[0]=-20;g[2]=-20;
    assert(motion_convert_sample(a,g,1,&in));
    assert(in.accel[0]==32767&&in.accel[2]==-32768&&in.gyro[0]==-32768&&in.gyro[1]==32767);
    a[0]=NAN;
    assert(!motion_convert_sample(a,g,2,&in));assert(!in.motion_valid&&!in.motion_time_us&&!in.accel[0]);
    a[0]=0;g[0]=INFINITY;
    assert(!motion_convert_sample(a,g,2,&in));assert(!in.motion_valid);
    assert(!motion_convert_sample(NULL,g,2,&in));assert(!in.motion_valid);
    assert(!motion_convert_sample(a,g,0,&in));assert(!in.motion_valid);
    puts("PASS: HID->DSU frame, units, saturation, invalid sample, timestamp");
}
