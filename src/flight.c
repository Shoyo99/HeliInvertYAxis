// SPDX-License-Identifier: GPL-3.0-or-later
// HeliInvertYAxis Native 1.0. Windows x64 Vodka mod for GTA VI 1.0.2.1.
// Vehicle layout and seat checks adapted from skuza-oss/vodka (GPL-3.0-or-later),
// crates/larp-hle/src/vehicle.rs. See README.md for source references.
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#ifdef _MSC_VER
#define IMPORT __declspec(dllimport)
#else
#define IMPORT
#endif
typedef uint32_t U;
typedef uint64_t Q;
IMPORT void *GetModuleHandleA(const char*);
// Use only the current process. Failed or partial snapshots never authorize a remap.
typedef uint16_t W;
typedef U (*Worker)(void *);
IMPORT int ReadProcessMemory(void*,const void*,void*,size_t,size_t*);
IMPORT void *CreateThread(void*,size_t,Worker,void*,U,U*);
IMPORT int CloseHandle(void*);
IMPORT void Sleep(U);
IMPORT U GetModuleFileNameW(void*,W*,U);
IMPORT void *CreateFileW(const W*,U,U,void*,U,U,void*);
IMPORT int WriteFile(void*,const void*,U,U*,void*);
IMPORT void *GetStdHandle(U);
// Win32 SYSTEMTIME layout for GetLocalTime.
typedef struct {
    W year,month,weekday,day,hour,minute,second,millisecond;
} LocalTime;
_Static_assert(sizeof(LocalTime)==16,"unexpected SYSTEMTIME layout");
IMPORT void GetLocalTime(LocalTime*);
#define INVALID ((void*)(uintptr_t)-1)
#define IMAGE "larp-image-b99f876b74d4a77f.dll"
_Static_assert(sizeof(void*)==8,"Windows x64 only");
static Q base;
static bool addr(Q a) { return a>=65536 && a<0x800000000000ULL; }
static bool ptr(Q a) { return addr(a) && (a&3)==0; }
static Q sample(Q a, size_t bytes, Q fallback) {
    Q value=0;
    size_t n=0;
    if(!addr(a)||!ReadProcessMemory((void*)(intptr_t)-1,(const void*)(uintptr_t)a,
                                  &value,bytes,&n)||n!=bytes) return fallback;
    return value;
}
static Q pointer(Q a) {
    Q p=sample(a,8,0);
    return ptr(p)?p:0;
}
static U word(Q a) { return (U)sample(a,4,UINT32_MAX); }
static U byte(Q a) { return (U)sample(a,1,255); }

// Resolve an entity component via its pool and local slot.
static Q component(Q table, U handle, U key, U needed) {
    U row=handle&0x1ffff;
    if(row>=65536 || key>=1024) return 0;
    U width=word(table+0x14);
    if(width>1024 || key>=width) return 0;
    Q map=sample(table+0x20,8,0), pools=pointer(table+0x30);
    if(!addr(map)||(map&1)||!pools) return 0;
    Q index=sample(map+2ULL*(row*width+key),2,65535);
    if(index==65535) return 0;
    Q storage=pointer(pools+key*16), size=sample(pools+key*16+8,8,0);
    if(!storage||size<needed||size>0x40000) return 0;
    Q out=storage+size*index;
    return ptr(out)?out:0;
}
static Q vehicle(Q player) {
    U h=word(player+0x9c);
    if((h&0x3e0000)!=0x60000) return 0;
    Q table=base+0x0abbeeb8;
    Q c=component(table,h,0x47,0x8a0);
    if(c && (sample(c+0x10,4,0)&0x20)) {
        Q v=pointer(c+0x898);
        if(v&&byte(v+0x30)==2) return v;
    }
    c=component(table,h,0x46,0xdb3);
    if(c && (sample(c+0xdb2,1,0)&1)) {
        Q v=pointer(c+0xda0);
        if(v&&byte(v+0x30)==2) return v;
    }
    return 0;
}
static bool is_pilot(Q v, Q player) {
    U handle=word(v+0x9c);
    if((handle&0x3e0000)!=0x40000) return false;
    Q reg=base+0x0abbf3b0+2*0x238;
    U key=byte(reg+0x77);
    if(key==255) return false;
    Q c=component(reg,handle,key,0x88);
    if(!c) return false;
    U seat=byte(c+0x40);
    if(seat>15) return false;
    U ref=word(c+0x84+seat*4);
    U idx=ref&0x1ffff;
    if(idx==0x1ffff) return false;
    Q pool=pointer(base+0x0abb6918);
    if(!pool) pool=pointer(base+0x0abbe7d8);
    if(!pool) return false;
    Q data=pointer(pool), flags=pointer(pool+0x28);
    U stride=word(pool+8), mask=word(pool+0x30);
    if(!data||!flags||!stride||stride>0x40000||!mask||mask==UINT32_MAX) return false;
    if(data+(Q)idx*stride!=player) return false;
    U entry=word(flags+idx*4);
    return entry!=UINT32_MAX && (entry&mask)==mask &&
           (entry&0x07fe0000)==(ref&0xfffe0000);
}
static bool flying_heli(void) {
    if(!base || byte(base+0x09848c01) || byte(base+0x0abbe2e0) ||
       byte(base+0x0abbe2e1) || byte(base+0x07446278)) return false;
    Q player=pointer(base+0x0ab56e38);
    if(!player||byte(player+0x30)!=3) return false;
    Q v=vehicle(player);
    if(!v) return false;
    Q model=pointer((v&~15ULL)+0x20);
    if(!model || (byte(model+0x99)&7)!=5 || word(model+0x1dc)!=5) return false;
    return is_pilot(v,player) && pointer(base+0x0ab56e38)==player;
}

