/* SPDX-License-Identifier: GPL-2.0-only */
#include "ui.h"
#include "ui_font_data.h"
#include <math.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>

typedef struct { uint8_t *p; uint32_t stride; } Surface;
#define WHITE 0xffffffu
#define BLUE 0x008ec9u
#define BLUE_DARK 0x006a99u
#define BLUE_PALE 0xe7f7ffu
#define TEXT 0x263e50u
#define MUTED 0x5d7586u
#define BORDER 0xc3dce8u
#define GREEN 0x299774u
#define AMBER 0xa96028u

static void blend(Surface *s,int x,int y,uint32_t col,int a) {
    if((unsigned)x>=UI_WIDTH || (unsigned)y>=UI_HEIGHT || a<=0)return;
    uint8_t *p=s->p+(size_t)y*s->stride+x*4;
    int r=(col>>16)&255,g=(col>>8)&255,b=col&255;
    if(a>=255){p[0]=r;p[1]=g;p[2]=b;}
    else{p[0]=(p[0]*(255-a)+r*a+127)/255;p[1]=(p[1]*(255-a)+g*a+127)/255;p[2]=(p[2]*(255-a)+b*a+127)/255;}
    p[3]=255;
}
static void span(Surface *s,int x0,int x1,int y,uint32_t c) {
    if(y<0||y>=UI_HEIGHT)return;
    if(x0<0)x0=0;
    if(x1>UI_WIDTH)x1=UI_WIDTH;
    uint8_t *p=s->p+(size_t)y*s->stride+x0*4;
    for(int x=x0;x<x1;x++,p+=4){p[0]=(c>>16)&255;p[1]=(c>>8)&255;p[2]=c&255;p[3]=255;}
}
static uint32_t mix(uint32_t a,uint32_t b,int t){
    return (((((a>>16)&255)*(255-t)+((b>>16)&255)*t)/255)<<16)|
           (((((a>>8)&255)*(255-t)+((b>>8)&255)*t)/255)<<8)|
           (((a&255)*(255-t)+(b&255)*t)/255);
}
static void rounded(Surface*s,int x,int y,int w,int h,int r,uint32_t c){
    if(w<=0||h<=0)return;
    if(r>h/2)r=h/2;
    if(r>w/2)r=w/2;
    for(int j=0;j<h;j++){
        float yy=j+.5f;
        int inset=0;float extra=0;
        if(r>0&&(yy<r||yy>h-r)){float dy=yy<r?r-yy:yy-(h-r);float e=r-sqrtf(r*r-dy*dy);inset=(int)ceilf(e);extra=inset-e;}
        span(s,x+inset,x+w-inset,y+j,c);
        if(extra>0){blend(s,x+inset-1,y+j,c,(int)(extra*255));blend(s,x+w-inset,y+j,c,(int)(extra*255));}
    }
}
static void disk(Surface*s,float cx,float cy,float r,uint32_t c){
    for(int y=(int)floorf(cy-r-1);y<=(int)ceilf(cy+r+1);y++)for(int x=(int)floorf(cx-r-1);x<=(int)ceilf(cx+r+1);x++){
        float d=r+.5f-hypotf(x+.5f-cx,y+.5f-cy);
        if(d>0)blend(s,x,y,c,d>=1?255:(int)(d*255));
    }
}
static void line(Surface*s,float x0,float y0,float x1,float y1,float thickness,uint32_t c){
    float dx=x1-x0,dy=y1-y0,len=dx*dx+dy*dy,r=thickness*.5f;
    for(int y=(int)floorf(fminf(y0,y1)-r-1);y<=(int)ceilf(fmaxf(y0,y1)+r+1);y++)for(int x=(int)floorf(fminf(x0,x1)-r-1);x<=(int)ceilf(fmaxf(x0,x1)+r+1);x++){
        float a=len>0?((x+.5f-x0)*dx+(y+.5f-y0)*dy)/len:0;
        if(a<0)a=0;
        if(a>1)a=1;
        float d=r+.5f-hypotf(x+.5f-x0-a*dx,y+.5f-y0-a*dy);
        if(d>0)blend(s,x,y,c,d>=1?255:(int)(d*255));
    }
}
static void arc(Surface*s,float cx,float cy,float r,float a0,float a1,float thickness,uint32_t c){
    for(int i=1;i<=16;i++){
        float a=a0+(a1-a0)*(i-1)/16,b=a0+(a1-a0)*i/16;
        line(s,cx+r*cosf(a),cy+r*sinf(a),cx+r*cosf(b),cy+r*sinf(b),thickness,c);
    }
}
static int measure(const char *str,int size,bool bold){
    const UiGlyph *g=bold?glyph_bold:glyph_reg;int n=0;
    for(;*str;str++){unsigned c=(unsigned char)*str;if(c<32||c>126)c='?';n+=g[c-32].adv;}
    return (n*size+1536)/3072;
}
static void text(Surface*s,int x,int baseline,const char*str,int size,bool bold,uint32_t col){
    const UiGlyph *glyphs=bold?glyph_bold:glyph_reg;const uint8_t *data=bold?pixels_bold:pixels_reg;
    float sc=size/48.0f, pen=x;
    for(;*str;str++){
        unsigned ch=(unsigned char)*str;if(ch<32||ch>126)ch='?';
        UiGlyph g=glyphs[ch-32];float gx=pen+g.x*sc, gy=baseline+g.y*sc;
        if(g.w&&g.h){
            int xs=(int)floorf(gx),ys=(int)floorf(gy),xe=(int)ceilf(gx+g.w*sc),ye=(int)ceilf(gy+g.h*sc);
            for(int y=ys;y<ye;y++){
                float sy=(y+.5f-gy)/sc-.5f;int y0=(int)floorf(sy);float fy=sy-y0;
                for(int q=xs;q<xe;q++){
                    float sx=(q+.5f-gx)/sc-.5f;int x0=(int)floorf(sx);float fx=sx-x0;
                    float a=0;
                    for(int j=0;j<2;j++)for(int i=0;i<2;i++)if(x0+i>=0&&x0+i<g.w&&y0+j>=0&&y0+j<g.h)
                        a+=data[g.off+(y0+j)*g.w+x0+i]*(i?fx:1-fx)*(j?fy:1-fy);
                    blend(s,q,y,col,(int)(a+.5f));
                }
            }
        }
        pen+=g.adv*sc/64;
    }
}
static void centered(Surface*s,int x,int baseline,const char*str,int size,bool bold,uint32_t c){
    text(s,x-measure(str,size,bold)/2,baseline,str,size,bold,c);
}
static void wrapped(Surface*s,int x,int baseline,int width,const char*str,int size,uint32_t col,unsigned max_lines){
    if(!str)return;
    while(*str&&max_lines--){
        char row[256];unsigned len=0,last=0;
        while(str[len] && len<sizeof(row)-1){
            row[len]=str[len];row[len+1]=0;
            if(measure(row,size,false)>width)break;
            if(str[len]==' ')last=len;
            len++;
        }
        if(str[len] && last)len=last;
        if(!len)len=1;
        row[len]=0;text(s,x,baseline,row,size,false,col);
        str+=len;while(*str==' ')str++;
        baseline+=size+5;
    }
}
static void gamepad_icon(Surface*s,int cx,int cy,int k,uint32_t col,uint32_t backing){
    int x=cx-k/2,y=cy-k*27/100,h=k*54/100;
    rounded(s,x,y,k,h,k*15/100,col);rounded(s,x+3,y+3,k-6,h-6,k*13/100,backing);
    int w=k*52/100;
    rounded(s,cx-w/2,y+k*10/100,w,h-k*20/100,3,col);
    rounded(s,cx-w/2+3,y+k*10/100+3,w-6,h-k*20/100-6,2,backing);
    disk(s,x+k*.13f,y+h*.32f,k*.050f,col);disk(s,x+k*.87f,y+h*.32f,k*.050f,col);
    line(s,x+k*.09f,y+h*.69f,x+k*.17f,y+h*.69f,k*.033f,col);
    line(s,x+k*.13f,y+h*.61f,x+k*.13f,y+h*.77f,k*.033f,col);
    disk(s,x+k*.83f,y+h*.68f,k*.023f,col);disk(s,x+k*.91f,y+h*.68f,k*.023f,col);
    disk(s,x+k*.87f,y+h*.60f,k*.023f,col);disk(s,x+k*.87f,y+h*.76f,k*.023f,col);
}
static void wifi_icon(Surface*s,float cx,float cy,uint32_t c){
    for(int i=1;i<=3;i++)arc(s,cx,cy,8*i,-2.36f,-.78f,3.8f,c);
    disk(s,cx,cy-1,2.7,c);
}
static void backend_icon(Surface*s,UiBackend b,int x,int y){
    rounded(s,x,y,98,98,22,BLUE_PALE);
    if(b==UI_BACKEND_NATIVE){
        gamepad_icon(s,x+49,y+64,68,BLUE_DARK,BLUE_PALE);
        wifi_icon(s,x+49,y+39,BLUE_DARK);
    }else if(b==UI_BACKEND_LAN){
        rounded(s,x+13,y+20,37,48,8,BLUE_DARK);
        rounded(s,x+17,y+24,29,39,5,BLUE_PALE);
        line(s,x+22,y+34,x+41,y+34,3,BLUE_DARK);disk(s,x+31,y+57,3,BLUE_DARK);
        gamepad_icon(s,x+73,y+63,38,BLUE_DARK,BLUE_PALE);
        wifi_icon(s,x+72,y+41,BLUE_DARK);
    }else{
        rounded(s,x+15,y+20,68,40,5,BLUE_DARK);
        rounded(s,x+19,y+24,60,32,3,BLUE_PALE);
        line(s,x+49,y+60,x+49,y+72,5,BLUE_DARK);
        line(s,x+30,y+73,x+68,y+73,5,BLUE_DARK);
    }
}
const char*ui_backend_name(UiBackend b){
    static const char *names[]={"Direct GamePad","Wii U over LAN","Vanilla Pipe","Cemu"};
    return (unsigned)b<UI_BACKEND_COUNT?names[b]:"Unknown";
}

