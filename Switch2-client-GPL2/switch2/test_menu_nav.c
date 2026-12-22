// SPDX-License-Identifier: GPL-2.0-only
#include "menu_nav.h"
#include "ui.h"
#include <assert.h>
#include <stdio.h>
#define STEP(x,y,t,dx_,dy_) do { MenuMove m=menu_nav_update(&s,x,y,t);assert(m.dx==(dx_)&&m.dy==(dy_)); }while(0)
int main(void){
    MenuNav s={0};
    STEP(32767,0,0,0,0); // entry with stick held does not jump
    STEP(1000,-1000,10,0,0);
    STEP(14499,0,20,0,0);
    STEP(14500,0,30,1,0);
    STEP(10000,0,379,0,0); // holds despite dropping below engage threshold
    STEP(10000,0,380,1,0);
    STEP(10000,0,504,0,0);
    STEP(10000,0,505,1,0);
    STEP(8999,0,510,0,0);
    STEP(12000,0,520,0,0); // hysteresis suppresses drift
    STEP(-17000,0,530,-1,0);
    STEP(17000,0,540,1,0); // instant reversal
    STEP(16000,17000,550,0,0); // diagonal jitter locks axis
    STEP(16000,28000,560,0,-1); // clear stronger axis moves up immediately
    STEP(0,-23000,570,0,1); // down
    STEP(0,-23000,2000,0,1); // no catch-up burst after long stall
    STEP(0,-23000,2001,0,0);
    menu_nav_reset(&s);
    STEP(0,-23000,2010,0,0); // require neutral after modal or gameplay
    STEP(0,0,2020,0,0);
    STEP(0,-23000,2030,0,1);
    menu_nav_reset(&s);
    STEP(0,0,UINT32_MAX-400,0,0);
    STEP(22000,0,UINT32_MAX-200,1,0);
    STEP(22000,0,148,0,0);
    STEP(22000,0,149,1,0); // uint32 time rollover
    // Combined menu sources: held across entry requires neutral, repeat
    // occurs at the same rate as analogue, no duplicate/double input.
    MenuControls c={0};
#define DIGITAL(x,y,l,r,u,d,t,dx_,dy_) do { MenuMove m=menu_controls_update(&c,x,y,l,r,u,d,t);assert(m.dx==(dx_)&&m.dy==(dy_)); }while(0)
    DIGITAL(0,0,0,1,0,0,0,0,0);
    DIGITAL(0,0,0,0,0,0,1,0,0);
    DIGITAL(0,0,0,1,0,0,10,1,0);
    DIGITAL(-32767,0,0,1,0,0,359,0,0);
    DIGITAL(-32767,0,0,1,0,0,360,1,0);
    DIGITAL(-32767,0,0,1,0,0,485,1,0);
    DIGITAL(-32767,0,0,0,0,0,490,0,0);
    DIGITAL(0,0,0,0,0,0,500,0,0);
    DIGITAL(-32767,0,0,0,0,0,501,-1,0);
    DIGITAL(-32767,0,0,0,1,0,502,0,-1);
    DIGITAL(-32767,0,0,0,1,0,4000,0,-1);
    DIGITAL(-32767,0,0,0,1,0,4001,0,0);
    menu_controls_reset(&c);
    DIGITAL(0,0,0,0,1,0,4002,0,0);
    DIGITAL(0,0,0,0,0,0,4003,0,0);
    DIGITAL(0,0,1,0,0,0,4004,-1,0);
    // Every visible home/setup action is reachable by D-pad/analog.
    unsigned f=0,seen=0;
    for(unsigned b=0;b<UI_BACKEND_COUNT;b++)for(unsigned page=0;page<=UI_QOL;page++){
        UiState u={.page=page,.backend=b};
        unsigned n=ui_action_count(&u); assert(n>0&&n<=8);
        seen=1;for(unsigned r=0;r<n;r++)for(unsigned i=0;i<n;i++)if(seen&(1u<<i)){
          assert(ui_select_action(&u,i)!=UI_ACTION_NONE);
          seen|=1u<<ui_move_focus(&u,i,1,0);seen|=1u<<ui_move_focus(&u,i,-1,0);
          seen|=1u<<ui_move_focus(&u,i,0,1);seen|=1u<<ui_move_focus(&u,i,0,-1);
        }
        assert(seen==(1u<<n)-1);
        if(page==UI_HOME)for(unsigned i=0;i<n;i++){
          UiAction x=ui_select_action(&u,i);assert(x!=UI_ACTION_ADDRESS&&x!=UI_ACTION_FILTER&&x!=UI_ACTION_PREV_REGION&&x!=UI_ACTION_STATUS);
        }
    }
    // Initial pairing focus A = Heart; all symbols reachable by left stick.
    f=1;assert(menu_pair_move(f,(MenuMove){.dx=-1})==0);
    seen=0;for(unsigned i=0;i<4;i++){seen|=1u<<f;f=menu_pair_move(f,(MenuMove){.dx=1});}
    assert(f==1&&seen==15);
    assert(menu_pair_move(0,(MenuMove){.dy=-1})==3);
    puts("PASS: dead zone, hysteresis, repeat, rollover, modal guard, contextual home/setup and 4 pairing targets");
}
