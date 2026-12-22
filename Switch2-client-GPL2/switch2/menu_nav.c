// SPDX-License-Identifier: GPL-2.0-only
#include "menu_nav.h"
#include <stdlib.h>
enum { ENGAGE=14500, RELEASE=9000, AXIS_MARGIN=3500,
       FIRST_REPEAT_MS=350, REPEAT_MS=125 };
void menu_nav_reset(MenuNav *s){*s=(MenuNav){0};}
static int clamp_axis(int32_t v){return v>32767?32767:v<-32768?-32768:v;}
static int magnitude(int x,int y){int ax=abs(x),ay=abs(y);return ax>=ay?ax:ay;}
static int candidate(int x,int y){
    if(magnitude(x,y)<ENGAGE)return 0;
    /* In screen coordinates positive stick Y is up. */
    return abs(x)>=abs(y)?(x<0?-1:1):(y<0?2:-2);
}
static int strength(int direction,int x,int y){
    switch(direction){case -1:return -x;case 1:return x;case -2:return y;case 2:return -y;default:return 0;}
}
static MenuMove move_for(int direction){
    return (MenuMove){.dx=direction==-1?-1:direction==1?1:0,
                      .dy=direction==-2?-1:direction==2?1:0};
}
MenuMove menu_nav_update(MenuNav *s,int32_t raw_x,int32_t raw_y,uint32_t now){
    int x=clamp_axis(raw_x),y=clamp_axis(raw_y);
    if(magnitude(x,y)<RELEASE){
        s->armed=true;s->direction=0;
        return (MenuMove){0};
    }
    if(!s->armed)return (MenuMove){0};
    int direction=candidate(x,y);
    int current=strength(s->direction,x,y);
    if(s->direction&&current>=RELEASE){
        /* Lock a diagonal to the current cardinal direction until the other
           axis is clearly stronger, so small analogue jitter cannot flip it. */
        if(!direction||strength(direction,x,y)<current+AXIS_MARGIN)
            direction=s->direction;
    }
    if(!direction){s->direction=0;return (MenuMove){0};}
    if(direction!=s->direction){
        s->direction=direction;s->next_ms=now+FIRST_REPEAT_MS;
        return move_for(direction);
    }
    /* Unsigned timestamp wraps after 49.7 days. The signed difference remains
       valid for the short repeat interval, and stalls never cause catch-up. */
    if((int32_t)(now-s->next_ms)>=0){
        s->next_ms=now+REPEAT_MS;return move_for(direction);
    }
    return (MenuMove){0};
}
void menu_controls_reset(MenuControls *s){*s=(MenuControls){0};}
MenuMove menu_controls_update(MenuControls *s,int32_t x,int32_t y,
    bool left,bool right,bool up,bool down,uint32_t now){
    bool digital=left||right||up||down;
    MenuMove d=menu_nav_update(&s->dpad,32767*((int)right-(int)left),
        32767*((int)up-(int)down),now);
    if(digital){
        menu_nav_reset(&s->stick);
        return d;
    }
    return menu_nav_update(&s->stick,x,y,now);
}
unsigned menu_pair_move(unsigned focus,MenuMove m){
    focus%=4;
    int direction=m.dx?m.dx:m.dy;
    if(direction<0)return (focus+3)%4;
    if(direction>0)return (focus+1)%4;
    return focus;
}
