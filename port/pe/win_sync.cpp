#include "host_api.h"
#include "win.h"

namespace vp {
namespace pe {
namespace {

constexpr int kHandles = 256;
Object* g_handles[kHandles];
constexpr uint64_t kHandleBase = 0x100, kThisThread = ~1ull;

struct Event : Object { bool manual, set; };
struct Mutex : Object { Thread* owner; uint32_t depth; };
struct Timer : Object { uint32_t at; bool armed; };
struct ThreadObject : Object { Thread* thread; };

int slot_of(void* h) {
    const uint64_t v = reinterpret_cast<uint64_t>(h);
    if (v < kHandleBase || v % 4) return -1;
    const uint64_t i = (v - kHandleBase) / 4;
    return i < static_cast<uint64_t>(kHandles) ? static_cast<int>(i) : -1;
}
bool grab(void* user) {
    Object* const o = static_cast<Object*>(user);
    switch (o->kind) {
        case Kind::Event: {
            Event* const e = static_cast<Event*>(o);
            const bool was = e->set;
            if (!e->manual) e->set = false;
            return was;
        }
        case Kind::Mutex: {
            Mutex* const m = static_cast<Mutex*>(o);
            if (m->owner && m->owner != thread_now()) return false;
            m->owner = thread_now();
            m->depth++;
            return true;
        }
        case Kind::Timer: {
            Timer* const t = static_cast<Timer*>(o);
            if (!t->armed || static_cast<int32_t>(clock_ms() - t->at) < 0) return false;
            t->armed = false;
            return true;
        }
        case Kind::Thread: return static_cast<ThreadObject*>(o)->thread->done;
        default: return true;
    }
}

void close_thread(Object* o) {
    Thread* const t = static_cast<ThreadObject*>(o)->thread;
    t->closed = true;
    if (t->done) t->used = false;
}

uint32_t WaitForSingleObjectEx(void* h, uint32_t ms, int) {
    Object* const o = handle_get(h);
    if (!o) return set_error(kErrBadHandle), kWaitFailed;
    if (o->kind == Kind::Timer && static_cast<Timer*>(o)->armed) {
        Timer* const t = static_cast<Timer*>(o);
        const int32_t left = static_cast<int32_t>(t->at - clock_ms());
        if (left > 0 && static_cast<uint32_t>(left) < ms) {
            if (thread_pause(&grab, o, static_cast<uint32_t>(left))) return kWaitOk;
            t->at = clock_ms();
            return grab(o) ? kWaitOk : kWaitTimeout;
        }
    }
    return thread_wait(&grab, o, ms) ? kWaitOk : kWaitTimeout;
}
uint32_t WaitForSingleObject(void* h, uint32_t ms) { return WaitForSingleObjectEx(h, ms, 0); }

struct Many { void* const* handles; uint32_t count; bool all; uint32_t got; };
bool grab_any(void* user) {
    Many* const m = static_cast<Many*>(user);
    for (uint32_t i = m->all ? m->got : 0; i < m->count; i++) {
        Object* const o = handle_get(m->handles[i]);
        const bool ok = o && grab(o);
        if (!m->all && ok) return m->got = i, true;
        if (m->all && !ok) return m->got = i, false;
    }
    return m->all && (m->got = 0, true);
}
uint32_t WaitForMultipleObjects(uint32_t count, void* const* handles, int all, uint32_t ms) {
    Many m{handles, count, all != 0, 0};
    return thread_wait(&grab_any, &m, ms) ? m.got : kWaitTimeout;
}

int CloseHandle(void* h) { return answer(handle_drop(h), kErrBadHandle); }
int DuplicateHandle(void*, void* from, void*, void** to, uint32_t, int, uint32_t options) {
    constexpr uint32_t kCloseSource = 1;
    Object* const o = handle_get(from);
    if (reinterpret_cast<uint64_t>(from) == kThisThread) {
        ThreadObject* const t = make_object<ThreadObject>(Kind::Thread);
        if (!t) return answer(false, kErrAccess);
        t->thread = thread_now();
        return *to = handle_of(t), 1;
    }
    if (!o) return answer(false, kErrBadHandle);
    if (options & kCloseSource) return *to = from, 1;
    for (int i = 0; i < kHandles; i++) {
        if (g_handles[i]) continue;
        g_handles[i] = o;
        o->refs++;
        *to = reinterpret_cast<void*>(kHandleBase + 4 * static_cast<uint64_t>(i));
        return 1;
    }
    return answer(false, kErrAccess);
}

void* CreateThread(void*, uint64_t, MsFn<uint32_t, void*> start, void* arg, uint32_t, uint32_t* id) {
    ThreadObject* const o = make_object<ThreadObject>(Kind::Thread);
    Thread* const t = o ? thread_create(start, arg) : nullptr;
    if (!t) {
        logf("[pe] no se pudo crear un hilo");
        if (o) CloseHandle(handle_of(o));
        return set_error(kErrAccess), nullptr;
    }
    o->thread = t;
    o->close = &close_thread;
    if (id) *id = t->id;
    return handle_of(o);
}
int GetExitCodeThread(void* h, uint32_t* code) {
    constexpr uint32_t kStillActive = 259;
    const ThreadObject* const o = handle_as<ThreadObject>(h, Kind::Thread);
    if (!o) return answer(false, kErrBadHandle);
    const Thread* const t = o->thread;
    return *code = t->done ? t->exit_code : kStillActive, 1;
}
void ExitThread(uint32_t code) { thread_exit(code); }
void FreeLibraryAndExitThread(void*, uint32_t code) { thread_exit(code); }
uint32_t GetCurrentThreadId() { return thread_current_id(); }
void* GetCurrentThread() { return reinterpret_cast<void*>(kThisThread); }
int SetThreadStackGuarantee(uint32_t*) { return 1; }
int IsThreadAFiber() { return !thread_is_hook() && thread_now() == thread_game(); }
int32_t SetThreadDescription(void*, const wchar_t*) { return 0; }
int SetThreadPriority(void*, int) { return 1; }

bool never(void*) { return false; }
void Sleep(uint32_t ms) { ms ? static_cast<void>(thread_pause(&never, nullptr, ms)) : static_cast<void>(thread_yield(0)); }
uint32_t SleepEx(uint32_t ms, int) { return Sleep(ms), 0; }
int SwitchToThread() { return thread_yield(0); }

template <class T> void* give(T* o) { return o ? handle_of(o) : (set_error(kErrAccess), nullptr); }
void* CreateEventW(void*, int manual, int set, const wchar_t*);
void* CreateEventA(void*, int manual, int set, const char*) { return CreateEventW(nullptr, manual, set, nullptr); }
void* CreateEventW(void*, int manual, int set, const wchar_t*) {
    Event* const e = make_object<Event>(Kind::Event);
    if (e) e->manual = manual != 0, e->set = set != 0;
    return give(e);
}
int SetEvent(void* h) {
    Event* const e = handle_as<Event>(h, Kind::Event);
    if (e) e->set = true;
    return answer(e != nullptr, kErrBadHandle);
}
int ResetEvent(void* h) {
    Event* const e = handle_as<Event>(h, Kind::Event);
    if (e) e->set = false;
    return answer(e != nullptr, kErrBadHandle);
}
void* CreateMutexA(void*, int owned, const char*) {
    Mutex* const m = make_object<Mutex>(Kind::Mutex);
    if (m && owned) m->owner = thread_now(), m->depth = 1;
    if (m) set_error(kErrNone);
    return give(m);
}
void* CreateMutexW(void* s, int owned, const wchar_t*) { return CreateMutexA(s, owned, nullptr); }
int ReleaseMutex(void* h) {
    Mutex* const m = handle_as<Mutex>(h, Kind::Mutex);
    if (!m || m->owner != thread_now()) return answer(false, kErrAccess);
    if (--m->depth == 0) m->owner = nullptr;
    return 1;
}
void* CreateWaitableTimerExW(void*, const wchar_t*, uint32_t, uint32_t) { return give(make_object<Timer>(Kind::Timer)); }
void* OpenEventW(uint32_t, int, const wchar_t*) { return set_error(kErrFileNotFound), nullptr; }
int SetWaitableTimer(void* h, const int64_t* due, int32_t, void*, void*, int) {
    constexpr int64_t kTicksPerMs = 10000;
    Timer* const t = handle_as<Timer>(h, Kind::Timer);
    if (!t) return answer(false, kErrBadHandle);
    t->at = clock_ms() + (*due < 0 ? static_cast<uint32_t>((-*due + kTicksPerMs - 1) / kTicksPerMs) : 0);
    t->armed = true;
    return 1;
}

struct Watch { const volatile void* at; const void* old; uint64_t size; };
bool changed(void* user) {
    const Watch* const w = static_cast<Watch*>(user);
    return memcmp(const_cast<const void*>(w->at), w->old, w->size) != 0;
}
int WaitOnAddress(const volatile void* at, void* old, uint64_t size, uint32_t ms) {
    constexpr uint32_t kTimeoutError = 1460;
    Watch w{at, old, size};
    return answer(thread_wait(&changed, &w, ms), kTimeoutError);
}
void WakeByAddressSingle(void*) {}
void WakeByAddressAll(void*) {}

bool word_free(void* at) { return __atomic_load_n(static_cast<uint64_t*>(at), __ATOMIC_ACQUIRE) == 0; }
bool word_shareable(void* at) { return (__atomic_load_n(static_cast<uint64_t*>(at), __ATOMIC_ACQUIRE) & 1ull) == 0; }
uint8_t TryAcquireSRWLockExclusive(uint64_t* lock) {
    uint64_t expected = 0;
    return __atomic_compare_exchange_n(lock, &expected, 1ull, false, __ATOMIC_ACQUIRE, __ATOMIC_RELAXED) ? 1 : 0;
}
uint8_t TryAcquireSRWLockShared(uint64_t* lock) {
    uint64_t cur = __atomic_load_n(lock, __ATOMIC_RELAXED);
    for (;;) {
        if (cur & 1ull) return 0;
        if (__atomic_compare_exchange_n(lock, &cur, cur + 2ull, false, __ATOMIC_ACQUIRE, __ATOMIC_RELAXED)) return 1;
    }
}
void AcquireSRWLockExclusive(uint64_t* lock) {
    for (;;) {
        if (TryAcquireSRWLockExclusive(lock)) return;
        if (thread_is_hook()) {
            __builtin_ia32_pause();
        } else if (!thread_wait(&word_free, lock, kForever)) {
            for (int i = 0; i < 1000000; i++) {
                if (TryAcquireSRWLockExclusive(lock)) return;
                __builtin_ia32_pause();
            }
            if (__atomic_load_n(lock, __ATOMIC_ACQUIRE))
                logf("[pe] cerrojo ocupado donde no se puede esperar: sigo sin el");
            __atomic_store_n(lock, 1ull, __ATOMIC_RELEASE);
            return;
        }
    }
}
void ReleaseSRWLockExclusive(uint64_t* lock) { __atomic_store_n(lock, 0ull, __ATOMIC_RELEASE); }
void AcquireSRWLockShared(uint64_t* lock) {
    for (;;) {
        if (TryAcquireSRWLockShared(lock)) return;
        if (thread_is_hook()) {
            __builtin_ia32_pause();
        } else if (!thread_wait(&word_shareable, lock, kForever)) {
            for (int i = 0; i < 1000000; i++) {
                if (TryAcquireSRWLockShared(lock)) return;
                __builtin_ia32_pause();
            }
            if (__atomic_load_n(lock, __ATOMIC_ACQUIRE) & 1ull)
                logf("[pe] cerrojo ocupado donde no se puede esperar: sigo sin el");
            __atomic_fetch_add(lock, 2ull, __ATOMIC_ACQ_REL);
            return;
        }
    }
}
void ReleaseSRWLockShared(uint64_t* lock) {
    uint64_t cur = __atomic_load_n(lock, __ATOMIC_RELAXED);
    while (cur >= 2ull && !__atomic_compare_exchange_n(lock, &cur, cur - 2ull, false, __ATOMIC_RELEASE, __ATOMIC_RELAXED)) {}
}
uint32_t no_thread(void*) { return ~0u; }
void zero_word(uint64_t* word) { __atomic_store_n(word, 0ull, __ATOMIC_RELEASE); }

constexpr uint32_t kOnceCheckOnly = 1, kOnceAsync = 2, kOnceInitFailed = 4, kErrGenFailure = 31;
constexpr uint64_t kOncePending = 1, kOnceDone = 2, kOnceMask = 3;
bool once_settled(void* at) { return __atomic_load_n(static_cast<uint64_t*>(at), __ATOMIC_ACQUIRE) != kOncePending; }
int InitOnceBeginInitialize(uint64_t* once, uint32_t flags, int* pending, void** context) {
    if (!once || !pending) return answer(false, kErrBadParameter);
    if ((flags & ~(kOnceCheckOnly | kOnceAsync)) || ((flags & kOnceCheckOnly) && (flags & kOnceAsync)))
        return answer(false, kErrBadParameter);
    for (;;) {
        uint64_t cur = __atomic_load_n(once, __ATOMIC_ACQUIRE);
        if ((cur & kOnceMask) == kOnceDone) {
            *pending = 0;
            if (context) *context = reinterpret_cast<void*>(cur & ~kOnceMask);
            return 1;
        }
        if (flags & kOnceCheckOnly) return *pending = 0, answer(false, kErrGenFailure);
        if (flags & kOnceAsync) {
            *pending = 1;
            return 1;
        }
        if (cur == kOncePending) {
            if (thread_is_hook()) {
                __builtin_ia32_pause();
                continue;
            }
            if (!thread_wait(&once_settled, once, kForever)) return *pending = 0, answer(false, kErrAccess);
            continue;
        }
        if (cur != 0) return *pending = 0, answer(false, kErrAccess);
        if (__atomic_compare_exchange_n(once, &cur, kOncePending, false, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE)) {
            *pending = 1;
            return 1;
        }
    }
}
int InitOnceComplete(uint64_t* once, uint32_t flags, void* context) {
    if (!once || (flags & ~(kOnceAsync | kOnceInitFailed)) || ((flags & kOnceAsync) && (flags & kOnceInitFailed)))
        return answer(false, kErrBadParameter);
    if (flags & kOnceInitFailed) {
        uint64_t expected = kOncePending;
        return answer(__atomic_compare_exchange_n(once, &expected, 0ull, false, __ATOMIC_RELEASE, __ATOMIC_RELAXED), kErrBadParameter);
    }
    const uint64_t bits = reinterpret_cast<uint64_t>(context);
    if ((bits & kOnceMask) != 0) return answer(false, kErrBadParameter);
    const uint64_t desired = bits | kOnceDone;
    const uint64_t expect_state = (flags & kOnceAsync) ? 0ull : kOncePending;
    uint64_t cur = expect_state;
    return answer(__atomic_compare_exchange_n(once, &cur, desired, false, __ATOMIC_RELEASE, __ATOMIC_ACQUIRE), kErrBadParameter);
}
int InitOnceExecuteOnce(uint64_t* once, MsFn<int, uint64_t*, void*, void**> fn, void* given, void** context) {
    if (!fn) return answer(false, kErrBadParameter);
    int pending = 0;
    if (!InitOnceBeginInitialize(once, 0, &pending, context)) return 0;
    if (!pending) return 1;
    void* ctx = nullptr;
    const bool ok = fn(once, given, &ctx) != 0;
    if (ok && InitOnceComplete(once, 0, ctx)) {
        if (context) *context = ctx;
        return 1;
    }
    InitOnceComplete(once, kOnceInitFailed, nullptr);
    return 0;
}
void GetCurrentThreadStackLimits(uint64_t* low, uint64_t* high) { thread_stack_limits(low, high); }

struct PoolWork { MsFn<void, void*, void*> fn; void* ctx; };
constexpr int kPoolQueue = 32;
PoolWork g_pool_queue[kPoolQueue];
int g_pool_head, g_pool_count;
Thread* g_pool_worker;
uint32_t g_pool_lock;
VP_MS uint32_t pool_run(void*) {
    for (;;) {
        PoolWork w{};
        {
            const SpinGuard guard(&g_pool_lock);
            if (g_pool_count <= 0) {
                g_pool_worker = nullptr;
                break;
            }
            w = g_pool_queue[g_pool_head];
            g_pool_head = (g_pool_head + 1) % kPoolQueue;
            __atomic_store_n(&g_pool_count, g_pool_count - 1, __ATOMIC_RELEASE);
        }
        w.fn(nullptr, w.ctx);
        thread_breathe();
    }
    thread_now()->closed = true;
    return 0;
}
int TrySubmitThreadpoolCallback(MsFn<void, void*, void*> fn, void* ctx, void*) {
    if (!fn) return answer(false, kErrBadParameter);
    if (thread_is_hook()) return answer(false, kErrAccess);
    const SpinGuard guard(&g_pool_lock);
    if (g_pool_worker && g_pool_worker->done) g_pool_worker->used = false, g_pool_worker = nullptr;
    if (g_pool_count >= kPoolQueue) return answer(false, kErrNoMemory);
    const int tail = (g_pool_head + g_pool_count) % kPoolQueue;
    g_pool_queue[tail] = {fn, ctx};
    __atomic_store_n(&g_pool_count, g_pool_count + 1, __ATOMIC_RELEASE);
    if (!g_pool_worker) {
        g_pool_worker = thread_create(&pool_run, nullptr);
        if (!g_pool_worker) {
            __atomic_store_n(&g_pool_count, g_pool_count - 1, __ATOMIC_RELEASE);
            return answer(false, kErrAccess);
        }
    }
    return 1;
}

struct Critical { void* debug; int32_t locks, depth; uint64_t owner; void* semaphore; uint64_t spins; };
static_assert(sizeof(Critical) == 40, "CRITICAL_SECTION");
int critical_init(Critical* c) { return *c = {nullptr, -1, 0, 0, nullptr, 0}, 1; }
void InitializeCriticalSection(Critical* c) { critical_init(c); }
int InitializeCriticalSectionAndSpinCount(Critical* c, uint32_t) { return critical_init(c); }
int InitializeCriticalSectionEx(Critical* c, uint32_t, uint32_t) { return critical_init(c); }
bool try_enter_critical(Critical* c, uint64_t me) {
    if (__atomic_load_n(&c->owner, __ATOMIC_RELAXED) == me) {
        c->depth++;
        return true;
    }
    uint64_t expected = 0;
    if (!__atomic_compare_exchange_n(&c->owner, &expected, me, false, __ATOMIC_ACQUIRE, __ATOMIC_RELAXED)) return false;
    c->depth = 1;
    return true;
}
void EnterCriticalSection(Critical* c) {
    const uint64_t me = thread_current_id();
    for (;;) {
        if (try_enter_critical(c, me)) return;
        if (thread_is_hook()) {
            __builtin_ia32_pause();
        } else if (!thread_wait(&word_free, &c->owner, kForever)) {
            const uint64_t owner = __atomic_load_n(&c->owner, __ATOMIC_ACQUIRE);
            if (owner == 0) continue;
            if (owner >= 0x2000u) {
                __builtin_ia32_pause();
                continue;
            }
            logf("[pe] cerrojo ocupado donde no se puede esperar: sigo sin el");
            __atomic_store_n(&c->owner, me, __ATOMIC_RELEASE);
            c->depth = 1;
            return;
        }
    }
}
int TryEnterCriticalSection(Critical* c) { return try_enter_critical(c, thread_current_id()); }
void LeaveCriticalSection(Critical* c) {
    if (__atomic_load_n(&c->owner, __ATOMIC_RELAXED) != thread_current_id()) return;
    if (--c->depth <= 0) {
        c->depth = 0;
        __atomic_store_n(&c->owner, 0ull, __ATOMIC_RELEASE);
    }
}
void DeleteCriticalSection(Critical* c) { critical_init(c); }

struct Turn { uint64_t* count; uint64_t seen; };
bool turned(void* user) {
    const Turn* const t = static_cast<Turn*>(user);
    return __atomic_load_n(t->count, __ATOMIC_ACQUIRE) != t->seen;
}
bool wait_turn(Turn* t, uint32_t ms) {
    if (!thread_is_hook()) return thread_wait(&turned, t, ms);
    const uint64_t start = real_us();
    const uint64_t limit = ms == kForever ? ~0ull : uint64_t{ms} * 1000ull;
    for (;;) {
        if (turned(t)) return true;
        if (ms != kForever && real_us() - start >= limit) return false;
        __builtin_ia32_pause();
    }
}
void WakeAllConditionVariable(uint64_t* v) { __atomic_fetch_add(v, 1ull, __ATOMIC_RELEASE); }
int SleepConditionVariableSRW(uint64_t* v, uint64_t* lock, uint32_t ms, uint32_t flags) {
    const bool shared = (flags & 1u) != 0;
    Turn t{v, __atomic_load_n(v, __ATOMIC_ACQUIRE)};
    if (shared) ReleaseSRWLockShared(lock);
    else ReleaseSRWLockExclusive(lock);
    const bool ok = wait_turn(&t, ms);
    if (shared) AcquireSRWLockShared(lock);
    else AcquireSRWLockExclusive(lock);
    return answer(ok, 1460);
}
int SleepConditionVariableCS(uint64_t* v, Critical* c, uint32_t ms) {
    Turn t{v, __atomic_load_n(v, __ATOMIC_ACQUIRE)};
    LeaveCriticalSection(c);
    const bool ok = wait_turn(&t, ms);
    EnterCriticalSection(c);
    return answer(ok, 1460);
}

uint32_t FlsAlloc(void*) {
    static uint32_t next = 0;
    uint32_t cur = __atomic_load_n(&next, __ATOMIC_RELAXED);
    while (cur < kFlsSlots) {
        if (__atomic_compare_exchange_n(&next, &cur, cur + 1u, false, __ATOMIC_ACQ_REL, __ATOMIC_RELAXED))
            return cur;
    }
    return ~0u;
}
int FlsFree(uint32_t) { return 1; }
int FlsSetValue(uint32_t i, void* v) { return i < kFlsSlots ? (thread_fls_slots()[i] = v, 1) : 0; }
void* FlsGetValue(uint32_t i) { return i < kFlsSlots ? thread_fls_slots()[i] : nullptr; }
void InitializeSListHead(uint64_t* head) { head[0] = head[1] = 0; }
void* InterlockedFlushSList(uint64_t* head) {
    void* const first = reinterpret_cast<void*>(head[1] & ~0xfull);
    return InitializeSListHead(head), first;
}

const Row kRows[] = {
    VP_ROW(WaitForSingleObject), VP_ROW(WaitForSingleObjectEx), VP_ROW(WaitForMultipleObjects), VP_ROW(CloseHandle),
    VP_ROW(DuplicateHandle), VP_ROW(CreateThread), VP_ROW(ExitThread), VP_ROW(GetExitCodeThread), VP_ROW(FreeLibraryAndExitThread), VP_ROW(GetCurrentThreadId), VP_ROW(GetCurrentThread),
    VP_ROW(SetThreadStackGuarantee), VP_ROW(IsThreadAFiber), VP_ROW(SetThreadDescription), VP_ROW(SetThreadPriority),
    VP_ROW(Sleep), VP_ROW(SleepEx), VP_ROW(SwitchToThread), VP_ROW(CreateEventW), VP_ROW(OpenEventW), VP_ROW(CreateMutexW), VP_ROW(SetEvent), VP_ROW(ResetEvent),
    VP_ROW(CreateMutexA), VP_ROW(ReleaseMutex), VP_ROW(CreateWaitableTimerExW), VP_ROW(SetWaitableTimer),
    VP_ROW(WaitOnAddress), VP_ROW(WakeByAddressSingle), VP_ROW(WakeByAddressAll), VP_ROW(FlsAlloc), VP_ROW(FlsFree),
    VP_ROW(FlsSetValue), VP_ROW(FlsGetValue), VP_ROW_AS("TlsAlloc", FlsAlloc), VP_ROW_AS("TlsFree", FlsFree),
    VP_ROW_AS("TlsSetValue", FlsSetValue), VP_ROW_AS("TlsGetValue", FlsGetValue), VP_ROW(InitializeSListHead),
    VP_ROW(InterlockedFlushSList), VP_ROW(AcquireSRWLockExclusive), VP_ROW(ReleaseSRWLockExclusive), VP_ROW(TryAcquireSRWLockExclusive), VP_ROW(TryAcquireSRWLockShared), VP_ROW_AS("InitializeSRWLock", zero_word),
    VP_ROW_AS("InitializeConditionVariable", zero_word), VP_ROW_AS("InitOnceInitialize", zero_word), VP_ROW(InitOnceExecuteOnce), VP_ROW(InitOnceBeginInitialize), VP_ROW(InitOnceComplete),
    VP_ROW(GetCurrentThreadStackLimits), VP_ROW(TrySubmitThreadpoolCallback), VP_ROW(CreateEventA),
    VP_ROW(AcquireSRWLockShared), VP_ROW(ReleaseSRWLockShared), VP_ROW_AS("SuspendThread", no_thread), VP_ROW_AS("ResumeThread", no_thread),
    VP_ROW(InitializeCriticalSection), VP_ROW(InitializeCriticalSectionAndSpinCount), VP_ROW(InitializeCriticalSectionEx),
    VP_ROW(EnterCriticalSection), VP_ROW(TryEnterCriticalSection), VP_ROW(LeaveCriticalSection), VP_ROW(DeleteCriticalSection),
    VP_ROW(WakeAllConditionVariable), VP_ROW_AS("WakeConditionVariable", WakeAllConditionVariable),
    VP_ROW(SleepConditionVariableSRW), VP_ROW(SleepConditionVariableCS),
};
const Table kTable = table_of(kRows);

}

bool handle_add(Object* o) {
    for (Object*& slot : g_handles)
        if (!slot) return slot = o, true;
    return false;
}
Object* handle_get(void* h) {
    const int i = slot_of(h);
    return i < 0 ? nullptr : g_handles[i];
}
void* handle_of(const Object* o) {
    for (int i = 0; i < kHandles; i++)
        if (g_handles[i] == o) return reinterpret_cast<void*>(kHandleBase + 4 * static_cast<uint64_t>(i));
    return nullptr;
}
bool handle_drop(void* h) {
    Object* const o = handle_get(h);
    if (!o) return false;
    g_handles[slot_of(h)] = nullptr;
    if (--o->refs == 0) {
        if (o->close) o->close(o);
        free(o);
    }
    return true;
}
const Table* sync_table() { return &kTable; }
void sync_frame() {
    if (__atomic_load_n(&g_pool_count, __ATOMIC_ACQUIRE) <= 0) return;
    const SpinGuard guard(&g_pool_lock);
    if (g_pool_worker && g_pool_worker->done) g_pool_worker->used = false, g_pool_worker = nullptr;
    if (g_pool_count > 0 && !g_pool_worker) g_pool_worker = thread_create(&pool_run, nullptr);
}

}
}