static W logpath[1024];
static void log_init(void *dll) {
    U len=GetModuleFileNameW(dll,logpath,1024);
    if(len<5||len>=1024||logpath[len-4]!='.') { logpath[0]=0; return; }
    logpath[len-3]='l'; logpath[len-2]='o'; logpath[len-1]='g';
}
#include "gameinput.h"
static const char *const messages[]={
    "[HeliInvertYAxis] Standby - original input\r\n",
    "[HeliInvertYAxis] 1.0 loaded. Waiting for game 1.0.2.1\r\n",
    "[HeliInvertYAxis] Game 1.0.2.1 detected. Waiting for player\r\n",
    "[HeliInvertYAxis] No matching game module yet. Check game version\r\n",
    "[HeliInvertYAxis] GameInput import not available. Input unchanged\r\n",
    "[HeliInvertYAxis] GameInput reading not ready. Retrying\r\n",
    "[HeliInvertYAxis] Incompatible Vodka input table or conflicting mod. Input unchanged\r\n",
    "[HeliInvertYAxis] GameInput filter could not be installed. Input unchanged\r\n",
    "[HeliInvertYAxis] READY - unified keyboard and gamepad input\r\n",
    "[HeliInvertYAxis] Helicopter pilot - waiting for a gamepad state\r\n",
    "[HeliInvertYAxis] ACTIVE - combined pitch inverted\r\n",
    "[HeliInvertYAxis] Warning - input table protection could not be restored\r\n"
};
static void two_digits(char *out,U value) {
    out[0]=(char)('0'+value/10%10);
    out[1]=(char)('0'+value%10);
}
static U timestamp(char *out) {
    LocalTime t;
    GetLocalTime(&t);
    // [YYYY-MM-DD HH:MM:SS] followed by a space.
    out[0]='[';
    two_digits(out+1,t.year/100);
    two_digits(out+3,t.year);
    out[5]=out[8]='-';
    two_digits(out+6,t.month);
    two_digits(out+9,t.day);
    out[11]=out[21]=' ';
    two_digits(out+12,t.hour);
    out[14]=out[17]=':';
    two_digits(out+15,t.minute);
    two_digits(out+18,t.second);
    out[20]=']';
    return 22;
}
static int status=-1;
static void report(int code) {
    if(status==code) return;
    status=code;
    char line[160];
    U count=timestamp(line),n=0;
    const char *msg=messages[code];
    while(*msg && count<sizeof(line)-1) line[count++]=*msg++;
    line[count]='\0';
    void *out=GetStdHandle((U)-12);
    if(out && out!=INVALID) WriteFile(out,line,count,&n,NULL);
    if(logpath[0]) {
        // Only append status transitions beside this mod. Never truncate files.
        void *file=CreateFileW(logpath,4,7,NULL,4,0x80,NULL);
        if(file!=INVALID) { WriteFile(file,line,count,&n,NULL); CloseHandle(file); }
    }
}
static unsigned observations;
static void update(void) {
    if(!flying_heli()) {
        observations=0;
        __atomic_store_n(&direction,0,__ATOMIC_RELEASE);
        report(0);
        return;
    }
    // Require two valid samples to enter, and exit on the first negative.
    if(!observations) { observations=1; return; }
    U idle=0;
    __atomic_compare_exchange_n(&direction,&idle,1,0,__ATOMIC_ACQ_REL,__ATOMIC_ACQUIRE);
    report(__atomic_load_n(&direction,__ATOMIC_ACQUIRE)==2?10:9);
}
static U worker(void *dll) {
    log_init(dll);
    report(1);
    unsigned wait=0;
    bool ready=false;
    for(;;) {
        void *image=GetModuleHandleA(IMAGE);
        if(!image) {
            if(base) {
                base=0;
                if(ready) update();
                wait=0;
            }
            if(++wait==240) report(3);
            Sleep(250);
            continue;
        }
        if(!base) { base=(Q)(uintptr_t)image; report(2); }
        if(!ready) {
            // Wait until the title is live so Vodka has already started its input hub.
            Q player=pointer(base+0x0ab56e38);
            if(!player || byte(player+0x30)!=3) { Sleep(200); continue; }
            int state=connect_input();
            report(state);
            if(state!=8 && state!=11) { Sleep(2000); continue; }
            ready=true;
        }
        update();
        Sleep(12);
    }
    return 0;
}
// Vodka keeps native mods loaded until process exit. Do no waits, game
// queries, input operations, or logging under the Windows loader lock.
int DllMain(void *dll, U reason, void *reserved) {
    (void)reserved;
    if(reason==1) {
        void *t=CreateThread(NULL,0,worker,dll,0,NULL);
        if(!t) return 0;
        CloseHandle(t);
    }
    return 1;
}
