#pragma once
// The file-handle (FH) family and the completed-op layer of libSceFios2.
// Host files behind 32-bit handles; async submits complete synchronously
// and return completed op records (the game fetches results via
// sceFiosOpGetActualCount and waits via sceFiosOpWait).
#include <cstdint>

#include "hle/fios2_types.h"

namespace fl::hle {

// Synchronous family (attr-first ABI). Returns 0 / bytes / offset on
// success, negative Fios2 error otherwise. The trailing op parameter is
// the handle delivered as the callback's arg2 when a submit delegates
// here (0 = plain synchronous call, no handle).
int32_t Fios2FHOpenSync(const void* attr, Fios2Fh* outFh, const char* path,
                        const void* params, Fios2Op op = 0);
int32_t Fios2FHReadSync(const void* attr, Fios2Fh fh, void* buf, int32_t size);
int32_t Fios2FHWriteSync(const void* attr, Fios2Fh fh, const void* buf, int32_t size);
int32_t Fios2FHCloseSync(const void* attr, Fios2Fh fh, Fios2Op op = 0);

// Async submits run synchronously and return a completed op handle.
Fios2Op Fios2SubmitOpen(const void* attr, Fios2Fh* outFh, const char* path,
                        const void* params);
Fios2Op Fios2SubmitClose(const void* attr, Fios2Fh fh);
Fios2Op Fios2SubmitStat(const void* attr, const char* path, Fios2Stat* output);
Fios2Op Fios2SubmitPread(const void* attr, Fios2Fh fh, void* buf,
                         int32_t size, int64_t offset);
// Registers a completed asynchronous operation and defers its callback.
Fios2Op Fios2SubmitCompleted(const void* attr, int32_t status, int64_t actualCount);

// FH-first, ATTR-LESS family (call-site pinned).
int64_t Fios2FHSeek(Fios2Fh fh, int64_t offset, int32_t whence);
int64_t Fios2FHTell(Fios2Fh fh);
int64_t Fios2FHGetSize(Fios2Fh fh);

// Op layer over completed records. OpWait is op-first and attr-less
// (pinned: both call sites pass only `mov edi, <op>; call wait`).
int32_t Fios2OpWait(Fios2Op op);
int32_t Fios2OpDelete(Fios2Op op);
int64_t Fios2OpGetActualCount(Fios2Op op);
int32_t Fios2OpCancel(Fios2Op op);

// Fires the attr's completion callback exactly once (ABI pinned from the
// game's trampoline + end consumer: cb(userPtr, opHandle, 1, code) -
// ARG2 IS THE FIOS2 OP HANDLE (the end consumer feeds it to
// sceFiosOpGetActualCount / sceFiosOpDelete), and the 4th argument is
// the result code the guest records into the op. op is 0 when a plain
// synchronous call fires without an op. No-op for null attr or
// null callback. The submit family delegates to the sync family and
// therefore fires through it - never twice.
void Fios2FireCallback(const void* attr, Fios2Op op, int32_t status);

// Drops all handle/op state (test hook, see fios2_core.h).
void Fios2HandlesReset();

}  // namespace fl::hle
