#include <switch.h>
#include "../system_buttons.h"
#include <stdio.h>
atomic_bool signal_home,signal_chat,blocked,allow;
int main(void){
 system_buttons_start();assert(!blocked);assert(!system_buttons_home());system_buttons_stop();
 allow=true;
 for(int k=0;k<4;k++){
   system_buttons_start();assert(blocked);
   signal_home=true;usleep(60000);assert(system_buttons_home());
   signal_home=true;usleep(60000);assert(!system_buttons_home());
   signal_chat=true;usleep(60000);assert(system_buttons_take_back());assert(!system_buttons_take_back());
   system_buttons_stop();assert(!blocked);assert(!system_buttons_home());
 }
 system_buttons_start();signal_home=true;usleep(60000);assert(system_buttons_home());usleep(760000);assert(!system_buttons_home());system_buttons_stop();assert(!blocked);
 puts("HOME press/release, C trigger, exit restoration, unavailable service and lost-release timeout passed");
}
