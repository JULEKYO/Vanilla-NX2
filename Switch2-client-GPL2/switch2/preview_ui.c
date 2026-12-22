/* Host-side UI renderer smoke test: writes actual RGBA output as PPM.
 * This is not a Switch/Wii U hardware screenshot. */
#include "ui.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
int main(int argc,char **argv){
    const unsigned stride=UI_WIDTH*4+32;
    unsigned char *p=malloc((size_t)stride*UI_HEIGHT);
    assert(p);memset(p,0x5a,(size_t)stride*UI_HEIGHT);
    UiState s={0};
    s.backend=UI_BACKEND_LAN;s.region="Europe";s.address="192.168.1.25";s.address_set=true;s.local_ip="192.168.1.43";s.network_ready=true;
    s.note="Choose Connect after configuring the Wii U plugins.";
    s.backend_ready[UI_BACKEND_LAN]=s.backend_ready[UI_BACKEND_PIPE]=true;
    s.availability[UI_BACKEND_NATIVE]="Experimental: native Wii U authentication unavailable; diagnostics only.";
    s.availability[UI_BACKEND_LAN]="Requires the compatible Wii U homebrew input and video plugins.";
    s.availability[UI_BACKEND_PIPE]="Requires the existing Vanilla Pipe service on a Linux bridge.";
    s.backend_ready[UI_BACKEND_CEMU]=true;s.availability[UI_BACKEND_CEMU]="PC: start Vanilla Cemu Bridge and open Separate GamePad view.";
    s.focus=1;s.sharp_filter=true;s.qol=qol_defaults(true);
    if(argc>1&&strcmp(argv[1],"pair")==0){s.page=UI_PAIR_SYMBOLS;s.count=2;s.code=13;s.backend=UI_BACKEND_PIPE;}
    else if(argc>1&&strcmp(argv[1],"wait")==0){s.page=UI_CONNECT_WAIT;s.note="Contacting the Wii U input and stream plugins...";}
    else if(argc>1&&strcmp(argv[1],"native")==0){s.backend=UI_BACKEND_NATIVE;s.focus=0;s.note="Direct radio blocked: Wii U-specific authentication not exposed.";}
    else if(argc>1&&strcmp(argv[1],"cemu")==0){s.backend=UI_BACKEND_CEMU;s.focus=3;s.note="PC = TV, Switch = GamePad.";}
    if(argc>1&&strncmp(argv[1],"setup",5)==0){s.page=UI_SETUP;s.focus=0;if(argv[1][5])s.backend=(UiBackend)(argv[1][5]-'0');}
    if(argc>1&&strncmp(argv[1],"qol",3)==0){s.page=UI_QOL;s.focus=0;s.backend=UI_BACKEND_CEMU;s.note="Tap a setting or press A to cycle.";if(argv[1][3]=='3'){s.qol.filter=QOL_BICUBIC;s.qol.fps=30;s.qol.volume=50;s.qol.menu_music=false;}}
    ui_render(p,stride,&s);
    for(unsigned y=0;y<UI_HEIGHT;y++){
        for(unsigned x=0;x<UI_WIDTH;x++)assert(p[y*stride+x*4+3]==255);
        for(unsigned x=UI_WIDTH*4;x<stride;x++)assert(p[y*stride+x]==0x5a);
    }
    if(s.page<=UI_QOL){
        unsigned n=ui_action_count(&s),seen=0;
        for(int y=0;y<UI_HEIGHT;y+=7)for(int x=0;x<UI_WIDTH;x+=7){
          UiAction a=ui_hit(&s,x,y);for(unsigned i=0;i<n;i++)if(a==ui_select_action(&s,i))seen|=1u<<i;
        }
        assert(seen==(1u<<n)-1);assert(ui_hit(&s,-1,200)==UI_ACTION_NONE);
        assert(ui_hit(&s,1178,36)==UI_ACTION_NONE);
        if(s.page!=UI_HOME)assert(ui_hit(&s,70,650)==UI_ACTION_CANCEL);
    }else if(s.page==UI_PAIR_SYMBOLS){
        for(unsigned i=0;i<4;i++)assert(ui_hit(&s,180+i*236+100,500)==UI_ACTION_SPADE+i);
    }else assert(ui_hit(&s,640,550)==UI_ACTION_CANCEL);
    printf("P6\n%d %d\n255\n",UI_WIDTH,UI_HEIGHT);
    for(unsigned y=0;y<UI_HEIGHT;y++)for(unsigned x=0;x<UI_WIDTH;x++)fwrite(p+y*stride+x*4,1,3,stdout);
    free(p);
}
