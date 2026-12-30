#include "pad-layout.h"
static int pad_ready,pad_active;
static int pad_initialize(void){pad_ready=1;return 0;}
static int pad_open(int user,int type,int index,const void *param){
    if(!pad_ready)return 0x80920005;
    if(user!=1 || index || (type && type!=2))return 0x80920001;
    if(pad_active)return 0x80920004;
    pad_active=1;return 1;
}
static int pad_check(int h){return h==1 && pad_active?0:(int)0x80920003;}
static int pad_close(int h){if(pad_check(h))return pad_check(h);pad_active=0;return 0;}
static int pad_info(int h,ControllerInfo *p){
    if(pad_check(h))return pad_check(h);
    if(!p)return 0x80920001;
    *p=(ControllerInfo){44.86f,1920,943,2,2,0,1,1};return 0;
}
static int pad_state(int h,PadData *p){
    if(pad_check(h))return pad_check(h);
    if(!p)return 0x80920001;
    static u64 sample;
    *p=(PadData){.buttons=down?0x4000:0,.left_x=128,.left_y=128,.right_x=128,.right_y=128,
        .orientation={0,0,0,1},.connected=1,.connected_count=1,.timestamp=++sample};
    return 0;
}
static int pad_read(int h,PadData *p,int n){
    if(n<1)return 0x80920001;
    int rc=pad_state(h,p);return rc?rc:1;
}
static uintptr_t pad_service(const char *key){
    static const RuntimeExport api[]={
        {"scePadInit",pad_initialize},{"scePadOpen",pad_open},{"scePadClose",pad_close},
        {"scePadGetControllerInformation",pad_info},{"scePadReadState",pad_state},{"scePadRead",pad_read},
        {"scePadResetOrientation",pad_check},{"scePadSetVibration",pad_check},
        {"scePadSetAngularVelocityDeadbandState",pad_check},{"scePadSetTiltCorrectionState",pad_check}
    };
    return RUNTIME_LOOKUP(api,key);
}
