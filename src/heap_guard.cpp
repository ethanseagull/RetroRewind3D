#include <mkw/heap_guard.hpp>
#include <mkw/asset_pack.hpp>
#include <mkw/sound_system.hpp>
#include <3ds.h>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <malloc.h>
extern "C" {extern u32 __ctru_linear_heap,__ctru_linear_heap_size;}

namespace mkw::heapGuard {
namespace {
std::new_handler next=nullptr;bool on=true;
std::atomic<unsigned> releaseCount{0},roomDrops{0};
std::atomic<std::size_t> releasedBytes{0},roomBytes{0},linearBytes{0};std::atomic<unsigned> linearCount{0};
#ifndef MKW_RELEASE
void failLog(const char* text);
// Set while a thread probes the heap with trial allocations (largestBlock):
// those failures are expected and not logged.
std::atomic<void*> probing{nullptr};
#endif
void handler(){
    const std::size_t freed=releaseCaches();
#ifndef MKW_RELEASE
    {char text[128];std::snprintf(text,sizeof text,"new handler: caches released %lu KB%s",(unsigned long)freed/1024,freed?", retrying":", nothing left: failing");failLog(text);}
#endif
    if(freed)return;
    // Nothing left to free: this allocation fails as it did before the handler
    // (DIAG: `next` logs it; otherwise operator new throws bad_alloc, which a
    // nothrow new turns into null). arm() reinstalls the handler.
    std::set_new_handler(next);
}
}
Snapshot snapshot(bool withLargest){
    const struct mallinfo m=mallinfo();
    Snapshot s;
    const std::size_t heap=envGetHeapSize(),arena=std::size_t(m.arena);
    s.used=std::size_t(m.uordblks);s.unclaimed=heap>arena?heap-arena:0;s.free=std::size_t(m.fordblks)+s.unclaimed;
    s.top=std::size_t(m.keepcost);s.freeChunks=unsigned(m.ordblks);
    if(withLargest)s.largest=largestBlock();
    return s;
}
std::size_t largestBlock(){
#ifndef MKW_RELEASE
    void* const me=getThreadLocalStorage();void* none=nullptr;
    const bool mine=probing.compare_exchange_strong(none,me);
#endif
    const struct mallinfo m=mallinfo();
    std::size_t lo=0,hi=std::size_t(m.fordblks)+(envGetHeapSize()>std::size_t(m.arena)?envGetHeapSize()-std::size_t(m.arena):0)+4096;
    // Through volatile pointers: GCC drops a malloc whose block is only freed
    // and takes it as a success, which made every earlier "largest block" read
    // the whole free total (main.cpp's largestHeapBlock until Nov 21).
    // (A DIAG probe also skips the census: its blocks are not the game's.)
    void* (*volatile allocate)(std::size_t)=std::malloc;void (*volatile release)(void*)=std::free;
    while(hi-lo>4096){const std::size_t mid=(lo+hi)/2;if(void* p=allocate(mid)){release(p);lo=mid;}else hi=mid;}
#ifndef MKW_RELEASE
    if(mine)probing.store(nullptr);
#endif
    return lo;
}
void setEnabled(bool enabled){on=enabled;}
bool enabled(){return on;}
std::size_t releaseCaches(){
    if(!on)return 0;
    const std::size_t freed=pack::releaseCache()+SoundSystem::releaseRamCache();
    if(freed){releaseCount.fetch_add(1);releasedBytes.fetch_add(freed);}
    return freed;
}
void install(std::new_handler then){next=then;std::set_new_handler(handler);}
void arm(){std::set_new_handler(handler);}
void loadDone(){SoundSystem::relaxRamCache();}
std::size_t roomFree=16u<<20,roomBlock=4u<<20,roomAssetsBlock=2u<<20;
bool room(const Snapshot& s){return s.free>=roomFree&&s.largest>=roomBlock;}
bool roomWithoutAssets(const Snapshot& s){return s.free>=roomFree&&s.largest>=roomAssetsBlock;}
std::size_t dropCaches(){
    // Whole caches, not entries: what a cache keeps is spread through the heap,
    // and only emptying it gives the load its contiguous room back.
    // As after a failed allocation: nothing is kept again until this load ends.
    const std::size_t freed=pack::releaseCache()+SoundSystem::releaseRamCache();
    if(freed){roomDrops.fetch_add(1);roomBytes.fetch_add(freed);}
    return freed;
}
Counters counters(){Counters c;c.releases=releaseCount.load();c.roomDrops=roomDrops.load();c.releasedBytes=releasedBytes.load();c.roomBytes=roomBytes.load();c.linearBlocks=linearCount.load();c.linearBytes=linearBytes.load();return c;}
void* linearFallback(std::size_t n){
    if(!on||n<LinearFallbackBytes)return nullptr;
    const std::size_t padded=(n+0x7Fu)&~std::size_t(0x7F);
    if(linearSpaceFree()<padded+LinearFallbackReserve)return nullptr;
    void* p=linearAlloc(n);
    if(p){linearCount.fetch_add(1);linearBytes.fetch_add(n);}
    return p;
}
bool linearOwned(const void* p){
    const auto a=reinterpret_cast<std::uintptr_t>(p);
    return a>=__ctru_linear_heap&&a<std::uintptr_t(__ctru_linear_heap)+__ctru_linear_heap_size;
}
namespace {
void release(void* p){if(!p)return;if(linearOwned(p))linearFree(p);else std::free(p);}
#ifdef MKW_RELEASE
// libstdc++'s loop (malloc, else the new handler, else bad_alloc, which -fno-exceptions
// code cannot catch: abort) with the caches and LINEAR in between. A nothrow new keeps
// its fallbacks: null once nothing else helps.
void* allocate(std::size_t n,bool nothrow){
    if(!n)n=1;
    for(;;){
        if(void* p=std::malloc(n))return p;
        if(releaseCaches())continue;
        if(void* p=linearFallback(n))return p;
        if(nothrow)return nullptr;
        std::abort();
    }
}
#endif
}
}
#ifdef MKW_RELEASE
void* operator new(std::size_t n){return mkw::heapGuard::allocate(n,false);}
void* operator new[](std::size_t n){return mkw::heapGuard::allocate(n,false);}
void* operator new(std::size_t n,const std::nothrow_t&)noexcept{return mkw::heapGuard::allocate(n,true);}
void* operator new[](std::size_t n,const std::nothrow_t&)noexcept{return mkw::heapGuard::allocate(n,true);}
#endif
// Both builds: a block operator new took from LINEAR goes back there.
void operator delete(void* p)noexcept{mkw::heapGuard::release(p);}
void operator delete[](void* p)noexcept{mkw::heapGuard::release(p);}
void operator delete(void* p,std::size_t)noexcept{mkw::heapGuard::release(p);}
void operator delete[](void* p,std::size_t)noexcept{mkw::heapGuard::release(p);}
void operator delete(void* p,const std::nothrow_t&)noexcept{mkw::heapGuard::release(p);}
void operator delete[](void* p,const std::nothrow_t&)noexcept{mkw::heapGuard::release(p);}
namespace mkw::heapGuard {
}

