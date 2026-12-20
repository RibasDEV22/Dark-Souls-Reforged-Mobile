// Dynarmic A64 backend for native Win64. The guest's memory is still owned by
// the DSRM loader/allocator, not an Android VM or a second renderer.
#include "arch/x64/guest_abi.h"
#include "arch/arch.h"
#include "common/virtual_memory.h"
#include "loader/guest_thunk_registry.h"
#include "hle/os/write_watch.h"

#include <dynarmic/interface/A64/a64.h>
#include <dynarmic/interface/exclusive_monitor.h>

#include <atomic>
#include <bitset>
#include <chrono>
#include <memory>
#include <mutex>
#include <algorithm>
#include <cstdio>
#include <unordered_set>
#include <exception>

namespace dsr::arch::x64 {
namespace {
using Dynarmic::A64::Vector;
using Dynarmic::A64::VAddr;
constexpr uint64_t kReturnPC = 0x1000; // outside Windows guest VM mappings
constexpr uint32_t kReturnSVC = 0xff01, kThunkSVC = 0xff02;
constexpr size_t kStackSize = 2 * 1024 * 1024;
constexpr size_t kProcessors = 128;
constexpr uint64_t kSlice = 250000;
std::atomic<uint64_t> g_code_epoch{1};
struct ActiveJits{
    std::mutex mutex;
    std::unordered_set<Dynarmic::A64::Jit*> jits;
};
ActiveJits& Jits(){static auto* p=new ActiveJits;return *p;}

struct MonitorPool {
    std::mutex mutex;
    std::bitset<kProcessors> used;
    Dynarmic::ExclusiveMonitor monitor{kProcessors};
};
MonitorPool& Monitor() { static auto* p = new MonitorPool; return *p; }

struct Context final : Dynarmic::A64::UserCallbacks {
    std::unique_ptr<Dynarmic::A64::Jit> jit;
    void* stack = nullptr;
    uintptr_t stack_low=0,stack_high=0;
    size_t stack_mapping=0;
    size_t cpu = kProcessors;
    uint64_t tls = 0, tls_ro = 0, ticks = kSlice;
    uint64_t cached_epoch = 0, active_sp = 0, active_return = 0, active_fp = 0;
    uint32_t thread_fpcr=0,thread_fpsr=0;
    Frame* active_frame=nullptr;
    void* tls_page = nullptr;
    uint32_t svc = 0;
    uint64_t svc_pc = 0;
    std::string fault;

    Context() {
        auto& p = Monitor();
        { std::lock_guard lock(p.mutex);
          for (size_t i = 0; i < kProcessors; ++i) if (!p.used[i]) {
              p.used.set(i); cpu = i; break;
          }
        }
        if (cpu == kProcessors) return;
        tls_page = vm::MapReadWrite(vm::PageSize());
        if(!tls_page) return;
        tls = tls_ro = uintptr_t(tls_page);
        // Stack allocation is deferred until the thread service supplies its
        // guest stack, or the first host-to-guest call needs the default.
        Dynarmic::A64::UserConfig config{};
        config.callbacks = this;
        config.processor_id = cpu;
        config.global_monitor = &p.monitor;
        config.cntfrq_el0 = 19200000;
        config.wall_clock_cntpct = true;
        config.tpidr_el0 = &tls;
        config.tpidrro_el0 = &tls_ro;
        config.check_halt_on_memory_access = true;
        config.code_cache_size = 24 * 1024 * 1024;
        // Do not use an identity fastmem mapping: host-private Win32 memory
        // must not silently become guest-visible. Registered memory only.
        jit = std::make_unique<Dynarmic::A64::Jit>(config);
        {auto& all=Jits();std::lock_guard lock(all.mutex);all.jits.insert(jit.get());}
    }
    ~Context() override {
        if(jit){auto& all=Jits();std::lock_guard lock(all.mutex);all.jits.erase(jit.get());}
        jit.reset();
        if (stack) vm::Unmap(stack, stack_mapping);
        if(tls_page) vm::Unmap(tls_page,vm::PageSize());
        if (cpu != kProcessors) {
            auto& p = Monitor();
            p.monitor.ClearProcessor(cpu);
            std::lock_guard lock(p.mutex); p.used.reset(cpu);
        }
    }