static void action_button(Surface*s,int x,int y,int w,int h,const char*key,const char*caption,bool primary,bool enabled){
    uint32_t bg=primary?(enabled?BLUE:0x9ebdce):(enabled?WHITE:0xf0f6f9);
    uint32_t fg=primary?WHITE:(enabled?BLUE_DARK:0x899daa);
    rounded(s,x,y+4,w,h,14,0xd4e5ef);
    rounded(s,x,y,w,h,14,primary?bg:BORDER);
    if(!primary)rounded(s,x+1,y+1,w-2,h-2,13,bg);
    int r=17;disk(s,x+32,y+h/2,r,primary?0x65bde3:BLUE_PALE);
    centered(s,x+32,y+h/2+7,key,24,true,fg);
    text(s,x+61,y+h/2+9,caption,26,true,fg);
}
/* Original Wii U-inspired frosted glass style. No Nintendo graphics. */
#define MINT 0xdfece6u
#define GLASS 0xf6faf7u
#define ORANGE 0xf88a24u
static void background(Surface*s){
    /* Quiet mint / pearl gradient with soft diffuse color blooms. */
    for(int y=0;y<UI_HEIGHT;y++){
        for(int x=0;x<UI_WIDTH;x++){
            float xx=x/1280.f,yy=y/720.f;
            const float dx=xx-.16f,dy=yy-.18f;
            float spot=1.0f-fminf(1.f,(dx*dx+dy*dy)*2.1f);
            float pearl=.30f+.48f*spot+.18f*yy;
            uint32_t c=mix(0xcfded8,0xfcfdf8,(int)(pearl*255));
            uint8_t *p=s->p+(size_t)y*s->stride+x*4;
            p[0]=c>>16;p[1]=c>>8;p[2]=c;p[3]=255;
        }
    }
    rounded(s,8,7,1264,706,21,0xa5afaau);
    rounded(s,10,9,1260,702,19,0xf5f8f3u);
    /* Restore gradient interior, leaving a polished outer frame. */
    for(int y=16;y<704;y++)for(int x=17;x<1263;x++){
        float xx=x/1280.f,yy=y/720.f,dx=xx-.15f,dy=yy-.20f;
        float spot=1.0f-fminf(1.f,(dx*dx+dy*dy)*1.8f);
        uint32_t c=mix(0xcbded8,0xf9fcf6,(int)((.34f+.47f*spot+.10f*yy)*255));
        uint8_t *p=s->p+(size_t)y*s->stride+x*4;p[0]=c>>16;p[1]=c>>8;p[2]=c;p[3]=255;
    }
}
static void glass(Surface*s,int x,int y,int w,int h,int rad,bool selected){
    rounded(s,x+2,y+5,w,h,rad,0xb9c9c1);
    rounded(s,x,y,w,h,rad,0xaac0b9);
    rounded(s,x+1,y+1,w-2,h-2,rad-1,0xf5fbf7);
    rounded(s,x+4,y+4,w-8,h-8,rad-4,0xdbe9e3);
    /* inset refractive gradient; maintain glossy rounded edges */
    for(int row=0;row<h-16;row++){
        float v=row/(float)(h-16);
        uint32_t c=mix(0xfafdfb,0xd5e6e1,(int)(v*185+20));
        int top=y+8+row;
        int inset=(row<10)?10-row:(row>h-27?row-(h-27):0);
        span(s,x+8+inset,x+w-8-inset,top,c);
    }
    line(s,x+rad,y+7,x+w-rad,y+7,2,WHITE);
    if(selected){
        /* Orange Wii U Menu-style focus border, separate from active mode. */
        const int W=w+16,H=h+16,R=rad+7;
        rounded(s,x-8,y-8,W,H,R,WHITE);
        rounded(s,x-6,y-6,W-4,H-4,R-2,ORANGE);
        rounded(s,x-2,y-2,w+4,h+4,rad+2,WHITE);
        rounded(s,x,y,w,h,rad,0xe6f1ec);
        rounded(s,x+3,y+3,w-6,h-6,rad-3,0xf7fbf9);
        rounded(s,x+7,y+7,w-14,h-14,rad-7,0xddebe6);
        for(int row=8;row<h-8;row++){
            float v=(row-8)/(float)(h-16);
            int inset=row<18?18-row:(row>h-18?row-(h-18):0);
            span(s,x+8+inset,x+w-8-inset,y+row,mix(0xfafff9,0xcbded8,(int)(v*155+20)));
        }
        line(s,x+rad,y+7,x+w-rad,y+7,2,WHITE);
    }
}
static void icon_gear(Surface*s,int cx,int cy,uint32_t col){
    for(int i=0;i<8;i++){
        float a=6.283185f*i/8.f;
        line(s,cx+cosf(a)*23,cy+sinf(a)*23,cx+cosf(a)*34,cy+sinf(a)*34,12,col);
    }
    disk(s,cx,cy,26,col);disk(s,cx,cy,11,0xf3f8f4);
}
static void grid_icon(Surface*s,unsigned id,int cx,int cy){
    const uint32_t aqua=0x06a5b1,green=0x6da927,purple=0xb44b99,gray=0x789187,amber=0xebad26,navy=0x057acf;
    if(id==0){
        gamepad_icon(s,cx,cy+12,80,aqua,0xf2f9f4);
        wifi_icon(s,cx,cy-18,aqua);
    }else if(id==1){
        rounded(s,cx-40,cy-28,32,55,7,navy);rounded(s,cx-36,cy-24,24,46,5,0xf7fffc);
        line(s,cx-31,cy-14,cx-18,cy-14,3,navy);disk(s,cx-24,cy+15,3,navy);
        gamepad_icon(s,cx+23,cy+17,53,navy,0xf9fcf9);wifi_icon(s,cx+22,cy-1,navy);
    }else if(id==2){
        rounded(s,cx-34,cy-27,68,43,6,gray);rounded(s,cx-30,cy-23,60,35,3,0xf3f8f4);
        line(s,cx,cy+17,cx,cy+28,7,gray);line(s,cx-21,cy+29,cx+21,cy+29,6,gray);
    }else if(id==10){
        rounded(s,cx-34,cy-30,68,41,5,navy);rounded(s,cx-30,cy-26,60,33,3,0xf3f8f4);
        gamepad_icon(s,cx,cy+21,53,navy,0xf3f8f4);
    }else if(id==3){
        disk(s,cx-9,cy,24,purple);disk(s,cx-9,cy,15,0xf4faf4);
        disk(s,cx+13,cy,24,purple);disk(s,cx+13,cy,15,0xf4faf4);
        line(s,cx-4,cy,cx+9,cy,7,purple);
    }else if(id==4){
        disk(s,cx,cy,34,green);disk(s,cx,cy-1,29,0x8bc342);
        for(int i=-17;i<=17;i++){int w=(17-abs(i))*39/34;span(s,cx-7,cx-7+w+2,cy+i,WHITE);}
        /* The triangle is intentionally drawn right-facing for launch. */
    }else if(id==5){
        rounded(s,cx-37,cy-25,74,50,5,aqua);rounded(s,cx-31,cy-18,62,26,4,0xf3fbfc);
        disk(s,cx-18,cy-5,3,aqua);disk(s,cx,cy-5,3,aqua);disk(s,cx+18,cy-5,3,aqua);
        line(s,cx-23,cy+17,cx+23,cy+17,3,WHITE);
    }else if(id==6||id==7){
        disk(s,cx,cy,29,navy);arc(s,cx,cy,19,0,6.283f,2,WHITE);
        line(s,cx-27,cy,cx+27,cy,2,WHITE);arc(s,cx,cy,28,-2.62,-.52,2,WHITE);
        arc(s,cx,cy,28,.52,2.62,2,WHITE);
        int q=id==6?-1:1;
        line(s,cx+q*13,cy+21,cx-q*2,cy+35,5,WHITE);line(s,cx-q*2,cy+35,cx-q*2,cy+29,5,WHITE);
    }else if(id==8){
        icon_gear(s,cx,cy,amber);
    }else{
        rounded(s,cx-33,cy-29,66,58,8,0xe87523);
        rounded(s,cx-27,cy-22,53,44,5,0xfffcf8);
        line(s,cx-13,cy,cx+13,cy,5,0xe87523);
        line(s,cx+5,cy-10,cx+16,cy,5,0xe87523);line(s,cx+16,cy,cx+5,cy+10,5,0xe87523);
    }
}
typedef struct { int x,y,w,h; } UiRect;
typedef struct { UiRect r; UiAction action; unsigned row; } UiItem;
static unsigned items(const UiState*u,UiItem *out){
    if(!u)return 0;
    unsigned n=0;
#define ITEM(x,y,w,h,a,row_) do{out[n++]=(UiItem){{x,y,w,h},a,row_};}while(0)
    if(u->page==UI_HOME){
        ITEM(55,130,168,168,UI_ACTION_NATIVE,0);ITEM(226,130,168,168,UI_ACTION_LAN,0);
        ITEM(397,130,168,168,UI_ACTION_PIPE,0);ITEM(568,130,168,168,UI_ACTION_CEMU,0);
        ITEM(766,99,212,214,UI_ACTION_SETUP,0);ITEM(1000,99,227,214,UI_ACTION_CONNECT,0);
        ITEM(1060,392,167,68,UI_ACTION_EXIT,1);
    }else if(u->page==UI_SETUP){
        if(u->backend==UI_BACKEND_NATIVE||u->backend==UI_BACKEND_PIPE){
            ITEM(76,156,244,76,UI_ACTION_PREV_REGION,0);ITEM(960,156,244,76,UI_ACTION_NEXT_REGION,0);
            if(u->backend==UI_BACKEND_PIPE){ITEM(76,258,550,86,UI_ACTION_ADDRESS,1);ITEM(654,258,550,86,UI_ACTION_PAIR,1);ITEM(76,370,550,86,UI_ACTION_QOL,2);ITEM(654,370,550,86,UI_ACTION_STATUS,2);}
            else{ITEM(76,258,550,86,UI_ACTION_STATUS,1);ITEM(654,258,550,86,UI_ACTION_DIAGNOSTICS,1);}
        }else{
            ITEM(76,156,1128,86,UI_ACTION_ADDRESS,0);
            ITEM(76,268,550,86,UI_ACTION_QOL,1);ITEM(654,268,550,86,UI_ACTION_STATS,1);
            ITEM(76,380,1128,86,UI_ACTION_STATUS,2);
        }
        ITEM(470,517,340,66,UI_ACTION_CANCEL,3);
    }else if(u->page==UI_QOL){
        ITEM(76,156,550,86,UI_ACTION_FILTER,0);ITEM(654,156,550,86,UI_ACTION_FRAME_LIMIT,0);
        ITEM(76,268,550,86,UI_ACTION_VOLUME,1);ITEM(654,268,550,86,UI_ACTION_MENU_MUSIC,1);
        ITEM(76,410,550,86,UI_ACTION_QOL_RESET,2);ITEM(654,410,550,86,UI_ACTION_CANCEL,2);
    }
#undef ITEM
    return n;
}
unsigned ui_action_count(const UiState*u){UiItem a[10];return items(u,a);}
UiAction ui_select_action(const UiState*u,unsigned i){UiItem a[10];unsigned n=items(u,a);return i<n?a[i].action:UI_ACTION_NONE;}
unsigned ui_move_focus(const UiState*u,unsigned f,int dx,int dy){
    UiItem a[10];unsigned n=items(u,a);if(!n)return 0;if(f>=n)f=0;
    unsigned lo=f,hi=f;while(lo&&a[lo-1].row==a[f].row)lo--;while(hi+1<n&&a[hi+1].row==a[f].row)hi++;
    if(dx<0)return f==lo?hi:f-1;
    if(dx>0)return f==hi?lo:f+1;
    if(dy){
        unsigned target=dy<0?(lo?lo-1:n-1):(hi+1<n?hi+1:0);
        unsigned row=a[target].row,best=target;int d=99999,x=a[f].r.x+a[f].r.w/2;
        for(unsigned i=0;i<n;i++)if(a[i].row==row){int q=abs(x-a[i].r.x-a[i].r.w/2);if(q<d){d=q;best=i;}}
        return best;
    }
    return f;
}
static void header(Surface*s,const UiState*u){
    text(s,42,49,"Vanilla",38,true,0x4c6768);
    text(s,176,49,"Wii U GamePad",24,false,0x75837d);
    char addr[32];
    if(u->network_ready&&u->local_ip&&*u->local_ip)
        snprintf(addr,sizeof addr,"Switch IP: %s",u->local_ip);
    else snprintf(addr,sizeof addr,"Network unavailable");
    int w=measure(addr,22,false);
    disk(s,1225-w-16,38,6,u->network_ready?GREEN:AMBER);
    text(s,1225-w,45,addr,22,false,0x64756e);
}
static void footer(Surface*s,const UiState*u){
    if(u->page==UI_HOME){
        line(s,48,642,1232,642,1,0xc0d0c8);
        centered(s,640,674,"Left stick / D-pad: move    A: select    Touch: tap",22,false,0x566e65);
        centered(s,640,700,u->stats_enabled?"X / Y: setup    + : exit    ZL: stats ON":"X / Y: setup    + : exit    ZL: stats OFF",20,false,0x72817a);
    }else{
        glass(s,42,628,48,48,10,false);disk(s,66,652,17,0xe87523);centered(s,66,659,"B",24,true,WHITE);
        text(s,99,660,"Back / Cancel",23,true,0x526e68);
        if(u->page==UI_SETUP||u->page==UI_QOL)centered(s,740,659,"Left stick / D-pad: move    A: select    Touch: tap",22,false,0x526e68);
        else if(u->page==UI_PAIR_SYMBOLS)centered(s,718,659,"Left stick / D-pad: move    A: choose",22,false,0x526e68);
        else text(s,916,660,"Vanilla for Switch 2",20,false,0x70827a);
    }
}
static void plain_control(Surface *s,UiRect r,const char*caption,bool focused){
    if(focused){
        rounded(s,r.x-3,r.y-3,r.w+6,r.h+6,15,ORANGE);
        rounded(s,r.x,r.y,r.w,r.h,12,WHITE);
    }else{
        rounded(s,r.x,r.y,r.w,r.h,12,0xcfdfd8);
        rounded(s,r.x+1,r.y+1,r.w-2,r.h-2,11,0xf5faf7);
    }
    centered(s,r.x+r.w/2,r.y+42,caption,24,true,0x536861);
}
static const char *action_label(const UiState*u,UiAction a,char *buf,size_t cap){
    if(a>=UI_ACTION_NATIVE&&a<=UI_ACTION_CEMU){
        static const char *names[]={"Direct radio","Wii U LAN","Vanilla Pipe","Cemu"};
        unsigned b=(unsigned)(a-UI_ACTION_NATIVE);
        snprintf(buf,cap,"%s%s",names[b],u->backend==b?" (selected)":"");return buf;
    }
    switch(a){
    case UI_ACTION_PAIR_PAGE:return u->page==UI_HOME?"Pair":u->backend==UI_BACKEND_PIPE?"Pair Wii U first":"Pair / radio diagnostics";
    case UI_ACTION_CONNECT_PAGE:return "Connect";
    case UI_ACTION_PAIR:return "Pair Wii U";
    case UI_ACTION_CONNECT:return "Connect";
    case UI_ACTION_SETUP:return "Setup";
    case UI_ACTION_EXIT:return "Exit";
    case UI_ACTION_PREV_REGION:return "<  Previous";
    case UI_ACTION_NEXT_REGION:return "Next  >";
    case UI_ACTION_ADDRESS:
      snprintf(buf,cap,"%s: %s",u->backend==UI_BACKEND_CEMU?"Cemu PC IP":u->backend==UI_BACKEND_LAN?"Wii U IP":"Pipe server",u->address_set&&u->address?u->address:"Not set");return buf;
    case UI_ACTION_QOL:return "Video & Audio";
    case UI_ACTION_FILTER:snprintf(buf,cap,"Filter: %s",qol_filter_name(u->qol.filter));return buf;
    case UI_ACTION_FRAME_LIMIT:snprintf(buf,cap,"Display FPS: %s",qol_fps_name(u->qol.fps));return buf;
    case UI_ACTION_VOLUME:snprintf(buf,cap,"Game volume: %u%%",u->qol.volume);return buf;
    case UI_ACTION_MENU_MUSIC:return u->qol.menu_music?"Local menu music: ON":"Local menu music: OFF";
    case UI_ACTION_QOL_RESET:return "Reset video/audio defaults";
    case UI_ACTION_STATS:return u->stats_enabled?"Stream diagnostics: ON":"Stream diagnostics: OFF";
    case UI_ACTION_STATUS:return u->backend==UI_BACKEND_NATIVE?"Radio status":"Network diagnostics";
    case UI_ACTION_DIAGNOSTICS:return "Scan for Wi-Fi candidates";
    case UI_ACTION_CANCEL:return "Back";
    default:return "";
    }
}
static void home(Surface*s,const UiState*u){
    UiItem a[10];(void)items(u,a);
    /* 3 primary cards: a grouped mode selector, pairing/setup, and Connect.
     * Blank space intentionally separates the primary actions from settings. */
    glass(s,43,99,706,214,21,false);
    text(s,59,121,"Connection mode",20,true,0x64756e);
    for(unsigned i=0;i<4;i++){
        UiRect r=a[i].r;
        bool active=i==(unsigned)u->backend;
        if(u->focus==i){
            rounded(s,r.x-2,r.y-2,r.w+4,r.h+4,16,ORANGE);
            rounded(s,r.x+1,r.y+1,r.w-2,r.h-2,13,WHITE);
        }else if(active){
            rounded(s,r.x,r.y,r.w,r.h,14,0xc0dfd6);
            rounded(s,r.x+1,r.y+1,r.w-2,r.h-2,13,0xe8f7f2);
        }
        grid_icon(s,i==3?10:i,r.x+r.w/2,r.y+63);
        centered(s,r.x+r.w/2,r.y+125,(const char*[]){"Direct","Wii U LAN","Pipe","Cemu"}[i],23,true,0x4c6762);
        if(active){
            disk(s,r.x+r.w/2-39,r.y+146,4,0x12aa9d);
            text(s,r.x+r.w/2-28,r.y+153,"Selected",19,false,0x168272);
        }
    }
    for(unsigned i=4;i<6;i++){
        UiRect r=a[i].r;
        glass(s,r.x,r.y,r.w,r.h,21,u->focus==i);
        grid_icon(s,i-1,r.x+r.w/2,r.y+83);
        const char*name=i==5?"Connect":u->backend==UI_BACKEND_LAN?"Wii U setup":u->backend==UI_BACKEND_CEMU?"Cemu setup":"Pair Wii U";
        centered(s,r.x+r.w/2,r.y+167,name,29,true,0x4c6762);
    }
    plain_control(s,a[6].r,"Exit",u->focus==6);
    char endpoint[80];
    if(u->backend==UI_BACKEND_NATIVE)
        snprintf(endpoint,sizeof endpoint,"Direct GamePad   |   Diagnostics only");
    else if(u->backend==UI_BACKEND_PIPE)
        snprintf(endpoint,sizeof endpoint,"%s   |   %s",ui_backend_name(u->backend),u->paired?"Paired":u->address_set?"Bridge set; pair Wii U":"Address not set");
    else snprintf(endpoint,sizeof endpoint,"%s   |   %s",ui_backend_name(u->backend),u->address_set?"Address configured":"Address not set");
    text(s,48,517,endpoint,29,true,0x4c6762);
    const char*av=u->availability[u->backend];
    wrapped(s,48,550,1180,av&&*av?av:(u->backend_ready[u->backend]?"Backend available":"Backend not yet available"),23,u->backend_ready[u->backend]?0x4f786f:AMBER,1);
    wrapped(s,48,584,1180,u->note?u->note:"",23,0x526e65,2);
}
static void setup_screen(Surface*s,const UiState*u){
    glass(s,43,89,1194,514,21,false);
    char title[80];snprintf(title,sizeof title,"%s setup",ui_backend_name(u->backend));
    text(s,76,132,title,32,true,0x4c6762);
    UiItem a[10];unsigned n=items(u,a);
    for(unsigned i=0;i<n;i++){
        char b[128];plain_control(s,a[i].r,action_label(u,a[i].action,b,sizeof b),u->focus==i);
    }
    if(u->backend==UI_BACKEND_NATIVE||u->backend==UI_BACKEND_PIPE){
        centered(s,640,178,"Region",18,false,0x75837d);
        centered(s,640,216,u->region?u->region:"Unknown",29,true,0x496763);
    }
    if(u->backend==UI_BACKEND_NATIVE)wrapped(s,76,399,1128,"Native authentication is not yet available. Radio scan is experimental and cannot pair a Wii U.",24,AMBER,2);
    wrapped(s,76,493,1128,u->note?u->note:"",20,0x526e65,1);
}
static void qol_screen(Surface*s,const UiState*u){
    glass(s,43,89,1194,514,21,false);
    text(s,76,132,"Video & Audio",32,true,0x4c6762);
    UiItem a[10];unsigned n=items(u,a);
    for(unsigned i=0;i<n;i++){
      char b[128];plain_control(s,a[i].r,action_label(u,a[i].action,b,sizeof b),u->focus==i);
    }
    centered(s,350,259,"Sharp / Smooth / Bilinear / Bicubic",19,false,0x64756e);
    centered(s,929,259,"Auto / 30 / 60 FPS (display only)",19,false,0x64756e);
    centered(s,350,378,"0% = mute. Does not change network audio.",18,false,0x64756e);
    centered(s,929,378,"Requires your own optional music file.",18,false,0x64756e);
    wrapped(s,76,537,1128,"Auto matches the previous behavior. Bicubic may cost more processing; input is never frame-limited.",20,0x526e65,2);
    wrapped(s,76,579,1128,u->note?u->note:"Tap a setting or press A to cycle.",18,0x64756e,1);
}
static void shape_icon(Surface*s,int k,int x,int y,uint32_t c){
    switch(k){
    case 0: // Spade
        for(int i=0;i<=19;i++){
            int w=i+1;span(s,x-w,x+w+1,y-26+i,c);
        }
        disk(s,x-9,y-4,14,c);disk(s,x+9,y-4,14,c);
        line(s,x,y+1,x,y+22,8,c);line(s,x-10,y+23,x+10,y+23,4,c);break;
    case 1: // Heart
        disk(s,x-11,y-11,13,c);disk(s,x+11,y-11,13,c);
        for(int i=0;i<=30;i++){int w=23-i*23/30;span(s,x-w,x+w+1,y-8+i,c);}break;
    case 2: // Diamond
        for(int i=-26;i<=26;i++){int w=24-abs(i)*24/26;span(s,x-w,x+w+1,y+i,c);}break;
    case 3: // Club
        disk(s,x,y-14,13,c);disk(s,x-13,y+1,13,c);disk(s,x+13,y+1,13,c);
        line(s,x,y+6,x,y+22,8,c);line(s,x-11,y+23,x+11,y+23,4,c);break;
    }
}
static void pair_screen(Surface*s,const UiState*u){
    glass(s,100,139,1080,481,22,false);
    centered(s,640,198,"Pair your Wii U",42,true,TEXT);
    centered(s,640,241,"Press SYNC twice on the Wii U console.",28,false,MUTED);
    centered(s,640,275,"Enter the four symbols displayed on the TV.",25,false,MUTED);
    unsigned div=1000;for(int i=0;i<4;i++,div/=10){
        int x=466+i*90;rounded(s,x,297,78,78,14,i<(int)u->count?BLUE_PALE:0xf0f6f9);
        if(i<(int)u->count){unsigned code=u->code;for(unsigned j=u->count;j<4;j++)code*=10;shape_icon(s,(code/div)%10,x+39,336,BLUE_DARK);}
        else centered(s,x+39,345,"-",28,false,MUTED);
    }
    static const char *keys[]={"X","","Y","R"};
    static const char *caps[]={"Spade","Heart","Diamond","Club"};
    for(int i=0;i<4;i++){
        int x=180+i*236;bool selected=u->focus==(unsigned)i;
        glass(s,x,414,212,162,20,selected);
        shape_icon(s,i,x+106,461,i==1||i==2?0x983b48:TEXT);
        const char*shortcut=selected?"A":keys[i];
        if(*shortcut){
            disk(s,x+34,533,18,BLUE_PALE);centered(s,x+34,540,shortcut,24,true,BLUE_DARK);
            text(s,x+65,541,caps[i],25,true,TEXT);
        }else centered(s,x+106,541,caps[i],25,true,TEXT);
    }
}
static void wait_screen(Surface*s,const UiState*u){
    glass(s,170,152,940,441,24,false);
    backend_icon(s,u->backend,591,190);
    centered(s,640,342,u->page==UI_PAIR_WAIT?"Pairing Wii U":u->backend==UI_BACKEND_CEMU?"Connecting to Cemu":"Connecting to Wii U",42,true,TEXT);
    centered(s,640,383,ui_backend_name(u->backend),27,false,MUTED);
    for(int i=-2;i<=2;i++)disk(s,640+i*27,421,5,i==0?BLUE:0xc2e3ef);
    wrapped(s,252,472,776,u->note?u->note:"Waiting for a response...",25,MUTED,2);
    action_button(s,490,521,300,51,"B","Cancel",false,true);
}

