#ifndef MOCK_SWITCH_H
#define MOCK_SWITCH_H
#include <stdbool.h>
#include <stdint.h>
#include <stdatomic.h>
#include <pthread.h>
#include <time.h>
#include <unistd.h>
#include <assert.h>
typedef uint32_t Result; typedef int32_t s32;typedef uint64_t u64;typedef int Handle;
#define INVALID_HANDLE -1
#define R_SUCCEEDED(r) ((r)==0)
#define R_FAILED(r) ((r)!=0)
#define KERNELRESULT(x) 1
#define SfOutHandleAttr_HipcCopy 1
typedef struct {int id;} Event;
typedef Event* Waiter;
typedef pthread_t Thread;
extern atomic_bool signal_home,signal_chat,blocked,allow;
static inline Result hidsysInitialize(void){return atomic_load(&allow)?0:99;}
static inline void hidsysExit(void){}
static inline Result hidsysAcquireHomeButtonEventHandle(Event*e,bool a){(void)a;e->id=1;return 0;}
static inline int hidsysGetServiceSession(void){return 0;}
static inline u64 appletGetAppletResourceUserId(void){return 1;}
#define serviceDispatchIn(s,c,a,...) (h=2,0)
static inline void eventLoadRemote(Event*e,Handle h,bool ac){(void)ac;e->id=h;}
static inline Result eventClear(Event*e){atomic_store(e->id==1?&signal_home:&signal_chat,false);return 0;}
static inline void eventClose(Event* e){e->id=0;}
static inline Waiter waiterForEvent(Event*e){return e;}
static inline Result waitObjects(s32*i,const Waiter*e,s32 n,u64 timeout){
 for(int j=0;j<n;j++){if(atomic_load(e[j]->id==1?&signal_home:&signal_chat)){*i=j;return 0;}}
 usleep(timeout/1000);return 1;
}
static void (*mock_fn)(void*);static void*mock_arg;
static inline void*mock_entry(void*unused){(void)unused;mock_fn(mock_arg);return NULL;}
static inline Result threadCreate(Thread*t,void(*fn)(void*),void*a,void*stack,size_t bytes,int prio,int core){(void)t;(void)stack;(void)bytes;(void)prio;(void)core;mock_fn=fn;mock_arg=a;return 0;}
static inline Result threadStart(Thread*t){return pthread_create(t,NULL,mock_entry,NULL);}
static inline Result threadWaitForExit(Thread*t){return pthread_join(*t,NULL);}
static inline Result threadClose(Thread*t){(void)t;return 0;}
static inline Result appletBeginBlockingHomeButton(u64 v){(void)v;atomic_store(&blocked,true);return 0;}
static inline Result appletEndBlockingHomeButton(void){atomic_store(&blocked,false);return 0;}
static inline u64 armGetSystemTick(void){struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);return (u64)t.tv_sec*1000000000+t.tv_nsec;}
static inline u64 armTicksToNs(u64 t){return t;}
#endif
