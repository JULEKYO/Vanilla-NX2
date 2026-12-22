// SPDX-License-Identifier: GPL-2.0-only
#include <switch.h>
#include <stdatomic.h>
#include <stdint.h>
#include "system_buttons.h"

// Only capture while a live stream is displayed. The C event's IPC signature
// is documented by the Switch 2 Moonlight/Borealis implementation, cmd 171.
// No firmware patch and no persistent changes to global button settings.
static Event home_event,chat_event;
static Thread reader;
static bool initialized,has_home,has_chat,worker_running,short_home_blocked;
static atomic_bool run,home_held,back_requested;
static atomic_uint_fast64_t last_home_tick;

static Result get_chat_event(Event *ev){
    Handle h=INVALID_HANDLE;
    u64 aruid=appletGetAppletResourceUserId();
    Result rc=serviceDispatchIn(hidsysGetServiceSession(),171,aruid,
       .in_send_pid=true,.out_handle_attrs={SfOutHandleAttr_HipcCopy},.out_handles=&h);
    if(R_SUCCEEDED(rc))eventLoadRemote(ev,h,false);
    return rc;
}
static void read_buttons(void *unused){
    (void)unused;
    Waiter ws[2];int count=0,home_index=-1,chat_index=-1;
    if(has_home){home_index=count;ws[count++]=waiterForEvent(&home_event);}
    if(has_chat){chat_index=count;ws[count++]=waiterForEvent(&chat_event);}
    while(atomic_load(&run)){
        s32 index=-1;
        Result rc=waitObjects(&index,ws,count,20000000ULL);
        if(rc==KERNELRESULT(TimedOut))continue;
        if(R_FAILED(rc))break;
        if(!atomic_load(&run))break;
        if(index==home_index){
            if(R_FAILED(eventClear(&home_event)))break;
            bool pressed=!atomic_load(&home_held);
            if(pressed)atomic_store(&last_home_tick,armGetSystemTick());
            atomic_store(&home_held,pressed);
        }else if(index==chat_index){
            if(R_FAILED(eventClear(&chat_event)))break;
            atomic_store(&back_requested,true);
        }
    }
    atomic_store(&home_held,false);
    atomic_store(&run,false);
}
void system_buttons_stop(void){
    if(worker_running){
        atomic_store(&run,false);
        threadWaitForExit(&reader);threadClose(&reader);worker_running=false;
    }
    if(short_home_blocked){appletEndBlockingHomeButton();short_home_blocked=false;}
    if(has_home){eventClose(&home_event);has_home=false;}
    if(has_chat){eventClose(&chat_event);has_chat=false;}
    if(initialized){hidsysExit();initialized=false;}
    atomic_store(&home_held,false);atomic_store(&back_requested,false);
}
void system_buttons_start(void){
    if(initialized)return;
    if(R_FAILED(hidsysInitialize()))return;
    initialized=true;
    has_home=R_SUCCEEDED(hidsysAcquireHomeButtonEventHandle(&home_event,false));
    has_chat=R_SUCCEEDED(get_chat_event(&chat_event));
    if(has_home&&R_FAILED(eventClear(&home_event))){eventClose(&home_event);has_home=false;}
    if(has_chat&&R_FAILED(eventClear(&chat_event))){eventClose(&chat_event);has_chat=false;}
    if(!has_home&&!has_chat){system_buttons_stop();return;}
    atomic_store(&home_held,false);atomic_store(&back_requested,false);
    atomic_store(&run,true);
    if(R_FAILED(threadCreate(&reader,read_buttons,NULL,NULL,0x10000,0x20,-2))){
        system_buttons_stop();return;
    }
    if(R_FAILED(threadStart(&reader))){
        threadClose(&reader);system_buttons_stop();return;
    }
    worker_running=true;
    // Keep long HOME/system overlay available as an emergency route.
    // If the applet does not permit blocking, the event-based interception
    // remains best-effort, and the fallback L+R+Minus is always available.
    if(has_home)short_home_blocked=R_SUCCEEDED(appletBeginBlockingHomeButton(0));
}
bool system_buttons_home(void){
    if(worker_running&&!atomic_load(&run))system_buttons_stop();
    return system_buttons_home_snapshot();
}
bool system_buttons_home_snapshot(void){
    if(!atomic_load(&run)||!atomic_load(&home_held))return false;
    // A missed release must never leave the Wii U HOME input stuck.
    return armTicksToNs(armGetSystemTick()-atomic_load(&last_home_tick))<750000000ULL;
}
bool system_buttons_take_back(void){
    return atomic_exchange(&back_requested,false);
}
