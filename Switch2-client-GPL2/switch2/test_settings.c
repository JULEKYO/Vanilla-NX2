// SPDX-License-Identifier: GPL-2.0-only
#define _POSIX_C_SOURCE 200809L
#include "settings.h"
#include <arpa/inet.h>
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/stat.h>
static void legacy(const char*base,int version,SavedSettings*s){
    FILE*f=fopen(base,"wb");assert(f);
    char tag[5];snprintf(tag,sizeof tag,"VNX%d",version);assert(fwrite(tag,1,4,f)==4);
    assert(fwrite(&s->server,4,1,f)==1);
    if(version>=3)assert(fwrite(&s->wiiu_server,4,1,f)==1);
    if(version>=4)assert(fwrite(&s->cemu_server,4,1,f)==1);
    assert(fputc(s->region,f)!=EOF&&fputc(s->paired,f)!=EOF);
    if(version>=3)assert(fputc(s->backend,f)!=EOF);
    assert(fwrite(&s->pairing,sizeof s->pairing,1,f)==1);
    assert(fclose(f)==0);
}
static void path(char*out,const char*base,const char*suffix){int n=snprintf(out,512,"%s%s",base,suffix);assert(n>=0&&n<512);}
static void assert_same(SavedSettings*a,SavedSettings*b){
    assert(a->server==b->server&&a->wiiu_server==b->wiiu_server&&a->cemu_server==b->cemu_server);
    assert(a->region==b->region&&a->backend==b->backend&&a->paired==b->paired&&a->sharp_filter==b->sharp_filter);
    assert(memcmp(&a->pairing,&b->pairing,sizeof a->pairing)==0);
}
int main(void){
    char dir[]="/tmp/vanilla_settings_XXXXXX";assert(mkdtemp(dir));
    char base[512],pa[512],pb[512],ta[512],tb[512];
    snprintf(base,sizeof base,"%s/vanilla-nx2.cfg",dir);
    path(pa,base,".a");path(pb,base,".b");path(ta,base,".a.tmp");path(tb,base,".b.tmp");
    SavedSettings s,l;SettingsJournal j;
    assert(settings_load(base,&s,&j)==SETTINGS_DEFAULT&&s.backend==1&&s.region==2&&s.sharp_filter&&j.slot==-1);
    // Synthetic RFC1918 addresses and arbitrary test credential bytes.
    s.server=inet_addr("192.168.10.11");s.wiiu_server=inet_addr("172.24.0.1");s.cemu_server=inet_addr("10.2.3.4");
    s.region=4;s.backend=3;s.paired=true;s.pairing.bssid.bssid[0]=0x02;
    memset(s.pairing.psk.psk,0x5a,32);s.pairing.region=4;
    for(int version=2;version<=4;version++){
        legacy(base,version,&s);
        assert(settings_load(base,&l,&j)==SETTINGS_LEGACY&&j.slot==-1);
        assert(l.server==s.server&&l.region==4&&l.paired);
        assert(l.backend==(version==2?2:3));
        assert(l.wiiu_server==(version<3?0:s.wiiu_server));
        assert(l.cemu_server==(version<4?0:s.cemu_server));
        assert(memcmp(&l.pairing,&s.pairing,sizeof s.pairing)==0);
    }
    assert(settings_save(base,&s,&j)&&j.slot==0&&j.generation==1);
    assert(settings_load(base,&l,&j)==SETTINGS_CURRENT);assert_same(&l,&s);
    SavedSettings newer=s;newer.backend=1;newer.region=2;newer.sharp_filter=false;newer.cemu_server=inet_addr("192.168.1.55");
    assert(settings_save(base,&newer,&j)&&j.slot==1&&j.generation==2);
    assert(settings_load(base,&l,&j)==SETTINGS_CURRENT);assert_same(&l,&newer);
    FILE*f=fopen(pb,"wb");assert(f);fputs("VNX5",f);fclose(f);
    f=fopen(tb,"wb");assert(f);fputs("VNX5junk",f);fclose(f);
    assert(settings_load(base,&l,&j)==SETTINGS_CURRENT&&j.slot==0);assert_same(&l,&s);
    assert(settings_save(base,&newer,&j)&&j.slot==1);
    assert(settings_load(base,&l,&j)==SETTINGS_CURRENT);assert_same(&l,&newer);
    f=fopen(pb,"r+b");assert(f);assert(fseek(f,12,SEEK_SET)==0);int c=fgetc(f);assert(c!=EOF);
    assert(fseek(f,12,SEEK_SET)==0);fputc(c^1,f);fclose(f);
    assert(settings_load(base,&l,&j)==SETTINGS_CURRENT&&j.slot==0);assert_same(&l,&s);
    // Readable active slot but temp path cannot be written.
    assert(unlink(tb)!=0);assert(mkdir(tb,0700)==0);
    assert(!settings_save(base,&newer,&j)&&j.slot==0);
    assert(settings_load(base,&l,&j)==SETTINGS_CURRENT);assert_same(&l,&s);
    assert(rmdir(tb)==0);
    SavedSettings clean=s;clean.server=inet_addr("8.8.8.8");clean.paired=false;
    assert(settings_save(base,&clean,&j));assert(settings_load(base,&l,&j)==SETTINGS_CURRENT);
    assert(!l.server&&!l.paired&&l.wiiu_server==s.wiiu_server&&l.cemu_server==s.cemu_server);
    vanilla_connection_t empty={0};assert(memcmp(&l.pairing,&empty,sizeof empty)==0);
    j.generation=UINT32_MAX-1;assert(settings_save(base,&s,&j));
    assert(settings_save(base,&newer,&j)&&j.generation==0);
    assert(settings_load(base,&l,&j)==SETTINGS_CURRENT&&j.generation==0);assert_same(&l,&newer);
    assert(unlink(pa)==0&&unlink(pb)==0);
    assert(settings_load(base,&l,&j)==SETTINGS_LEGACY);assert_same(&l,&s);
    assert(unlink(base)==0&&rmdir(dir)==0);
    puts("PASS: VNX2/3/4 migration, saved addresses/mode/pairing, torn write, CRC, failed save, generation wrap, secrets cleared");
}
