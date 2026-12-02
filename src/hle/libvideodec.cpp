#include "libvideodec.h"

#include <cstring>

#include "../base/log.h"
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

int32_t FL_SYSV_ABI VideodecQueryResourceInfo(int64_t in, int64_t resOut) {
    if (in == 0 || resOut == 0) return kErrorEinval;
    // +8/+0x18 stay 0: no scratch allocations (see the header note).
    FL_LOG("fl: sceVideodecQueryResourceInfo -> 0 (zero scratch sizes)");
    return 0;
}

int32_t FL_SYSV_ABI VideodecCreateDecoder(int64_t in, int64_t resInfo,
                                          int64_t decoder) {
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
    if (decoder == 0) return kErrorEinval;
    // Backend-agnostic answer: the pump only branches on success
    // (0x2f80ae test eax) and the stream restarts by re-feeding.
    FL_LOG("fl: sceVideodecReset -> 0");
    return 0;
}

int32_t FL_SYSV_ABI VideodecDecode(int64_t decoder, int64_t input,
                                   int64_t output, int64_t info) {
    if (decoder == 0 || input == 0 || output == 0 || info == 0) {
        return kErrorEinval;
    }
    media::VideoDecoder* dec = Slot(decoder);
    if (dec == nullptr) return kErrorEinval;
    const auto* au = reinterpret_cast<const uint8_t*>(
        *reinterpret_cast<uint64_t*>(input));
    const uint32_t auSize = *reinterpret_cast<uint32_t*>(input + 8);
    if (auSize > 0 && au != nullptr) dec->Feed(au, auSize);
    EmitFrame(dec, output, info);
    return 0;
}

int32_t FL_SYSV_ABI VideodecFlush(int64_t decoder, int64_t output,
                                  int64_t info) {
    if (decoder == 0 || output == 0 || info == 0) return kErrorEinval;
    media::VideoDecoder* dec = Slot(decoder);
    if (dec == nullptr) return kErrorEinval;
    dec->Feed(nullptr, 0);  // E74: ES decoders hold frames until flush
    EmitFrame(dec, output, info);
    return 0;
}

int32_t FL_SYSV_ABI VideodecDeleteDecoder(int64_t decoder) {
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