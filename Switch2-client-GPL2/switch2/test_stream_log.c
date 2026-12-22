#define _POSIX_C_SOURCE 200809L
#include "stream_log.h"
#include <assert.h>
#include <stdlib.h>
#include <unistd.h>
static void verify(const char *p,const char*expected){
 FILE *f=fopen(p,"rb");assert(f);char b[128]={0};size_t n=fread(b,1,sizeof b-1,f);assert(n==strlen(expected)&&!memcmp(b,expected,n));fclose(f);
}
int main(void){
 char d[]="/tmp/vanilla-log-XXXXXX";assert(mkdtemp(d));assert(chdir(d)==0);
 size_t n=0;FILE*f=stream_log_begin("stats","prev","new","header\n",32,&n);
 assert(f&&n==7);assert(stream_log_append(f,"first\n",6,32,&n));fclose(f);
 // A WAIT-only reconnect never invokes rotation. Previous session survives.
 verify("stats","header\nfirst\n");assert(stream_log_exists("prev")==0);
 f=stream_log_begin("stats","prev","new","header\n",32,&n);
 assert(f&&stream_log_append(f,"second\n",7,32,&n));assert(!stream_log_append(f,"012345678901234567890123456789",30,32,&n));fclose(f);
 verify("prev","header\nfirst\n");verify("stats","header\nsecond\n");
 f=stream_log_begin("stats","prev","new","header\n",32,&n);
 assert(f&&stream_log_append(f,"third\n",6,32,&n));fclose(f);
 verify("prev","header\nsecond\n");verify("stats","header\nthird\n");assert(stream_log_exists("new")==0);
 // Invalid non-file destination fails without deleting good logs.
 assert(mkdir("dir",0700)==0);
 assert(!stream_log_begin("stats","dir","new","header\n",32,&n));
 verify("stats","header\nthird\n");verify("prev","header\nsecond\n");
 assert(unlink("stats")==0);assert(unlink("prev")==0);assert(rmdir("dir")==0);assert(chdir("/tmp")==0);assert(rmdir(d)==0);
 puts("PASS: WAIT reconnect preserves session, two successful rotations, byte cap, failed path preserves good logs");
}