    bool ConfigureStack(void* supplied,size_t size){
        if(active_sp||!jit||jit->IsExecuting())return false;
        if(stack_low)return !supplied||(uintptr_t(supplied)==stack_low&&size==stack_high-stack_low);
        if(supplied){
            const uintptr_t lo=uintptr_t(supplied);
            if(lo%16||size<256||size>UINTPTR_MAX-lo||!vm::GuestWritable(lo,size))return false;
            stack_low=lo;stack_high=(lo+size)&~uintptr_t(15);
            return stack_high>stack_low;
        }
        size=std::max<size_t>(size,kStackSize);
        const size_t page=vm::PageSize();
        if(size>64*1024*1024)return false;
        size=(size+page-1)&~(page-1);
        stack_mapping=size+page;
        stack=vm::MapReadWrite(stack_mapping);
        if(!stack)return false;
        if(vm::Protect(stack,page,vm::None)!=0){
            vm::Unmap(stack,stack_mapping);stack=nullptr;stack_mapping=0;return false;
        }
        stack_low=uintptr_t(stack)+page;stack_high=stack_low+size;return true;
    }
    bool EnsureStack(){return stack_low||ConfigureStack(nullptr,kStackSize);}
    void Fail(const char* message, uint64_t address) {
        if(fault.empty()){
            char detail[128]{};
            std::snprintf(detail,sizeof(detail),"%s at guest address 0x%llx",message,(unsigned long long)address);
            fault=detail;
        }
        if (jit) jit->HaltExecution(Dynarmic::HaltReason::MemoryAbort);
    }

