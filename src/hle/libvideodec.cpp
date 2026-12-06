#include "libvideodec.h"

#include <atomic>
#include <cstdio>
#include <cstring>

#include "../base/log.h"
#include "../host/tp.h"
#include "hle/kernel_errors.h"
#include "nids/nid_derive.h"

namespace fl::hle {
namespace {

VideodecDecoderFactory g_factory = nullptr;

media::VideoDecoder* MakeDecoder() {
    return g_factory != nullptr ? g_factory() : nullptr;
}

// The decoder slot: *(void**)(decoder + 8) - the game zeroes it after
// delete (0x2f6205), we allocate/free it.
media::VideoDecoder*& Slot(int64_t decoder) {
    return *reinterpret_cast<media::VideoDecoder**>(decoder + 8);
}

// Copies one I420 frame TIGHT (pitch = width) into the game buffer.
void CopyTightI420(const media::VideoFrame& f, uint8_t* dst) {
    for (int y = 0; y < f.height; ++y) {
        std::memcpy(dst + y * f.width, f.planes[0] + y * f.strides[0],
                    static_cast<size_t>(f.width));
    }
    uint8_t* u = dst + f.width * f.height;
    for (int y = 0; y < f.height / 2; ++y) {
        std::memcpy(u + y * (f.width / 2), f.planes[1] + y * f.strides[1],
                    static_cast<size_t>(f.width / 2));
    }
    uint8_t* v = u + (f.width / 2) * (f.height / 2);
    for (int y = 0; y < f.height / 2; ++y) {
        std::memcpy(v + y * (f.width / 2), f.planes[2] + y * f.strides[2],
                    static_cast<size_t>(f.width / 2));
    }
}

// Emits at most one frame through the pump's out/info contract.
int32_t EmitFrame(media::VideoDecoder* dec, int64_t output, int64_t info) {
    auto* infoW = reinterpret_cast<uint32_t*>(info);
    infoW[2] = 0;  // info+8: got-frame flag
    media::VideoFrame f;
    if (!dec->Next(f)) return 0;
    auto* buffer = reinterpret_cast<uint8_t*>(
        *reinterpret_cast<uint64_t*>(output + 8));
    if (buffer == nullptr) {
        FL_LOG("fl: sceVideodecDecode frame %dx%d but out+8 buffer is NULL",
               f.width, f.height);
        return 0;
    }
    CopyTightI420(f, buffer);
    const uint32_t bytes = static_cast<uint32_t>(f.width) * f.height * 3 / 2;
    infoW[2] = bytes;   // nonzero = frame written (pump reads info+8)
    infoW[4] = static_cast<uint32_t>(f.width);   // info+0x10
    infoW[6] = static_cast<uint32_t>(f.height);  // info+0x18
    return 1;
}

}  // namespace

void SetVideodecDecoderFactory(VideodecDecoderFactory factory) {
    g_factory = factory;
}

namespace {
// L141: bounded decode-path tracer (the first calls only - the live
// diagnostic that pinned the AuInfo layout).
void TraceDecode(const char* step, unsigned long long a, unsigned long long b) {
    static std::atomic<uint32_t> n{0};
    if (n.fetch_add(1) >= 24) return;
    std::fprintf(stderr, "fl: [videodec] %s a=%llx b=%llx\n", step, a, b);
}
}  // namespace

int32_t FL_SYSV_ABI VideodecQueryResourceInfo(int64_t in, int64_t resOut) {
    fl::host::HostFsScope flHostFsScope;
    if (in == 0 || resOut == 0) return kErrorEinval;
    // +8/+0x18 stay 0: no scratch allocations (see the header note).
    FL_LOG("fl: sceVideodecQueryResourceInfo -> 0 (zero scratch sizes)");
    return 0;
}

int32_t FL_SYSV_ABI VideodecCreateDecoder(int64_t in, int64_t resInfo,
                                          int64_t decoder) {
    fl::host::HostFsScope flHostFsScope;
    if (in == 0 || decoder == 0) return kErrorEinval;
    (void)resInfo;
    media::VideoDecoder* dec = MakeDecoder();
    if (dec == nullptr || !dec->Open()) {
        delete dec;
        FL_LOG("fl: sceVideodecCreateDecoder FAIL (no backend / open failed)");
        return kErrorEinval;
    }
    Slot(decoder) = dec;
    FL_LOG("fl: sceVideodecCreateDecoder -> 0 (decoder %p)",
           static_cast<void*>(dec));
    return 0;
}

int32_t FL_SYSV_ABI VideodecReset(int64_t decoder) {
    fl::host::HostFsScope flHostFsScope;
    if (decoder == 0) return kErrorEinval;
    // Backend-agnostic answer: the pump only branches on success
    // (0x2f80ae test eax) and the stream restarts by re-feeding.
    FL_LOG("fl: sceVideodecReset -> 0");
    return 0;
}

int32_t FL_SYSV_ABI VideodecDecode(int64_t decoder, int64_t input,
                                   int64_t output, int64_t info) {
    // L141: FIRST statement, no local static, no deref - the entry tracer
    // must print even if every later step faults. fsNow = the live FS base
    // (the guest TCB when the shim swap failed, the real TEB when it held).
    TraceDecode("ENTER", static_cast<unsigned long long>(decoder),
                static_cast<unsigned long long>(input));
    fl::host::HostFsScope flHostFsScope;
    if (decoder == 0 || input == 0 || output == 0 || info == 0) {
        return kErrorEinval;
    }
    media::VideoDecoder* dec = Slot(decoder);
    TraceDecode("S1-slot", reinterpret_cast<unsigned long long>(dec), 0);
    if (dec == nullptr) return kErrorEinval;
    // L141 (live-measured, g197): the engine's AuInfo = {u32 auSize @ +0,
    // u64 auPtr @ +8} - the pointer is a 32-bit store (valid: guest buffers
    // live below 4 GiB since the L140 direct-map move). The previous
    // read order (ptr@+0, size@+8) fed the decoder (0x30, 0xAB0ED901) -
    // the g183 NULL-deref and the parser-assert cascade.
    const uint32_t auSize =
        *reinterpret_cast<const uint32_t*>(input);
    const auto* au = reinterpret_cast<const uint8_t*>(
        *reinterpret_cast<const uint64_t*>(input + 8));
    TraceDecode("S2-au", reinterpret_cast<unsigned long long>(au), auSize);
    // L141: the parser assert (libavcodec/parser.c:177) killed the run
    // mid-decode - log the exact AU stream the engine feeds (bounded).
    static std::atomic<uint32_t> nDecodeLogs{0};
    if (nDecodeLogs.fetch_add(1) < 16 && auSize > 0 && au != nullptr) {
        std::fprintf(stderr,
                     "fl: [videodec] decode au=%p size=%u head="
                     "%02x %02x %02x %02x %02x %02x %02x %02x\n",
                     static_cast<const void*>(au), auSize,
                     auSize > 0 ? au[0] : 0, auSize > 1 ? au[1] : 0,
                     auSize > 2 ? au[2] : 0, auSize > 3 ? au[3] : 0,
                     auSize > 4 ? au[4] : 0, auSize > 5 ? au[5] : 0,
                     auSize > 6 ? au[6] : 0, auSize > 7 ? au[7] : 0);
    }
    if (auSize > 0 && au != nullptr) {
        dec->Feed(au, auSize);
        TraceDecode("S3-fed", auSize, 0);
    }
    EmitFrame(dec, output, info);
    TraceDecode("S4-emit", auSize, 0);
    return 0;
}

int32_t FL_SYSV_ABI VideodecFlush(int64_t decoder, int64_t output,
                                  int64_t info) {
    fl::host::HostFsScope flHostFsScope;
    if (decoder == 0 || output == 0 || info == 0) return kErrorEinval;
    media::VideoDecoder* dec = Slot(decoder);
    if (dec == nullptr) return kErrorEinval;
    dec->Feed(nullptr, 0);  // E74: ES decoders hold frames until flush
    EmitFrame(dec, output, info);
    return 0;
}

int32_t FL_SYSV_ABI VideodecDeleteDecoder(int64_t decoder) {
    fl::host::HostFsScope flHostFsScope;
    if (decoder == 0) return kErrorEinval;
    delete Slot(decoder);
    Slot(decoder) = nullptr;
    FL_LOG("fl: sceVideodecDeleteDecoder -> 0");
    return 0;
}

void InstallLibVideodec(nids::Registry* reg) {
    struct Entry {
        const char* name;
        void* fn;
    };
    const Entry entries[] = {
        {"sceVideodecQueryResourceInfo", reinterpret_cast<void*>(&VideodecQueryResourceInfo)},
        {"sceVideodecCreateDecoder", reinterpret_cast<void*>(&VideodecCreateDecoder)},
        {"sceVideodecReset", reinterpret_cast<void*>(&VideodecReset)},
        {"sceVideodecDecode", reinterpret_cast<void*>(&VideodecDecode)},
        {"sceVideodecFlush", reinterpret_cast<void*>(&VideodecFlush)},
        {"sceVideodecDeleteDecoder", reinterpret_cast<void*>(&VideodecDeleteDecoder)},
    };
    for (const Entry& e : entries) {
        reg->RegisterFn({"libSceVideodec", "libSceVideodec", nids::NidValue(e.name)},
                        e.fn);
    }
}

}  // namespace fl::hle