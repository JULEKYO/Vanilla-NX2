/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef VANILLA_SWITCH2_QOL_H
#define VANILLA_SWITCH2_QOL_H
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
#include <string.h>
typedef enum { QOL_SHARP, QOL_SMOOTH, QOL_BILINEAR, QOL_BICUBIC, QOL_FILTER_COUNT } QolFilter;
typedef enum { QOL_AUTO=0,QOL_FPS30=30,QOL_FPS60=60 } QolFps;
typedef struct { uint8_t filter,fps,volume; bool menu_music; } QolSettings;
typedef enum { QOL_CHANGE_FILTER,QOL_CHANGE_FPS,QOL_CHANGE_VOLUME,QOL_CHANGE_MENU_MUSIC,QOL_CHANGE_RESET } QolChange;
static inline QolSettings qol_defaults(bool legacy_sharp){
 return (QolSettings){.filter=legacy_sharp?QOL_SHARP:QOL_SMOOTH,.fps=QOL_AUTO,.volume=100,.menu_music=true};
}
static inline bool qol_valid(const QolSettings*s){
 return s->filter<QOL_FILTER_COUNT&&(s->fps==QOL_AUTO||s->fps==QOL_FPS30||s->fps==QOL_FPS60)&&s->volume<=100&&s->volume%25==0;
}
static inline const char *qol_filter_name(unsigned f){
 static const char *names[]={"Sharp","Smooth","Bilinear","Bicubic"};
 return f<QOL_FILTER_COUNT?names[f]:"Sharp";
}
static inline const char *qol_fps_name(unsigned fps){
 return fps==QOL_FPS30?"30 FPS":fps==QOL_FPS60?"60 FPS":"Auto";
}
static inline void qol_change(QolSettings*s,QolChange a){
 switch(a){
 case QOL_CHANGE_FILTER:s->filter=(s->filter+1u)%QOL_FILTER_COUNT;break;
 case QOL_CHANGE_FPS:s->fps=s->fps==QOL_AUTO?QOL_FPS30:s->fps==QOL_FPS30?QOL_FPS60:QOL_AUTO;break;
 case QOL_CHANGE_VOLUME:s->volume=s->volume==100?0:s->volume+25;break;
 case QOL_CHANGE_MENU_MUSIC:s->menu_music=!s->menu_music;break;
 case QOL_CHANGE_RESET:*s=qol_defaults(true);break;
 }
}
/* Input, network and reference decoding never sleep for this limiter. Only
 * actual presentation of decoded frames is gated; no queued frames are added.
 * A phase deadline and <=1.5ms early tolerance avoid aliasing with 60Hz vsync.
 * Long stalls re-anchor, never trigger catch-up bursts. */
typedef struct { uint64_t deadline; } QolPacer;
static inline uint64_t qol_period(unsigned fps){return fps==30?33333u:fps==60?16667u:0;}
static inline bool qol_frame_due(const QolPacer*p,unsigned fps,uint64_t now){
 uint64_t period=qol_period(fps);
 return !period||!p->deadline||now>=p->deadline||p->deadline-now<=1500u;
}
static inline void qol_frame_commit(QolPacer*p,unsigned fps,uint64_t started){
 uint64_t period=qol_period(fps);
 if(!period){p->deadline=0;return;}
 if(!p->deadline||(started>p->deadline&&started-p->deadline>=period))p->deadline=started+period;
 else p->deadline+=period;
}
static inline void qol_apply_volume(int16_t *samples,size_t count,unsigned volume){
 if(volume>=100)return;
 if(!volume){memset(samples,0,count*sizeof *samples);return;}
 for(size_t i=0;i<count;i++)samples[i]=(int16_t)(((int32_t)samples[i]*(int32_t)volume)/100);
}
#endif
