/* SPDX-License-Identifier: GPL-2.0-only */
#include <switch.h>
#include <stdio.h>
#include <string.h>
#include "probe.h"
// Query scope is only VID 0e8d; do not display or keep descriptors.
static UsbHsInterface interfaces[MAX_IFS];
static bool begin(void){return R_SUCCEEDED(usbHsInitialize());}
static void finish(void){usbHsExit();}
static bool query(bool available,uint16_t vendor,uint16_t *vids,unsigned cap,int *n){
 if(cap!=MAX_IFS||vendor!=MEDIA_TEK_VID)return false;
 UsbHsInterfaceFilter f={.Flags=UsbHsInterfaceFilterFlags_idVendor,.idVendor=vendor};
 memset(interfaces,0,sizeof interfaces);
 s32 count=0;
 Result rc=available?usbHsQueryAvailableInterfaces(&f,interfaces,sizeof interfaces,&count):
 usbHsQueryAllInterfaces(&f,interfaces,sizeof interfaces,&count);
 if(R_SUCCEEDED(rc)&&count>=0&&count<=MAX_IFS)
   for(int i=0;i<count;i++)vids[i]=interfaces[i].device_desc.idVendor;
 // No descriptors are retained after this call.
 memset(interfaces,0,sizeof interfaces);
 *n=count;
 return R_SUCCEEDED(rc);
}
static void print_summary(const char *label,Summary s){
 printf("%s: ",label);
 switch(s.state){
 case MATCH:printf("yes (%u matching interfaces)\n",s.matches);break;
 case NO_MATCH:puts("no match in exposed view");break;
 case INCOMPLETE:printf("incomplete (%u observed matches)\n",s.matches);break;
 case FAILED:puts("query unavailable/denied");break;
 default:puts("not queried");break;
 }
}
int main(void){
 consoleInit(NULL);
 padConfigureInput(1,HidNpadStyleSet_NpadStandard);
 PadState pad;padInitializeDefault(&pad);
 // Consume held A at launch; the user must newly press it.
 padUpdate(&pad);
 Probe r={0};
 bool redraw=true;
 while(appletMainLoop()){
   padUpdate(&pad);u64 btn=padGetButtonsDown(&pad);
   if(btn&(HidNpadButton_B|HidNpadButton_Plus))break;
   if(btn&HidNpadButton_A){r=probe(true,begin,finish,query);redraw=true;}
   if(redraw){
     consoleClear();
     puts("Vanilla NX2 - USB view (read-only research)\n");
     puts("A: Query MediaTek USB vendor visibility   B/+: Exit\n");
     puts("Only aggregate matches for vendor 0E8D are shown.\n");
     print_summary("Visible (all)",r.all);print_summary("Available (unclaimed view)",r.available);
     puts("\nNo interfaces claimed, changed, reset or transferred.\nNo file/log/network access.\n");
     puts("Match is not proof of an internal WLAN chip or usable radio.\nNo match/denial cannot establish absence.\n");
     redraw=false;
   }
   consoleUpdate(NULL);
 }
 consoleExit(NULL);
 return 0;
}