#ifndef MKW_RELEASE
// DIAG allocation census (see heap_guard.hpp). The wrappers call the real
// allocator, then note blocks of BigBytes or more in a fixed table under a
// zero-initialized (valid before static constructors) recursive lock. Nothing
// here allocates while holding it.
extern "C" {
void* __real_malloc(std::size_t);void __real_free(void*);void* __real_realloc(void*,std::size_t);
void* __real_calloc(std::size_t,std::size_t);void* __real_memalign(std::size_t,std::size_t);void* __real_aligned_alloc(std::size_t,std::size_t);
FILE* __real_fopen(const char*,const char*);
}
namespace mkw::heapGuard {
namespace {
constexpr std::size_t BigBytes=64u<<10;constexpr unsigned TableSize=1536;
struct Big {void* p;std::size_t bytes;void* caller;u32 thread;s32 prio;};
Big table[TableSize];unsigned untracked=0;
RecursiveLock tableLock;
std::atomic<std::size_t> peak{0};std::atomic<unsigned> failCount{0};
char peakText[160];
void* failReserve=nullptr;std::atomic<bool> inFailure{false};
struct Holder {u32 thread;s32 prio;std::size_t bytes;unsigned blocks;};
// With tableLock held: per-thread sums of the live big blocks, largest first.
unsigned holders(Holder* out,unsigned max){
    unsigned n=0;
    for(const auto& b:table){if(!b.p)continue;
        unsigned i=0;while(i<n&&(out[i].thread!=b.thread||out[i].prio!=b.prio))++i;
        if(i==n){if(n==max)continue;out[n++]={b.thread,b.prio,0,0};}
        out[i].bytes+=b.bytes;++out[i].blocks;}
    for(unsigned i=1;i<n;++i)for(unsigned j=i;j&&out[j].bytes>out[j-1].bytes;--j){const Holder t=out[j];out[j]=out[j-1];out[j-1]=t;}
    return n;
}
void formatHolders(char* text,std::size_t size){
    Holder h[12];const unsigned n=holders(h,12);int at=0;text[0]=0;
    for(unsigned i=0;i<n&&at>=0&&std::size_t(at)<size;++i)at+=std::snprintf(text+at,size-at,"%s%lu/%lx:%luKB(%u)",i?" ":"",(unsigned long)h[i].thread,(unsigned long)h[i].prio,(unsigned long)h[i].bytes/1024,h[i].blocks);
}
void note(void* p,std::size_t bytes,void* caller){
    if(!p||bytes<BigBytes||probing.load()==getThreadLocalStorage())return;
    u32 thread=0;svcGetThreadId(&thread,CUR_THREAD_HANDLE);s32 prio=0;svcGetThreadPriority(&prio,CUR_THREAD_HANDLE);
    RecursiveLock_Lock(&tableLock);
    unsigned i=0;while(i<TableSize&&table[i].p)++i;
    if(i<TableSize)table[i]={p,bytes,caller,thread,prio};else ++untracked;
    RecursiveLock_Unlock(&tableLock);
    // The peak, sampled at each big allocation (mallinfo walks the free lists).
    const std::size_t used=std::size_t(mallinfo().uordblks);
    std::size_t old=peak.load();
    if(used>old&&peak.compare_exchange_strong(old,used)){RecursiveLock_Lock(&tableLock);formatHolders(peakText,sizeof peakText);RecursiveLock_Unlock(&tableLock);}
}
void forget(void* p){
    if(!p||malloc_usable_size(p)<BigBytes)return;
    RecursiveLock_Lock(&tableLock);
    for(auto& b:table)if(b.p==p){b.p=nullptr;break;}
    RecursiveLock_Unlock(&tableLock);
}
void failLog(const char* text){
    if(inFailure.exchange(true))return;
    // fopen needs heap: the reserve, kept for this, goes first.
    if(failReserve){__real_free(failReserve);failReserve=nullptr;}
    if(FILE* f=__real_fopen("sdmc:/3ds/RetroRewind3D/heap-fail.log","a")){std::fprintf(f,"%s\n",text);std::fclose(f);}
    if(!failReserve)failReserve=__real_malloc(96u<<10);
    inFailure.store(false);
}
// A failed allocation: the heap as malloc saw it, whether the same request
// succeeds at once (another thread freed meanwhile) and the largest block now.
void failed(std::size_t bytes,std::size_t align,void* caller){
    if(probing.load()==getThreadLocalStorage())return;
    failCount.fetch_add(1);
    const struct mallinfo m=mallinfo();
    void* again=align?__real_memalign(align,bytes):__real_malloc(bytes);
    const struct mallinfo m2=mallinfo();
    if(again)__real_free(again);
    u32 thread=0;svcGetThreadId(&thread,CUR_THREAD_HANDLE);s32 prio=0;svcGetThreadPriority(&prio,CUR_THREAD_HANDLE);
    const std::size_t heap=envGetHeapSize();
    // Largest block by trial allocations (real allocator: not logged).
    std::size_t lo=0,hi=std::size_t(m2.fordblks)+(heap>std::size_t(m2.arena)?heap-std::size_t(m2.arena):0)+4096;
    while(hi-lo>4096){const std::size_t mid=(lo+hi)/2;if(void* p=__real_malloc(mid)){__real_free(p);lo=mid;}else hi=mid;}
    char held[200];RecursiveLock_Lock(&tableLock);formatHolders(held,sizeof held);
    // The largest live big blocks with their callers (addr2line on the ELF).
    char big[260];int at=0;big[0]=0;
    {   // the six largest, by repeated selection below the last one shown
        std::size_t ceiling=~std::size_t(0);void* lastP=nullptr;
        for(unsigned k=0;k<6;++k){const Big* best=nullptr;
            for(const auto& b:table)if(b.p&&(b.bytes<ceiling||(b.bytes==ceiling&&b.p<lastP))&&(!best||b.bytes>best->bytes||(b.bytes==best->bytes&&b.p>best->p)))best=&b;
            if(!best)break;ceiling=best->bytes;lastP=best->p;
            at+=std::snprintf(big+at,sizeof big-at,"%s%luKB@%08lx/t%lu",k?" ":"",(unsigned long)best->bytes/1024,(unsigned long)reinterpret_cast<uintptr_t>(best->caller),(unsigned long)best->thread);
            if(at<0||std::size_t(at)>=sizeof big)break;}
    }
    RecursiveLock_Unlock(&tableLock);
    char text[900];
    std::snprintf(text,sizeof text,"FAIL malloc %lu (align %lu) from %08lx thread %lu prio %lx: used %lu KB, free chunks %lu KB in %d, top %lu KB, unclaimed %lu KB; "
        "retry at once %s (used then %lu KB); largest block now %lu KB; big blocks by thread %s; largest big blocks %s; untracked %u",
        (unsigned long)bytes,(unsigned long)align,(unsigned long)reinterpret_cast<uintptr_t>(caller),(unsigned long)thread,(unsigned long)prio,
        (unsigned long)m.uordblks/1024,(unsigned long)m.fordblks/1024,m.ordblks,(unsigned long)m.keepcost/1024,(unsigned long)(heap>std::size_t(m.arena)?heap-std::size_t(m.arena):0)/1024,
        again?"SUCCEEDED":"failed",(unsigned long)m2.uordblks/1024,(unsigned long)lo/1024,held,big,untracked);
    failLog(text);
}
}
void* volatile newCaller=nullptr;void* volatile newCallerThread=nullptr;
void peakReset(){if(!failReserve)failReserve=__real_malloc(96u<<10);peak.store(std::size_t(mallinfo().uordblks));RecursiveLock_Lock(&tableLock);formatHolders(peakText,sizeof peakText);RecursiveLock_Unlock(&tableLock);}
std::size_t peakUsed(){return peak.load();}
const char* peakHolders(){return peakText;}
const char* liveHolders(char* text,std::size_t n){RecursiveLock_Lock(&tableLock);formatHolders(text,n);RecursiveLock_Unlock(&tableLock);return text;}
unsigned failures(){return failCount.load();}
}
using namespace mkw::heapGuard;
namespace {
// The code that asked: operator new's caller when it set newCaller on this thread.
inline void* askedBy(void* direct){if(newCallerThread==getThreadLocalStorage()){newCallerThread=nullptr;return newCaller;}return direct;}
}
extern "C" {
void* __wrap_malloc(std::size_t n){void* const by=askedBy(__builtin_return_address(0));void* p=__real_malloc(n);if(p)note(p,n,by);else if(n)failed(n,0,by);return p;}
void* __wrap_calloc(std::size_t n,std::size_t size){void* p=__real_calloc(n,size);if(p)note(p,n*size,__builtin_return_address(0));else if(n&&size)failed(n*size,0,__builtin_return_address(0));return p;}
void* __wrap_memalign(std::size_t align,std::size_t n){void* p=__real_memalign(align,n);if(p)note(p,n,__builtin_return_address(0));else if(n)failed(n,align,__builtin_return_address(0));return p;}
void* __wrap_aligned_alloc(std::size_t align,std::size_t n){void* p=__real_aligned_alloc(align,n);if(p)note(p,n,__builtin_return_address(0));else if(n)failed(n,align,__builtin_return_address(0));return p;}
void* __wrap_realloc(void* old,std::size_t n){
    forget(old);void* p=__real_realloc(old,n);
    if(p)note(p,n,__builtin_return_address(0));
    else if(n){failed(n,0,__builtin_return_address(0));note(old,old?malloc_usable_size(old):0,__builtin_return_address(0));}
    return p;
}
void __wrap_free(void* p){forget(p);__real_free(p);}
}
#endif
