// Tests for the libSceFios2 completion-callback contract.
//
// ABI pinned from the game's own completion trampoline (file-vaddr
// 0x202ea0) AND its end consumer (session 22: the handler writes its
// 4th argument, rcx, to the op's result code at +0x7c — an argument the
// trampoline forwards without ever setting it; the wrapper-level pin
// alone misses it). Session 28 (ADR-016 revision): ARG2 IS THE FIOS2
// OP HANDLE - the end consumer feeds it to sceFiosOpGetActualCount /
// sceFiosOpDelete (thunks 0xa69100 / 0xa690f0); a status value cannot
// be a handle:
//   cb(rdi = attr.userPtr, esi = opHandle, edx = event, ecx = code) -> int32
// with event == 1 delivered exactly once when the op completes (the
// trampoline's `cmp edx, 1` gate ignores every other event), opHandle =
// the op this completion belongs to (0 when a synchronous entry fires
// without an op), and code == 0 on success / the negative Fios2 error
// otherwise. The trampoline
// arg1 plays the exact role of the game's job object (identical
// [x+0x18] -> lock inc [+0x10] pattern as the dispatcher at 0x202d33),
// i.e. arg1 is the attr's userPtr.
//
// Without this fire the game's workload state machines never advance
// (the boot's asset stage drains forever) — see PROGRESS.md session 19.
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <string>

#include "base/sysv.h"
#include "hle/fios2_core.h"
#include "hle/fios2_completion.h"
#include "hle/fios2_handles.h"
#include "hle/fios2_mount.h"
#include "hle/fios2_types.h"
#include "hle/libfios2.h"
#include "nids/import_registry.h"
#include "nids/nid_derive.h"
#include "host/tp.h"
#include "loader/tls_template.h"
#include "test_harness.h"
#include <vector>

