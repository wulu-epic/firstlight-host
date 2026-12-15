// libSceVideodec HLE - the game's movie decoder (Track 2 of the
// engine-driven splash, ADR-020).  Contracts pinned from the SINGLE
// call site of each import in the movie decoder pump (guest 0x2f7xxx,
// session 32 overnight):
//
//   sceVideodecQueryResourceInfo(in(0x28), resOut(0x38))   @ 0x2f7fc0
//     resOut+8/+0x18 = scratch sizes the game allocates before create
//     (0x2f7ff2/0x2f8015); zeros - ffmpeg owns its memory - let the
//     game skip those allocations (test rdx,rdx / je).
//   sceVideodecCreateDecoder(in(0x28), resInfo(0x38), dec(0x18)) @ 0x2f8050
//     dec[+8] = opaque host decoder pointer WE own; the game zeroes
//     that slot after delete (0x2f6205).
//   sceVideodecReset(dec)                                  @ 0x2f80a9
//   sceVideodecDecode(dec, input, out(0x18), info(0x70))   @ 0x2f7d03
//     input [+0]=auData (u64), [+8]=auSize (u32)  (packet object from
//     0x2ff740/0x2f5f10)
//     out   [+8] = frame-buffer pointer (the sink's 16 bytes copied in
//     at 0x2f7ce8 before the call)
//     info  [+8] = got-frame flag (dword; 0 = none, the pump skips the
//     display push at 0x2f7d26), [+0x10]/[+0x18] = width/height the
//     pump forwards to the display item (0x2f7d33..0x2f7d49)
//     return 0 = packet consumed (the pump only checks nonzero)
//   sceVideodecFlush(dec, out, info)                       @ 0x2f7e86
//     same out/info shape; drains the decoder tail (E74: ES decoders
//     hold the final frames until an explicit flush).
//   sceVideodecDeleteDecoder(dec)                          @ 0x2f6200
//
// Buffer geometry: the game allocates w*h*3/2 I420 buffers (its alloc
// at 0x2f5dc0 computes n + n/2), so frames are written as TIGHT I420
// (pitch = width).  Backend = fl::media::VideoDecoder (the vendored
// LGPL ffmpeg in flboot; fakes in tests).
#ifndef FL_HLE_LIBVIDEODEC_H_
#define FL_HLE_LIBVIDEODEC_H_

#include <cstdint>

#include "media/video_decoder.h"
#include "nids/import_registry.h"

namespace fl::hle {

// Factory for per-decoder backends.  flboot installs the ffmpeg one
// (FL_HAVE_FFMPEG); tests install fakes.  Without a factory the entry
// points answer a deterministic kErrorEinval (never trap garbage).
using VideodecDecoderFactory = media::VideoDecoder* (*)();
void SetVideodecDecoderFactory(VideodecDecoderFactory factory);

// G12-209 (Investigation 13): the uncapped decode census - per
// sceVideodecDecode call, the first 48 log fully (all 4 guest args,
// the guest caller PC window through the tp_shim, the AuInfo fields,
// the emit outcome, the return), then every 25th.  Off by default so
// tests stay silent; flboot turns it on for the live stall runs.
void SetVideodecCallCensus(bool on);

// Entry points (guest contracts described above).
int32_t FL_SYSV_ABI VideodecQueryResourceInfo(int64_t in, int64_t resOut);
int32_t FL_SYSV_ABI VideodecCreateDecoder(int64_t in, int64_t resInfo,
                                          int64_t decoder);
int32_t FL_SYSV_ABI VideodecReset(int64_t decoder);
int32_t FL_SYSV_ABI VideodecDecode(int64_t decoder, int64_t input,
                                   int64_t output, int64_t info);
int32_t FL_SYSV_ABI VideodecFlush(int64_t decoder, int64_t output,
                                  int64_t info);
int32_t FL_SYSV_ABI VideodecDeleteDecoder(int64_t decoder);

void InstallLibVideodec(nids::Registry* reg);

// G3: how many frames the engine's movie chain has decoded so far
// (other modules gate their post-decode diagnostics on this).
uint32_t VideodecEmitCount();

// True for an exact I420 output buffer emitted by a live decoder.
bool IsDecodedMovieSurface(uint64_t address, int width, int height);
bool HasDecodedMovieSurfaces();

// (revert with investigation 12) the park-probe window gate.
bool VideodecDecoderDeleted();

}  // namespace fl::hle

#endif  // FL_HLE_LIBVIDEODEC_H_
