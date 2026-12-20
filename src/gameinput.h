// SPDX-License-Identifier: GPL-3.0-or-later
// Specific to Vodka's GameInput ABI in crates/larp-hle/src/modules/gameinput.rs.
// The title's own IAT and code remain unchanged. Only the shared Vodka reading
// table's GetGamepadState entry is wrapped, for this running session.
typedef struct {
    U buttons;
    float lt,rt,lx,ly,rx,ry;
} Pad;
_Static_assert(sizeof(Pad)==28 && offsetof(Pad,ly)==16,"unexpected GameInput layout");
typedef bool (*ReadPad)(const void*,Pad*);
typedef int (*CreateInput)(void**);
typedef int (*Current)(void*,U,void*,void**);
typedef U (*Release)(void*);
typedef U (*Kind)(void*);
static ReadPad previous;
// 0 off, 1 pilot waiting for a successful read, 2 confirmed successful read.
static U direction;
static bool filtered(const void *reading, Pad *out) {
    ReadPad read=__atomic_load_n(&previous,__ATOMIC_ACQUIRE);
    if(!read || !read(reading,out)) return false;
    U mode=__atomic_load_n(&direction,__ATOMIC_ACQUIRE);
    if(mode && out) {
        if(out->ly!=0.0f) out->ly=-out->ly;
        if(mode==1) __atomic_compare_exchange_n(&direction,&mode,2,0,__ATOMIC_RELEASE,__ATOMIC_RELAXED);
    }
    return true;
}