    std::optional<uint32_t> MemoryReadCode(VAddr address) override {
        if (address == kReturnPC) return 0xd4000001u | (kReturnSVC << 5);
        loader::GuestThunk thunk{};
        if (loader::FindGuestThunk(address, &thunk)) return 0xd4000001u | (kThunkSVC << 5);
        uint32_t insn = 0;
        if (!vm::ReadGuest(address, &insn, sizeof(insn), true)) return std::nullopt;
        return insn;
    }
    template<class T> T Read(VAddr a) {
        T result{};
        if (!vm::ReadGuest(a, &result, sizeof(result))) Fail("Invalid guest read", a);
        return result;
    }
    template<class T> void Write(VAddr a, T value) {
        hle::os::WatchBeforeWrite(reinterpret_cast<void*>(a),sizeof(value));
        if (!vm::WriteGuest(a, &value, sizeof(value))) Fail("Invalid guest write", a);
    }
    template<class T> bool Exclusive(VAddr a, T value, T expected) {
        hle::os::WatchBeforeWrite(reinterpret_cast<void*>(a),sizeof(T));
        return vm::CompareWriteGuest(a, &expected, &value, sizeof(T));
    }
    uint8_t MemoryRead8(VAddr a) override { return Read<uint8_t>(a); }
    uint16_t MemoryRead16(VAddr a) override { return Read<uint16_t>(a); }
    uint32_t MemoryRead32(VAddr a) override { return Read<uint32_t>(a); }
    uint64_t MemoryRead64(VAddr a) override { return Read<uint64_t>(a); }
    Vector MemoryRead128(VAddr a) override { return Read<Vector>(a); }
    void MemoryWrite8(VAddr a, uint8_t v) override { Write(a,v); }
    void MemoryWrite16(VAddr a, uint16_t v) override { Write(a,v); }
    void MemoryWrite32(VAddr a, uint32_t v) override { Write(a,v); }
    void MemoryWrite64(VAddr a, uint64_t v) override { Write(a,v); }
    void MemoryWrite128(VAddr a, Vector v) override { Write(a,v); }
    bool MemoryWriteExclusive8(VAddr a, uint8_t v, uint8_t e) override { return Exclusive(a,v,e); }
    bool MemoryWriteExclusive16(VAddr a, uint16_t v, uint16_t e) override { return Exclusive(a,v,e); }
    bool MemoryWriteExclusive32(VAddr a, uint32_t v, uint32_t e) override { return Exclusive(a,v,e); }
    bool MemoryWriteExclusive64(VAddr a, uint64_t v, uint64_t e) override { return Exclusive(a,v,e); }
    bool MemoryWriteExclusive128(VAddr a, Vector v, Vector e) override { return Exclusive(a,v,e); }
    void InterpreterFallback(VAddr a,size_t count) override {
        // Narrow, real fallback for user-mode system/cache instructions.
        // Dynarmic handles the ordinary integer, SIMD and floating-point ISA.
        // Do not advance PC over unrecognized opcodes.
        for(size_t i=0;i<count;++i,a+=4){
            uint32_t ins=0;
            if(!vm::ReadGuest(a,&ins,sizeof(ins),true)){Fail("Cannot fetch interpreter instruction",a);return;}
            const uint32_t op=ins&~31u;const unsigned rt=ins&31u;
            const uint64_t value=rt==31?0:jit->GetRegister(rt);
            auto set=[&](uint64_t v){if(rt!=31)jit->SetRegister(rt,v);};
            switch(op){
            case 0xd50b7420u: { // DC ZVA: cache block zero (64 bytes)
                std::array<uint8_t,64> zeros{};
                const uint64_t addr=value&~uint64_t(63);
                hle::os::WatchBeforeWrite(reinterpret_cast<void*>(addr),zeros.size());
                if(!vm::WriteGuest(addr,zeros.data(),zeros.size())){Fail("DC ZVA invalid memory",addr);return;}
                break;
            }
            case 0xd50b7a20u: // DC CVAC
            case 0xd50b7b20u: // DC CVAU
            case 0xd50b7e20u: // DC CIVAC
                std::atomic_thread_fence(std::memory_order_seq_cst);break;
            case 0xd50b7520u: // IC IVAU
                NotifyCodeChanged();break;
            case 0xd53b0020u:set(0x8444c004);break; // CTR_EL0
            case 0xd53b00e0u:set(4);break; // DCZID_EL0
            case 0xd53be000u:set(19200000);break; // CNTFRQ_EL0
            case 0xd53be020u:case 0xd53be040u:set(GetCNTPCT());break;
            case 0xd53bd040u:set(tls);break;
            case 0xd53bd060u:set(tls_ro);break;
            case 0xd51bd040u:tls=value;break;
            default:
                if(ins==0xd503201fu)break; // NOP
                if((ins&0xfffff0ffu)==0xd503305fu){jit->ClearExclusiveState();break;} // CLREX
                if((ins&0xffc00000u)==0xf9800000u)break; // PRFM unsigned immediate (hint)
                char detail[96]{};
                std::snprintf(detail,sizeof(detail),"Unsupported interpreter opcode 0x%08x",ins);
                Fail(detail,a);return;
            }
            jit->SetPC(a+4);
        }
    }
    void InstructionCacheOperationRaised(Dynarmic::A64::InstructionCacheOperation,VAddr) override{NotifyCodeChanged();}
    void ExceptionRaised(VAddr a, Dynarmic::A64::Exception e) override {
        char detail[80]{};std::snprintf(detail,sizeof(detail),"AArch64 exception %u",unsigned(e));Fail(detail,a);
    }
    void CallSVC(uint32_t id) override {
        svc = id;
        // Dynarmic advances PC by four before calling the supervisor.
        svc_pc = jit->GetPC() - 4;
        jit->HaltExecution(Dynarmic::HaltReason::UserDefined1);
    }
    void AddTicks(uint64_t elapsed) override { ticks = elapsed >= ticks ? 0 : ticks - elapsed; }
    uint64_t GetTicksRemaining() override { return ticks; }
    uint64_t GetCNTPCT() override {
        auto ns = std::chrono::duration_cast<std::chrono::nanoseconds>(
            std::chrono::steady_clock::now().time_since_epoch()).count();
        const uint64_t n = ns > 0 ? uint64_t(ns) : 0;
        return (n / 1000000000) * 19200000 + (n % 1000000000) * 19200000 / 1000000000;
    }
    void Load(const Frame& f) {
        jit->SetRegisters(f.x); jit->SetVectors(f.v);
        jit->SetSP(f.sp); jit->SetPC(f.pc);
        jit->SetPstate(f.pstate); jit->SetFpcr(f.fpcr); jit->SetFpsr(f.fpsr);
    }
    void Save(Frame& f) {
        f.x = jit->GetRegisters(); f.v = jit->GetVectors();
        f.sp = jit->GetSP(); f.pc = jit->GetPC();
        f.pstate = jit->GetPstate(); f.fpcr = jit->GetFpcr(); f.fpsr = jit->GetFpsr();
    }
};

Context& CurrentContext() { thread_local Context context; return context; }
} // namespace

bool CurrentGuestStack(uintptr_t* base,size_t* size) {
    auto& c=CurrentContext();
    if(!c.jit||!c.EnsureStack())return false;
    *base=c.stack_low;*size=c.stack_high-c.stack_low;return true;
}
bool ConfigureGuestStack(void* supplied,size_t size){return CurrentContext().ConfigureStack(supplied,size);}
uintptr_t CurrentGuestReturnAddress() { return CurrentContext().active_return; }
uintptr_t CurrentGuestFrameAddress() { return CurrentContext().active_fp; }

void NotifyCodeChanged() {
    g_code_epoch.fetch_add(1,std::memory_order_acq_rel);
    auto& all=Jits();std::lock_guard lock(all.mutex);
    // Halt requests are thread-safe; translations are cleared on each owner
    // thread after Run returns. Never mutate another running JIT's code cache.
    for(auto* jit:all.jits)jit->HaltExecution(Dynarmic::HaltReason::UserDefined2);
}
bool ReadMemory(uint64_t address, void* out, size_t size) { return vm::ReadGuest(address, out, size); }
bool WriteMemory(uint64_t address,const void* in,size_t size){
    hle::os::WatchBeforeWrite(reinterpret_cast<void*>(address),size);return vm::WriteGuest(address,in,size);
}
bool CheckWritableMemory(uint64_t address,size_t size){
    hle::os::WatchBeforeWrite(reinterpret_cast<void*>(address),size);return vm::GuestWritable(address,size);
}

bool Execute(Frame& frame, std::string& error) {
    auto& c = CurrentContext();
    if (!c.jit || c.jit->IsExecuting()||!c.EnsureStack()) { error = "Cannot enter AArch64 translator or allocate guest stack"; return false; }
    if (!frame.pc || frame.pc == kReturnPC) { error = "Invalid guest entry"; return false; }
    const uint64_t low=c.stack_low,high=c.stack_high;
    if(!frame.sp)frame.sp=c.active_sp?c.active_sp:high;
    if(frame.sp<low||frame.sp>high||frame.sp%16){error="Invalid guest stack";return false;}
    if(!frame.stack_args.empty()){
        const auto bytes=frame.stack_args.size()*sizeof(uint64_t);
        const auto aligned=(bytes+15)&~size_t(15);
        if(aligned>frame.sp-low){error="Guest argument stack overflow";return false;}
        frame.sp-=aligned;
        if(!WriteMemory(frame.sp,frame.stack_args.data(),bytes)){error="Cannot initialize guest stack arguments";return false;}
        frame.stack_args.clear();
    }
    // Callback ABI: preserve the suspended guest's callee-saved registers
    // and floating-point control state. The first thread entry starts with
    // architectural reset values; independent subsequent calls keep FP state.
    if(c.active_frame){
        for(unsigned i=19;i<=29;++i)frame.x[i]=c.active_frame->x[i];
        for(unsigned i=8;i<=15;++i)frame.v[i]=c.active_frame->v[i];
        frame.fpcr=c.active_frame->fpcr;frame.fpsr=c.active_frame->fpsr;
    }else{
        frame.fpcr=c.thread_fpcr;frame.fpsr=c.thread_fpsr;
    }
    frame.x[30] = kReturnPC;
    c.Load(frame);

    for (;;) {
        const uint64_t epoch = g_code_epoch.load(std::memory_order_acquire);
        if (epoch != c.cached_epoch) { c.jit->ClearCache(); c.cached_epoch = epoch; }
        c.fault.clear(); c.svc = 0; c.svc_pc = 0; c.ticks = kSlice;
        const auto stop = c.jit->Run();
        c.Save(frame);
        if(!c.fault.empty()){char pc[40]{};std::snprintf(pc,sizeof(pc)," (PC=0x%llx)",(unsigned long long)frame.pc);error=c.fault+pc;return false;}
        if (Dynarmic::Has(stop, Dynarmic::HaltReason::MemoryAbort)) { error = "Guest memory abort"; return false; }
        if (!Dynarmic::Has(stop, Dynarmic::HaltReason::UserDefined1)) continue;
        if (c.svc == kReturnSVC && c.svc_pc == kReturnPC) {
            if(c.active_frame){c.active_frame->fpcr=frame.fpcr;c.active_frame->fpsr=frame.fpsr;}
            else{c.thread_fpcr=frame.fpcr;c.thread_fpsr=frame.fpsr;}
            return true;
        }
        loader::GuestThunk thunk{};
        if (c.svc != kThunkSVC || !loader::FindGuestThunk(c.svc_pc, &thunk)) {
            error="Unimplemented guest supervisor call "+std::to_string(c.svc)+" at "+std::to_string(c.svc_pc);return false;
        }

        // Dispatch only after Run has returned. A host HLE function can reenter
        // Execute() on this thread; the outer snapshot stays in frame.
        frame.x[16] = thunk.data;
        uint64_t resume = frame.x[30];
        // The guest's musl-compatible jmp_buf captures AArch64 registers,
        // never the host's C stack. Match arch/arm64/abi.S exactly.
        if (thunk.target == reinterpret_cast<uintptr_t>(&dsr_setjmp)) {
            std::array<uint64_t,22> buf{};
            for (size_t i=0;i<12;++i) buf[i]=frame.x[19+i];
            buf[13]=frame.sp;
            for (size_t i=0;i<8;++i) buf[14+i]=frame.v[8+i][0];
            if(!WriteMemory(frame.x[0],buf.data(),sizeof(buf))) {error="Invalid guest setjmp buffer";return false;}
            frame.x[0]=0;
        } else if(thunk.target == reinterpret_cast<uintptr_t>(&dsr_longjmp)) {
            std::array<uint64_t,22> buf{};
            const uint32_t value=uint32_t(frame.x[1]);
            if(!vm::ReadGuest(frame.x[0],buf.data(),sizeof(buf))) {error="Invalid guest longjmp buffer";return false;}
            // Never unwind through a suspended host ABI callback or a different
            // guest thread's stack. Those require a dedicated unwind contract.
            const uint64_t ceiling=c.active_sp?c.active_sp:high;
            if(buf[13]<low||buf[13]>ceiling||buf[13]%16) {error="Invalid cross-frame guest longjmp";return false;}
            for(size_t i=0;i<12;++i)frame.x[19+i]=buf[i];
            frame.sp=buf[13];
            for(size_t i=0;i<8;++i)frame.v[8+i][0]=buf[14+i];
            frame.x[0]=value?value:1;
            resume=frame.x[30];
        } else {
            struct ActiveScope {
                Context& c;uint64_t sp,ret,fp;Frame* prior;
                ActiveScope(Context& ctx,Frame& f):c(ctx),sp(c.active_sp),ret(c.active_return),fp(c.active_fp),prior(c.active_frame){
                    c.active_sp=f.sp;c.active_return=f.x[30];c.active_fp=f.x[29];c.active_frame=&f;
                }
                ~ActiveScope(){c.active_sp=sp;c.active_return=ret;c.active_fp=fp;c.active_frame=prior;}
            } scope(c,frame);
            bool ok=false;
            try{
                if(thunk.target==uintptr_t(&dsr_unimplemented_entry)) {
                    frame.x[0]=dsr_hle_unimplemented(thunk.data); ok=true;
                } else if(thunk.target==uintptr_t(&dsr_unimplemented_named_entry)) {
                    frame.x[0]=dsr_hle_unimplemented_named(reinterpret_cast<const char*>(thunk.data)); ok=true;
                } else ok=DispatchBridge(thunk.target,frame,error);
            }catch(const std::exception& e){error=std::string("Host HLE exception: ")+e.what();}
            catch(...){error="Unknown host HLE exception";}
            if (!ok) return false;
        }
        frame.pc = resume;
        c.Load(frame);
    }
}
} // namespace dsr::arch::x64
