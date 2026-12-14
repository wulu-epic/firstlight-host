#include "libvideodec.h"

#include <atomic>
#include <cstdio>
#include <cstring>
#include <map>
#include <mutex>

#include "../base/log.h"
#include "../host/tp.h"
#include "hle/kernel_errors.h"
#include "hle/libkernel_memory.h"
#include "nids/nid_derive.h"

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

namespace fl::hle {
namespace {

VideodecDecoderFactory g_factory = nullptr;

struct MovieSurface {
    const media::VideoDecoder* decoder;
    int width;
    int height;
};
std::mutex g_surfacesMutex;
std::map<uint64_t, MovieSurface> g_surfaces;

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

// G3: cross-module read of the movie decode progress (file-scope so
// other modules can gate post-decode diagnostics on it).
std::atomic<unsigned> g_decodeEmits{0};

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
    {
        std::lock_guard lock(g_surfacesMutex);
        g_surfaces.insert_or_assign(reinterpret_cast<uint64_t>(buffer),
                                    MovieSurface{dec, f.width, f.height});
    }
    // Gate 0 (plan 2026-12-06): the decode output surface's guest address
    // - the anchor the visibility verdict compares the flip buffer
    // against. Bounded: the first 8 emissions only.
    const unsigned emitN = g_decodeEmits.fetch_add(1);
    if (emitN < 8) {
        FL_LOG("[gate0-dec] out=%llx first=%02x %02x %02x %02x %dx%d",
               static_cast<unsigned long long>(
                   *reinterpret_cast<uint64_t*>(output + 8)),
               buffer[0], buffer[1], buffer[2], buffer[3], f.width, f.height);
    }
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

// G3: cross-module read of the movie decode progress (file-scope so
// other modules can gate post-decode diagnostics on it).
uint32_t VideodecEmitCount() { return g_decodeEmits.load(); }

// (revert with investigation 12) true once the decoder is deleted -
// the world-load desync window opens here.
std::atomic<bool> g_decoderDeleted{false};
bool VideodecDecoderDeleted() { return g_decoderDeleted.load(); }

bool HasDecodedMovieSurfaces() {
    std::lock_guard lock(g_surfacesMutex);
    return !g_surfaces.empty();
}

bool IsDecodedMovieSurface(uint64_t address, int width, int height) {
    std::lock_guard lock(g_surfacesMutex);
    const auto it = g_surfaces.find(address);
    return it != g_surfaces.end() &&
           it->second.width == width && it->second.height == height;
}

namespace {
// L141: bounded decode-path tracer (the first calls only - the live
// diagnostic that pinned the AuInfo layout).
void TraceDecode(const char* step, unsigned long long a, unsigned long long b) {
    static std::atomic<uint32_t> n{0};
    const uint32_t k = n.fetch_add(1);
    // G12-207: the first 24 entries name the shape; the every-100th
    // sample after that keeps the stall census honest (the 24 cap
    // made a continuing decoder LOOK stopped).
    if (k >= 24 && (k % 100) != 0) return;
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
    // L142 + Gate 0 (g201 measured): the engine's AuInfo = {u32 tag @+0
    // (0x30 constant), u64 auPtr @+8, u32 auSize @+0x10, u64 pts @+0x18
    // (-1 = unknown), u64 dts @+0x20 (-1 = unknown), u32 counter @+0x28}.
    // The L142 read (size @+0) captured the TAG (0x30 = 48), so every AU
    // was truncated to 48 bytes - the slices never completed and no frame
    // was ever emitted (g200: 0 emits, frozen-zero flip buffers). The
    // pointer is a 32-bit store (guest buffers live below 4 GiB since the
    // L140 direct-map move).
    const uint32_t auSize =
        *reinterpret_cast<const uint32_t*>(input + 0x10);
    const auto* au = reinterpret_cast<const uint8_t*>(
        *reinterpret_cast<const uint64_t*>(input + 8));
    TraceDecode("S2-au", reinterpret_cast<unsigned long long>(au), auSize);
    // Gate 0 finding (g200): every AU arrives with size=48 while the
    // engine's stream cursor advances by tens of KB per AU - the real
    // byte count must live elsewhere in the input struct. Hex-dump the
    // first 0x40 bytes of the struct (bounded) to locate the real size.
    static std::atomic<uint32_t> nAuDumps{0};
    if (nAuDumps.fetch_add(1) < 4 && input != 0) {
        const auto* p = reinterpret_cast<const uint8_t*>(input);
        std::fprintf(stderr,
                     "fl: [gate0-au] struct@%p:\n"
                     "  +00 %02x %02x %02x %02x %02x %02x %02x %02x\n"
                     "  +08 %02x %02x %02x %02x %02x %02x %02x %02x\n"
                     "  +10 %02x %02x %02x %02x %02x %02x %02x %02x\n"
                     "  +18 %02x %02x %02x %02x %02x %02x %02x %02x\n"
                     "  +20 %02x %02x %02x %02x %02x %02x %02x %02x\n"
                     "  +28 %02x %02x %02x %02x %02x %02x %02x %02x\n"
                     "  +30 %02x %02x %02x %02x %02x %02x %02x %02x\n"
                     "  +38 %02x %02x %02x %02x %02x %02x %02x %02x\n",
                     p, p[0], p[1], p[2], p[3], p[4], p[5], p[6], p[7],
                     p[8], p[9], p[10], p[11], p[12], p[13], p[14], p[15],
                     p[16], p[17], p[18], p[19], p[20], p[21], p[22], p[23],
                     p[24], p[25], p[26], p[27], p[28], p[29], p[30], p[31],
                     p[32], p[33], p[34], p[35], p[36], p[37], p[38], p[39],
                     p[40], p[41], p[42], p[43], p[44], p[45], p[46], p[47],
                     p[48], p[49], p[50], p[51], p[52], p[53], p[54], p[55],
                     p[56], p[57], p[58], p[59], p[60], p[61], p[62], p[63]);
    }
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
    auto* dec = Slot(decoder);
    {
        std::lock_guard lock(g_surfacesMutex);
        std::erase_if(g_surfaces, [dec](const auto& entry) {
            return entry.second.decoder == dec;
        });
    }
    delete dec;
    Slot(decoder) = nullptr;
    // (revert with investigation 12) the park-probe window gate: the
    // world-load desync happens after the video decoder dies.
    g_decoderDeleted.store(true);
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