void ui_render(void*pixels,uint32_t stride,const UiState*u){
    if(!pixels||!u||stride<UI_WIDTH*4||u->backend<0||u->backend>=UI_BACKEND_COUNT)return;
    Surface s={(uint8_t*)pixels,stride};
    background(&s);header(&s,u);
    if(u->page==UI_HOME)home(&s,u);
    else if(u->page==UI_SETUP)setup_screen(&s,u);
    else if(u->page==UI_QOL)qol_screen(&s,u);
    else if(u->page==UI_PAIR_SYMBOLS)pair_screen(&s,u);
    else wait_screen(&s,u);
    footer(&s,u);
}
void ui_stream_stats(void *pixels,uint32_t stride,const char *one,const char *two,const char *three){
    if(!pixels||stride<UI_WIDTH*4)return;
    Surface s={(uint8_t*)pixels,stride};
    const char*lines[]={one,two,three};
    int width=470;
    for(int i=0;i<3;i++){int w=measure(lines[i]?lines[i]:"",20,false)+24;if(w>width)width=w;}
    if(width>UI_WIDTH-24)width=UI_WIDTH-24;
    // Small opaque panel; text is clipped by the normal blend bounds.
    rounded(&s,12,12,width,91,9,0x182b39);
    for(int i=0;i<3;i++)text(&s,24,36+i*27,lines[i]?lines[i]:"",20,false,0xf4fcfa);
}
static bool in(int x,int y,int xx,int yy,int w,int h){return x>=xx&&x<xx+w&&y>=yy&&y<yy+h;}
UiAction ui_hit(const UiState*u,int x,int y){
    if(!u||x<0||x>=UI_WIDTH||y<0||y>=UI_HEIGHT)return UI_ACTION_NONE;
    if(u->page==UI_HOME||u->page==UI_SETUP||u->page==UI_QOL){
        UiItem a[10];unsigned n=items(u,a);
        for(unsigned i=0;i<n;i++){UiRect r=a[i].r;if(in(x,y,r.x,r.y,r.w,r.h))return a[i].action;}
        if(u->page!=UI_HOME&&y>=622&&x<300)return UI_ACTION_CANCEL;
    }else if(u->page==UI_PAIR_SYMBOLS){
        for(int i=0;i<4;i++)if(in(x,y,180+i*236,414,212,162))return UI_ACTION_SPADE+i;
        if(y>=622&&x<300)return UI_ACTION_CANCEL;
    }else if(in(x,y,490,521,300,51)||(y>=622&&x<300))return UI_ACTION_CANCEL;
    return UI_ACTION_NONE;
}