namespace {

struct CallRecord {
    int calls = 0;
    void* userPtr = nullptr;
    int32_t opHandle = -1;  // arg2: the fios2 op handle (0 = sync entry)
    int32_t event = -1;
    int32_t code = INT32_MIN;
};
CallRecord g_rec;

int32_t FL_SYSV_ABI Recorder(void* userPtr, int32_t opHandle, int32_t event,
                             int32_t code) {
    ++g_rec.calls;
    g_rec.userPtr = userPtr;
    g_rec.opHandle = opHandle;
    g_rec.event = event;
    g_rec.code = code;
    return 0;
}

struct Fixture {
    std::filesystem::path dir;
    Fixture() {
        fl::hle::Fios2ResetForTest();
        g_rec = CallRecord{};
        dir = std::filesystem::temp_directory_path() / "fios2_callback_test";
        std::filesystem::create_directories(dir / "art");
        std::ofstream f(dir / "art" / "x.bin", std::ios::binary);
        f << "hello world";
        fl::hle::Fios2Mount mount;
        CHECK(mount.AddLayer(dir.string()));
        fl::hle::Fios2SetMount(mount);
        CHECK_EQ(fl::hle::Fios2Init(nullptr), 0);
        fl::hle::Fios2CompletionReset();  // test isolation (deferred delivery)
    }
    ~Fixture() {
        fl::hle::Fios2CompletionReset();  // test isolation (deferred delivery)
        fl::hle::Fios2Terminate();
        std::error_code ec;
        std::filesystem::remove_all(dir, ec);
    }
    fl::hle::Fios2OpAttr Attr() {
        fl::hle::Fios2OpAttr a;
        a.callback = &Recorder;
        a.userPtr = reinterpret_cast<void*>(static_cast<uintptr_t>(0x1234));
        return a;
    }
};

TEST(fios2_callback_fires_on_open_success) {
    Fixture fx;
    fl::hle::Fios2OpAttr attr = fx.Attr();
    uint32_t fh = 0;
    CHECK_EQ(fl::hle::Fios2FHOpenSync(&attr, &fh, "art/x.bin", nullptr), 0);
    fl::hle::Fios2PumpCompletions();  // deferred delivery (ADR-014 rev)
    CHECK_EQ(g_rec.calls, 1);
    CHECK(g_rec.userPtr == attr.userPtr);
    CHECK_EQ(g_rec.opHandle, 0);  // sync entries carry no op handle
    CHECK_EQ(g_rec.event, 1);
    // The 4th argument (an invisible rcx passthrough to the game's
    // handler) is the RESULT CODE: 0 on success. Unset, it arrives as
    // host garbage and the handler records it as an op error (session
    // 21: the shader workload aborted on a stack fragment).
    CHECK_EQ(g_rec.code, 0);
}

TEST(fios2_archive_buffer_size_returns_op_and_deferred_size) {
    Fixture fx;
    fl::nids::Registry reg;
    fl::hle::InstallLibFios2(&reg);
    using Fn = fl::hle::Fios2Op(FL_SYSV_ABI*)(const void*, const char*, const void*);
    auto fn = reinterpret_cast<Fn>(reg.Resolve({"libSceFios2", "libSceFios2",
        fl::nids::NidValue("sceFiosArchiveGetMountBufferSize")}));
    CHECK(fn != nullptr);
    if (!fn) return;
    const auto attr = fx.Attr();
    const auto op = fn(&attr, "/app0/art/x.bin", nullptr);
    CHECK(op > 0);
    CHECK_EQ(g_rec.calls, 0);
    CHECK_EQ(fl::hle::Fios2OpWait(op), 0);
    CHECK_EQ(fl::hle::Fios2OpGetActualCount(op), 0x1000);
    fl::hle::Fios2PumpCompletions();
    CHECK_EQ(g_rec.calls, 1);
    CHECK_EQ(g_rec.opHandle, op);
    CHECK_EQ(g_rec.code, 0);
}

TEST(fios2_archive_mount_defers_failure_to_operation_callback) {
    Fixture fx;
    fl::nids::Registry reg;
    fl::hle::InstallLibFios2(&reg);
    using Fn = fl::hle::Fios2Op(FL_SYSV_ABI*)(const void*, int32_t*, const char*,
        const char*, void*, int64_t, const void*);
    auto fn = reinterpret_cast<Fn>(reg.Resolve({"libSceFios2", "libSceFios2",
        fl::nids::NidValue("sceFiosArchiveMount")}));
    CHECK(fn != nullptr);
    if (!fn) return;
    auto attr = fx.Attr();
    int32_t mount = -1;
    const auto op = fn(&attr, &mount, "/app0/art/missing.psarc", "/in_archive",
                       nullptr, 0, nullptr);
    CHECK(op > 0);
    CHECK_EQ(g_rec.calls, 0);
    CHECK(fl::hle::Fios2OpWait(op) < 0);
    fl::hle::Fios2PumpCompletions();
    CHECK_EQ(g_rec.calls, 1);
    CHECK_EQ(g_rec.opHandle, op);
    CHECK(g_rec.code < 0);
    CHECK(attr.callback == &Recorder);
}

TEST(fios2_archive_unmount_completes_an_invalid_handle) {
    Fixture fx;
    const auto attr = fx.Attr();
    const auto op = fl::hle::SceFiosArchiveUnmount(&attr, 0);
    CHECK(op > 0);
    CHECK_EQ(g_rec.calls, 0);
    const auto status = fl::hle::Fios2OpWait(op);
    CHECK(status < 0);
    fl::hle::Fios2PumpCompletions();
    CHECK_EQ(g_rec.calls, 1);
    CHECK(g_rec.userPtr == attr.userPtr);
    CHECK_EQ(g_rec.opHandle, op);
    CHECK_EQ(g_rec.event, 1);
    CHECK_EQ(g_rec.code, status);
}

TEST(fios2_stat_import_returns_metadata_and_defers_completion) {
    Fixture fx;
    fl::nids::Registry reg;
    fl::hle::InstallLibFios2(&reg);
    using StatFn = fl::hle::Fios2Op(FL_SYSV_ABI*)(const void*, const char*, void*);
    const auto stat = reinterpret_cast<StatFn>(
        reg.Resolve({"libSceFios2", "libSceFios2", fl::nids::NidValue("sceFiosStat")}));
    CHECK(stat != nullptr);
    if (!stat) return;
    struct {
        uint64_t fields[10]{};
        uint64_t canary = 0xfeedface;
    } output;
    const auto attr = fx.Attr();
    const auto op = stat(&attr, "/app0/art/x.bin", &output);
    CHECK(op > 0);
    CHECK_EQ(g_rec.calls, 0);
    CHECK_EQ(fl::hle::Fios2OpWait(op), 0);
    CHECK_EQ(output.fields[0], 11u);
    CHECK(output.fields[2] > 0);
    CHECK_EQ(output.canary, 0xfeedfaceu);
    fl::hle::Fios2PumpCompletions();
    CHECK_EQ(g_rec.calls, 1);
    CHECK_EQ(g_rec.opHandle, op);
    CHECK_EQ(g_rec.event, 1);
    CHECK_EQ(g_rec.code, 0);

    const uint64_t initialModified = output.fields[2];
    const auto path = fx.dir / "art" / "x.bin";
    const auto initialTime = std::filesystem::last_write_time(path);
    std::filesystem::last_write_time(path, initialTime + std::chrono::seconds{10});
    stat(nullptr, "/app0/art/x.bin", &output);
    CHECK_EQ(output.fields[2] - initialModified, 10'000'000'000ull);

    const auto missing = stat(&attr, "/app0/art/missing.bin", &output);
    CHECK(missing > 0);
    CHECK_EQ(g_rec.calls, 1);
    fl::hle::Fios2PumpCompletions();
    CHECK_EQ(g_rec.calls, 2);
    CHECK_EQ(g_rec.opHandle, missing);
    CHECK_EQ(static_cast<uint32_t>(g_rec.code), 0x80820005u);
    CHECK_EQ(fl::hle::Fios2OpWait(missing), g_rec.code);
}

TEST(fios2_callback_fires_on_open_error_with_status) {
    Fixture fx;
    fl::hle::Fios2OpAttr attr = fx.Attr();
    uint32_t fh = 0;
    CHECK(fl::hle::Fios2FHOpenSync(&attr, &fh, "art/none.bin", nullptr) != 0);
    fl::hle::Fios2PumpCompletions();  // deferred delivery (ADR-014 rev)
    CHECK_EQ(g_rec.calls, 1);
    CHECK(g_rec.userPtr == attr.userPtr);
    CHECK_EQ(g_rec.opHandle, 0);  // sync entries carry no op handle
    CHECK_EQ(g_rec.event, 1);
    CHECK_EQ(g_rec.code, fl::hle::kFiosErrorEnoent);  // failure carries the error
}

TEST(fios2_callback_null_attr_and_null_callback_are_safe) {
    Fixture fx;
    uint32_t fh = 0;
    CHECK_EQ(fl::hle::Fios2FHOpenSync(nullptr, &fh, "art/x.bin", nullptr), 0);
    fl::hle::Fios2OpAttr attr{};  // callback == nullptr
    CHECK_EQ(fl::hle::Fios2FHOpenSync(&attr, &fh, "art/x.bin", nullptr), 0);
    CHECK_EQ(g_rec.calls, 0);
}

TEST(fios2_submit_pread_is_positional_and_fires_the_callback_code) {
    // Call-site pinned (session 23, guest 0x20488a):
    //   sceFiosFHPread(attr, fh, buf, size, offset) — attr-first 5-arg,
    //   the attr carries a callback. Positional: the fh cursor must NOT
    //   move. Fires the completion callback exactly once with code =
    //   status (ADR-016's 4th argument).
    Fixture fx;
    fl::hle::Fios2OpAttr attr = fx.Attr();
    uint32_t fh = 0;
    CHECK_EQ(fl::hle::Fios2FHOpenSync(nullptr, &fh, "art/x.bin", nullptr), 0);
    g_rec = CallRecord{};
    char buf[8] = {};
    const fl::hle::Fios2Op op =
        fl::hle::Fios2SubmitPread(&attr, fh, buf, 3, 4);
    CHECK(op > 0);
    CHECK_EQ(std::string(buf, 3), "o w");  // "hello world" bytes 4..6
    CHECK_EQ(fl::hle::Fios2FHTell(fh), 0);  // cursor unmoved
    CHECK_EQ(fl::hle::Fios2OpGetActualCount(op), 3);
    fl::hle::Fios2PumpCompletions();  // deferred delivery (ADR-014 rev)
    CHECK_EQ(g_rec.calls, 1);
    CHECK_EQ(g_rec.code, 0);  // the 4th argument carries the result code
    CHECK_EQ(fl::hle::Fios2OpWait(op), 0);
}

TEST(fios2_submit_pread_bad_fh_fires_the_error_code) {
    Fixture fx;
    fl::hle::Fios2OpAttr attr = fx.Attr();
    g_rec = CallRecord{};
    char buf[8] = {};
    const fl::hle::Fios2Op op =
        fl::hle::Fios2SubmitPread(&attr, 999, buf, 3, 0);
    CHECK(op > 0);
    fl::hle::Fios2PumpCompletions();  // deferred delivery (ADR-014 rev)
    CHECK_EQ(g_rec.calls, 1);
    CHECK_EQ(g_rec.code, fl::hle::kFiosErrorEbadf);  // the callback reports it
    CHECK_EQ(fl::hle::Fios2OpWait(op), fl::hle::kFiosErrorEbadf);
}

TEST(fios2_seek_family_is_attr_less_and_never_fires_callbacks) {
    // Call-site pinned (session 21): sceFiosFHSeek/FHTell/FHGetSize take
    // the FH FIRST and no attr (`mov edi, [obj+0xc]; movsxd rsi, esi;
    // mov edx, 1; call seek`). They are synchronous queries — no
    // completion callback ever fires. An attr-first shape shifts the
    // arguments and fired the callback on the handle value (the
    // shader-workload crash).
    Fixture fx;
    fl::hle::Fios2OpAttr attr = fx.Attr();
    uint32_t fh = 0;
    CHECK_EQ(fl::hle::Fios2FHOpenSync(&attr, &fh, "art/x.bin", nullptr), 0);
    g_rec = CallRecord{};
    CHECK(fl::hle::Fios2FHSeek(fh, 2, 0) >= 0);
    CHECK(fl::hle::Fios2FHTell(fh) >= 0);
    CHECK_EQ(fl::hle::Fios2FHGetSize(fh), 11);
    CHECK_EQ(g_rec.calls, 0);
}

TEST(fios2_callback_fires_per_op_once_for_read) {
    Fixture fx;
    fl::hle::Fios2OpAttr attr = fx.Attr();
    uint32_t fh = 0;
    CHECK_EQ(fl::hle::Fios2FHOpenSync(&attr, &fh, "art/x.bin", nullptr), 0);
    char buf[16] = {};
    CHECK_EQ(fl::hle::Fios2FHReadSync(&attr, fh, buf, 5), 5);
    fl::hle::Fios2PumpCompletions();  // deferred delivery (ADR-014 rev)
    CHECK_EQ(g_rec.calls, 2);  // open + read, one fire each
    CHECK_EQ(g_rec.opHandle, 0);  // sync entries carry no op handle
    CHECK_EQ(g_rec.event, 1);
}

TEST(fios2_callback_fires_for_async_submit_completions) {
    Fixture fx;
    fl::hle::Fios2OpAttr attr = fx.Attr();
    uint32_t fh = 0;
    const fl::hle::Fios2Op op =
        fl::hle::Fios2SubmitOpen(&attr, &fh, "art/x.bin", nullptr);
    CHECK(op > 0);
    fl::hle::Fios2PumpCompletions();  // deferred delivery (ADR-014 rev)
    CHECK_EQ(g_rec.calls, 1);  // completes, fires at the pump
    CHECK(g_rec.userPtr == attr.userPtr);
    CHECK_EQ(g_rec.opHandle, op);  // arg2 = the op HANDLE (ADR-016 rev)
    CHECK_EQ(g_rec.event, 1);
}

TEST(fios2_callback_arg2_is_the_op_handle_even_on_error) {
    // ADR-016 revision (session 28): arg2 is the fios2 OP HANDLE - the
    // end consumer feeds it to sceFiosOpGetActualCount / OpDelete. It
    // must be the handle on every completion, including failures; the
    // result travels in arg4 (code).
    Fixture fx;
    fl::hle::Fios2OpAttr attr = fx.Attr();
    g_rec = CallRecord{};
    char buf[8] = {};
    const fl::hle::Fios2Op op =
        fl::hle::Fios2SubmitPread(&attr, 999, buf, 3, 0);
    fl::hle::Fios2PumpCompletions();
    CHECK_EQ(g_rec.calls, 1);
    CHECK_EQ(g_rec.opHandle, op);  // the handle, not the status
    CHECK_EQ(g_rec.code, fl::hle::kFiosErrorEbadf);
}

TEST(fios2_stubs_never_deliver_completions_inline) {
    // The engine's fios2 op-registry lock dance is `Lock; inc counter` /
    // `dec counter; if 0: Unlock`: NESTED use locks N times but unlocks
    // once, so a completion delivered INLINE inside a stub call (stubs
    // run inside the dance, via thunks under the lock) leaves the host
    // mutex held forever and every later cross-thread lock blocks
    // (PROGRESS session 28, E12 - the boot's state-9 wedge). Delivery
    // therefore happens ONLY on the completion worker thread or via an
    // explicit Fios2PumpCompletions() - never inline in a stub.
    Fixture fx;
    // The fios2 stubs live behind the import registry - resolve the real
    // sceFiosFHPread entry and call it as the game would.
    fl::nids::Registry reg;
    fl::hle::InstallLibFios2(&reg);
    using PreadFn = fl::hle::Fios2Op(FL_SYSV_ABI*)(const void*, uint32_t,
                                                  void*, int32_t, int64_t);
    const PreadFn pread = reinterpret_cast<PreadFn>(
        reg.Resolve({"libSceFios2", "libSceFios2",
                     fl::nids::NidValue("sceFiosFHPread")}));
    CHECK(pread != nullptr);
    fl::hle::Fios2OpAttr attr = fx.Attr();
    uint32_t fh = 0;
    CHECK_EQ(fl::hle::Fios2FHOpenSync(nullptr, &fh, "art/x.bin", nullptr), 0);
    char buf[8] = {};
    pread(&attr, fh, buf, 3, 0);  // enqueues completion 1
    CHECK_EQ(g_rec.calls, 0);  // not delivered inline
    pread(&attr, fh, buf, 3, 0);  // must NOT deliver #1
    CHECK_EQ(g_rec.calls, 0);  // RED today: the stub's entry pump delivers
    fl::hle::Fios2PumpCompletions();  // the explicit pump is the delivery point
    CHECK_EQ(g_rec.calls, 2);
}

namespace {
void* g_seenTcb = nullptr;
int32_t FL_SYSV_ABI TcbRecorder(void* userPtr, int32_t status, int32_t event,
                                int32_t code) {
    (void)userPtr;
    (void)status;
    (void)event;
    (void)code;
    g_seenTcb = fl::host::GetThreadPointer();
    return 0;
}
}  // namespace

TEST(fios2_callback_runs_under_the_guest_thread_pointer) {
    // The callback is guest code reached from inside the stub: the
    // completion path must re-establish the guest TCB even after host
    // blocking primitives clobbered the FS base (the Windows
    // waitable-transition class). Deterministic: the clobber is
    // simulated with the test hook.
    if (!fl::host::SupportsThreadPointer()) return;  // ADR-003 capability
    Fixture fx;
    fl::loader::ThreadTls tls;
    std::string err;
    std::vector<uint8_t> tmpl(16, 0);
    CHECK(fl::loader::BuildThreadTls(tmpl, 32, 16, &tls, &err));
    CHECK(fl::host::SetThreadPointer(tls.tcb));
    fl::host::ClobberThreadPointerForTest();
    CHECK(fl::host::GetThreadPointer() == nullptr);
    fl::hle::Fios2OpAttr attr{};
    attr.callback = &TcbRecorder;
    g_seenTcb = nullptr;
    uint32_t fh = 0;
    CHECK_EQ(fl::hle::Fios2FHOpenSync(&attr, &fh, "art/x.bin", nullptr), 0);
    fl::hle::Fios2PumpCompletions();  // deferred delivery (ADR-014 rev)
    CHECK(g_seenTcb == tls.tcb);
    fl::host::ClobberThreadPointerForTest();
    fl::loader::FreeThreadTls(&tls);
}

TEST(fios2_completion_worker_delivers_with_its_own_guest_tcb) {
    // G12-143: the runtime worker thread never entered as a guest
    // thread, so its recorded TCB is null and the callbacks it delivers
    // ran with the HOST TEB as FS.base - guest TLS reads/writes hit
    // Windows' TEB (silent, racy corruption: the post-video park). The
    // worker must build its own TLS block from the process template and
    // carry it for its lifetime, exactly like real fios2's worker
    // threads.
    if (!fl::host::SupportsThreadPointer()) return;
    std::vector<uint8_t> tpl(16, 0);
    fl::loader::SetTlsTemplate(tpl, 0x100, 0x40);
    Fixture fx;
    struct Ctx {
        std::mutex m;
        std::condition_variable cv;
        bool done = false;
        void* tpSeen = nullptr;
        void* selfSeen = nullptr;
    };
    static Ctx* sCtx = nullptr;
    Ctx ctx;
    sCtx = &ctx;
    struct WorkerCb {
        static int32_t FL_SYSV_ABI Run(void*, int32_t, int32_t, int32_t) {
            sCtx->tpSeen = fl::host::GetThreadPointer();
            if (sCtx->tpSeen != nullptr)
                sCtx->selfSeen = *reinterpret_cast<void**>(sCtx->tpSeen);
            {
                std::lock_guard<std::mutex> lk(sCtx->m);
                sCtx->done = true;
            }
            sCtx->cv.notify_all();
            return 0;
        }
    };
    fl::hle::Fios2OpAttr attr{};
    attr.callback = &WorkerCb::Run;
    attr.userPtr = nullptr;
    fl::hle::Fios2EnqueueCompletion(&WorkerCb::Run, nullptr, 0, 0);
    fl::hle::Fios2CompletionStartWorker();
    {
        std::unique_lock<std::mutex> lk(ctx.m);
        CHECK(ctx.cv.wait_for(lk, std::chrono::seconds(5),
                              [&] { return ctx.done; }));
    }
    fl::hle::Fios2CompletionStopWorkerForTest();
    CHECK(ctx.tpSeen != nullptr);                       // worker carries a TCB
    CHECK_EQ(ctx.selfSeen, ctx.tpSeen);                 // fs:[0] self intact
    CHECK(ctx.tpSeen != fl::host::GetThreadPointer());  // its OWN, not the caller's
}

TEST(fios2_worker_does_not_pump_before_first_present) {
    // G12-147: the gate starts open (no presents yet); pumping during
    // early boot raced the engine's registry setup (presentgate_run2
    // segfault). Until the first present, the worker must not pump.
    struct Ctx {
        std::mutex m;
        std::condition_variable cv;
        int pumps = 0;
    };
    static Ctx* sCtx = nullptr;
    Ctx ctx;
    sCtx = &ctx;
    fl::hle::ResetPresentGateForTest();  // isolate from earlier tests
    fl::hle::SetGuestPumpHook([]() {
        std::lock_guard<std::mutex> lk(sCtx->m);
        ++sCtx->pumps;
        sCtx->cv.notify_all();
    });
    fl::hle::SetFrameGateMs(1);
    fl::hle::Fios2CompletionStartWorker();
    bool silent = true;
    {
        std::unique_lock<std::mutex> lk(ctx.m);
        silent = !ctx.cv.wait_for(lk, std::chrono::milliseconds(300),
                                  [&] { return ctx.pumps > 0; });
    }
    fl::hle::Fios2CompletionStopWorkerForTest();
    fl::hle::SetGuestPumpHook(nullptr);
    CHECK(silent);
    fl::hle::NotePresentTick();  // un-block the parked test's premise
}

TEST(fios2_worker_runs_guest_pump_hook_when_parked) {
    // G12-143b: DeliverPendingOps (the loader FSM's only driver) ran only
    // from the tick probe on the main thread; when the main thread parks
    // in its condvar wait the pump stops and the loader waits forever.
    // The worker - now carrying a legal guest TCB - must drive the pump
    // hook while frames are NOT flowing (the frame loop keeps ownership
    // when they are).
    struct Ctx {
        std::mutex m;
        std::condition_variable cv;
        int pumps = 0;
    };
    static Ctx* sCtx = nullptr;
    Ctx ctx;
    sCtx = &ctx;
    fl::hle::SetGuestPumpHook([]() {
        std::lock_guard<std::mutex> lk(sCtx->m);
        ++sCtx->pumps;
        sCtx->cv.notify_all();
    });
    fl::hle::SetFrameGateMs(1);  // parked unless a frame tick lands this ms
    fl::hle::Fios2CompletionStartWorker();
    bool pumped = false;
    {
        std::unique_lock<std::mutex> lk(ctx.m);
        pumped = ctx.cv.wait_for(lk, std::chrono::seconds(5),
                                 [&] { return ctx.pumps > 0; });
    }
    fl::hle::Fios2CompletionStopWorkerForTest();
    fl::hle::SetGuestPumpHook(nullptr);
    fl::hle::NotePresentTick();  // G12-147: the worker pumps only after
    CHECK(pumped);               // the engine's first present
}

TEST(fios2_worker_stays_silent_while_frames_flow) {
    // The negative contract: with the frame gate OPEN (frames flowing),
    // the tick probe owns the pump cadence and the worker must not
    // double-pump under it.
    struct Ctx {
        std::mutex m;
        std::condition_variable cv;
        int pumps = 0;
    };
    static Ctx* sCtx = nullptr;
    Ctx ctx;
    sCtx = &ctx;
    fl::hle::SetGuestPumpHook([]() {
        std::lock_guard<std::mutex> lk(sCtx->m);
        ++sCtx->pumps;
        sCtx->cv.notify_all();
    });
    fl::hle::SetFrameGateMs(60000);  // wide-open gate
    fl::hle::NotePresentTick();      // presents flowing NOW
    fl::hle::Fios2CompletionStartWorker();
    bool silent = true;
    {
        std::unique_lock<std::mutex> lk(ctx.m);
        // ~150 worker-loop iterations; any pump flips the flag
        silent = !ctx.cv.wait_for(lk, std::chrono::milliseconds(300),
                                  [&] { return ctx.pumps > 0; });
    }
    fl::hle::Fios2CompletionStopWorkerForTest();
    fl::hle::SetGuestPumpHook(nullptr);
    CHECK(silent);
    // Restore a sane gate for later tests in this process.
    fl::hle::SetFrameGateMs(100);
}

}  // namespace