typedef struct {
    void *start,*allocation;
    U allocation_flags,padding;
    size_t length;
    U state,protect,type,reserved;
} Region;
_Static_assert(sizeof(Region)==48,"Win64 memory information");
IMPORT size_t VirtualQuery(const void*,Region*,size_t);
IMPORT int VirtualProtect(void*,size_t,U,U*);
static bool vodka_region(Q at,size_t n,bool method) {
    Region info;
    if(!addr(at)||VirtualQuery((void*)(uintptr_t)at,&info,sizeof info)!=sizeof info ||
       info.state!=0x1000 || info.type!=0x1000000 || info.allocation!=GetModuleHandleA(NULL) ||
       info.length<n || at-(Q)(uintptr_t)info.start>info.length-n || (info.protect&0x100)) return false;
    U flags=info.protect&0xff;
    if(method) return flags==0x20||flags==0x10;
    return flags==2||flags==4||flags==8;
}
static bool title_range(U rva,U n,U length) {
    return rva>=0x1000 && rva<length && n<=length-rva;
}
static bool input_name(U name,U length) {
    static const char dll[]="gameinput.dll";
    if(!title_range(name,sizeof dll,length)) return false;
    for(U i=0;i<sizeof dll;i++) {
        U c=byte(base+name+i);
        if(c>='A' && c<='Z') c+=32;
        if(c!=(U)dll[i]) return false;
    }
    return true;
}
// The only export of Vodka's gameinput.dll is GameInputCreate, ordinal 1.
static Q factory_slot(U lookup,U slot,U length) {
    if(!title_range(slot,16,length) || sample(base+slot+8,8,1)!=0) return 0;
    if(lookup && lookup!=slot) {
        if(!title_range(lookup,16,length) || sample(base+lookup+8,8,1)!=0) return 0;
        Q key=sample(base+lookup,8,0);
        if(key!=0x8000000000000001ULL) {
            static const char name[]="GameInputCreate";
            if(key>UINT32_MAX || !title_range((U)key,sizeof name+2,length)) return 0;
            for(U i=0;i<sizeof name;i++) if(byte(base+key+2+i)!=(U)name[i]) return 0;
        }
    }
    Q factory=sample(base+slot,8,0);
    return vodka_region(factory,1,true)?factory:0;
}
static Q find_input(void) {
    if(!base || sample(base,2,0)!=0x5a4d) return 0;
    U off=word(base+0x3c);
    if(off<64 || off>0x10000) return 0;
    Q pe=base+off, opt=pe+24;
    if(word(pe)!=0x4550 || sample(pe+4,2,0)!=0x8664 || sample(opt,2,0)!=0x20b) return 0;
    U length=word(opt+56),dirs=word(opt+108);
    if(length<0x0abc0000 || length>0x80000000 || dirs<2 || dirs>32) return 0;
    U start=word(opt+120);
    // larp-loader/prepare.rs points the import directory at its terminator.
    // Walk the preserved descriptors backwards on that build. A normal PE
    // directory can instead be read forwards.
    if(title_range(start,20,length)) {
        bool reverse=word(base+start+12)==0 && word(base+start+16)==0;
        for(U i=0;i<512;i++) {
            U rva=reverse?start-20*(i+1):start+20*i;
            if(!title_range(rva,20,length)) break;
            Q d=base+rva;
            U name=word(d+12), slot=word(d+16);
            if(!title_range(name,1,length)||!title_range(slot,8,length)) break;
            if(input_name(name,length)) return factory_slot(word(d),slot,length);
        }
    }
    // Delay imports are resolved eagerly by Vodka.
    if(dirs>13) {
        U delay=word(opt+216),bytes=word(opt+220);
        for(U i=0;i<128 && (i+1)*32<=bytes;i++) {
            if(!title_range(delay,32*(i+1),length)) break;
            Q d=base+delay+i*32;
            if(word(d)!=1) break;
            if(input_name(word(d+4),length)) return factory_slot(word(d+16),word(d+12),length);
        }
    }
    return 0;
}
static Q method_at(Q table,U index) { return sample(table+index*8,8,0); }
static bool valid_method(Q table,U index) { return vodka_region(method_at(table,index),1,true); }
static bool compatible(Q v) {
    if(!ptr(v)||(v&7)||!vodka_region(v,25*8,false)) return false;
    Q none=method_at(v,7);
    for(U i=0;i<25;i++) {
        if(!valid_method(v,i)) return false;
        if(((i>=8&&i<=13)||(i>=16&&i<=21)||i>=23) && method_at(v,i)!=none) return false;
    }
    return method_at(v,22)!=none && method_at(v,22)!=method_at(v,15);
}
static int install_filter(Q v) {
    if(!compatible(v)) return 6;
    ReadPad old=(ReadPad)(uintptr_t)method_at(v,22);
    ReadPad *slot=(ReadPad*)(uintptr_t)(v+22*8);
    U flags=0,discard=0;
    // Restrict edits to the single aligned, non-executable method pointer.
    if(!VirtualProtect(slot,sizeof *slot,4,&flags)) return 7;
    __atomic_store_n(&previous,old,__ATOMIC_RELEASE);
    bool ok=__atomic_compare_exchange_n(slot,&old,filtered,0,__ATOMIC_ACQ_REL,__ATOMIC_ACQUIRE);
    int restored=VirtualProtect(slot,sizeof *slot,flags,&discard);
    if(!ok) return 7;
    return restored?8:11;
}
static int connect_input(void) {
    Q make=find_input();
    if(!make) return 4;
    void *hub=NULL;
    if(((CreateInput)(uintptr_t)make)(&hub)!=0 || !hub) return 5;
    Q t=pointer((Q)(uintptr_t)hub);
    if(!t || !vodka_region(t,22*8,false) || !valid_method(t,2) || !valid_method(t,4) ||
       method_at(t,1)!=method_at(t,2)) return 6;
    Release release=(Release)(uintptr_t)method_at(t,2);
    Current current=(Current)(uintptr_t)method_at(t,4);
    // Both kinds share the same READING table. Query keyboard first to
    // avoid consuming a pending virtual tap. We never request keyboard text.
    void *reading=NULL;
    U kind=0x10;
    if(current(hub,kind,NULL,&reading)!=0 || !reading) {
        kind=0x40000;
        reading=NULL;
        if(current(hub,kind,NULL,&reading)!=0 || !reading) { release(hub); return 5; }
    }
    Q rv=pointer((Q)(uintptr_t)reading);
    int result=6;
    if(rv && vodka_region(rv,25*8,false) && valid_method(rv,2)) {
        if(compatible(rv) && ((Kind)(uintptr_t)method_at(rv,3))(reading)==kind)
            result=install_filter(rv);
        ((Release)(uintptr_t)method_at(rv,2))(reading);
    }
    release(hub);
    return result;
}
