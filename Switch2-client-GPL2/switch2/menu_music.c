// SPDX-License-Identifier: GPL-2.0-only
#include "menu_music.h"
#ifdef VANILLA_NO_MENU_MUSIC
bool menu_music_open(void){return false;}
size_t menu_music_read(int16_t *pcm,size_t n){(void)pcm;(void)n;return 0;}
void menu_music_close(void){}
#else
#include <opus/opusfile.h>
#include <limits.h>
extern const unsigned char vanilla_menu_opus_start[],vanilla_menu_opus_end[];
static OggOpusFile *music;
bool menu_music_open(void) {
    if(music)return true;
    int err;
    music=op_open_memory(vanilla_menu_opus_start,
        (size_t)((uintptr_t)vanilla_menu_opus_end-(uintptr_t)vanilla_menu_opus_start),&err);
    return music!=NULL;
}
size_t menu_music_read(int16_t *pcm,size_t frames) {
    if(!music||!pcm||!frames||frames>INT_MAX/2)return 0;
    size_t written=0;
    unsigned faults=0;
    while(written<frames) {
        int n=op_read_stereo(music,pcm+2*written,(int)(2*(frames-written)));
        if(n>0){written+=(size_t)n;faults=0;}
        else if(n==0){if(++faults>2||op_pcm_seek(music,0)!=0)break;}
        else if(n!=OP_HOLE||++faults>2)break;
    }
    // 65% volume. The supplied track is not modified in tempo or pitch.
    for(size_t i=0;i<2*written;i++)pcm[i]=(int16_t)((int32_t)pcm[i]*65/100);
    return written;
}
void menu_music_close(void) {
    if(music){op_free(music);music=NULL;}
}

#endif /* VANILLA_NO_MENU_MUSIC */
