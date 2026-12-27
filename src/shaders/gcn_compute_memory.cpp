#include "shaders/gcn_compute_internal.h"

#include <algorithm>
#include <cmath>

#include "gpu/gnm_image_descriptor.h"

namespace fl::shaders::compute {
namespace {

uint32_t ExpandFloat16(uint32_t bits) {
    const uint32_t sign = (bits & 0x8000u) << 16;
    const uint32_t exponent = (bits >> 10) & 31;
    const uint32_t fraction = bits & 1023;
    if (exponent == 0) return sign | Bits(std::ldexp(static_cast<float>(fraction), -24));
    if (exponent == 31) return sign | 0x7f800000u | (fraction << 13);
    return sign | ((exponent + 112) << 23) | (fraction << 13);
}

}  // namespace

bool Wave::MemoryOp(const GcnInst& i, Transaction& transaction) {
    if (i.encoding == InstEncoding::DS) {
        constexpr uint32_t gdsSelect = 1u << 17;
        if (i.opcode != 62 || !(uint32_t(i.hex) & gdsSelect)) return false;
        const uint64_t active = Exec();
        if (!active) return true;
        const uint32_t m0 = s[124];
        const uint32_t offset = uint32_t(i.hex) & 0xffff;
        if (offset + 4 > (m0 & 0xffff)) return false;
        const auto previous = transaction.AppendGds((m0 >> 16) + offset, std::popcount(active));
        if (!previous) return false;
        auto& dst = v[uint32_t(i.hex >> 56)];
        for (uint64_t mask = active; mask; mask &= mask - 1)
            dst[std::countr_zero(mask)] = *previous;
        return true;
    }
    if (i.encoding == InstEncoding::SMRD) {
        const unsigned baseReg = i.src[0].code;
        const unsigned dst = i.dst[0].code;
        const unsigned words = i.smrdCount;
        if (baseReg >= 126 || words == 0 || dst + words > 104) return false;
        const uint64_t offset = i.smrdImm ? uint64_t{i.smrdOffset} * 4 :
            (i.src[1].code == 255 ? i.literalDword : Source(i.src[1].code, 0, i.literalDword));
        uint64_t base = Pair(baseReg) & 0xffffffffffffull;
        if (i.opcode >= 8) {
            const auto buffer = gpu::DecodeGnmBufferDescriptor(
                std::span<const uint32_t, 4>(s.data() + baseReg, 4));
            if (!buffer) return false;
            base = buffer->baseAddress;
            if (offset > buffer->ByteSize() || words * 4 > buffer->ByteSize() - offset) {
                std::fill_n(s.begin() + dst, words, 0);
                return good;
            }
        }
        return good && transaction.Read(base + offset, std::span<uint32_t>(s.data() + dst, words));
    }
    if (i.encoding != InstEncoding::MUBUF && i.encoding != InstEncoding::MTBUF) return false;
    if (!Exec()) return true;
    const uint32_t control = uint32_t(i.hex);
    if (control & 0x8000u) return false; // ADDR64
    const unsigned baseReg = i.src[2].code * 4;
    if (baseReg + 4 > 104) return false;
    const auto descriptor = std::span<const uint32_t, 4>(s.data() + baseReg, 4);
    const auto buffer = gpu::DecodeGnmBufferDescriptor(descriptor);
    if (!buffer || (descriptor[1] & 0x80000000u) != 0) return false;
    const uint32_t data = i.src[1].code;
    const bool typed = i.encoding == InstEncoding::MTBUF || i.opcode < 8;
    const bool atomic = i.encoding == InstEncoding::MUBUF &&
        (i.opcode == 50 || i.opcode == 54 || i.opcode == 56);
    uint32_t words;
    uint32_t memoryWords;
    unsigned format = 0;
    bool store;
    if (typed) {
        words = (i.opcode & 3) + 1;
        store = i.opcode >= 4;
        format = i.encoding == InstEncoding::MTBUF ? i.mtbufDfmt :
            (descriptor[3] >> 15) & 15;
        const unsigned number = i.encoding == InstEncoding::MTBUF ? i.mtbufNfmt : (descriptor[3] >> 12) & 7;
        constexpr unsigned components[] = {0, 0, 1, 0, 1, 2, 0, 0, 0, 4, 4, 2, 4, 3, 4, 0};
        if (components[format] < words) return false;
        if (((format == 2 || format == 5) && (store || number != 7)) ||
            (format == 9 && (store || number != 1)) ||
            (format == 10 && (store || number != 0)) ||
            (format == 12 && (store || number != 6))) return false;
        memoryWords = (format == 2 || format == 5 || format == 9 || format == 10)
            ? 1 : format == 12 ? 2 : words;
    } else if (atomic) {
        words = 1;
        store = true;
    } else if ((i.opcode >= 12 && i.opcode <= 15) || (i.opcode >= 28 && i.opcode <= 31)) {
        constexpr unsigned sizes[] = {1, 2, 4, 3};
        words = sizes[i.opcode & 3];
        store = i.opcode >= 28;
    } else {
        return false;
    }
    if (!typed) memoryWords = words;
    if (data + words > 256) return false;
    for (uint64_t active = Exec(); active; active &= active - 1) {
        const unsigned lane = std::countr_zero(active);
        unsigned addressReg = i.src[0].code;
        uint64_t offset = i.bufOffset + uint64_t{Source(i.src[3].code, lane, i.literalDword)};
        if (i.bufIdxen) offset += uint64_t{v[addressReg++][lane]} * buffer->stride;
        if (i.bufOffen) {
            if (addressReg >= 256) return false;
            offset += v[addressReg][lane];
        }
        if (!good) return false;
        const auto bytes = buffer->ByteSize();
        const uint32_t accessBytes = format == 2 ? 2 : memoryWords * 4;
        if (offset > bytes || accessBytes > bytes - offset) {
            if (!store || (atomic && (control & 0x4000)))
                for (unsigned k = 0; k < words; ++k) v[data + k][lane] = 0;
            continue;
        }
        const uint64_t address = buffer->baseAddress + offset;
        uint32_t values[4]{};
        if (format == 2) {
            if ((address & 1) != 0 || !transaction.Read(address & ~uint64_t{3}, std::span(values, 1)))
                return false;
        } else if (!store || atomic) {
            if (!transaction.Read(address, std::span(values, memoryWords))) return false;
        }
        if (atomic) {
            const uint32_t source = v[data][lane];
            const uint32_t old = values[0];
            const uint32_t result = i.opcode == 50 ? old + source :
                i.opcode == 54 ? (std::min)(old, source) : (std::max)(old, source);
            if (!transaction.Store(address, result)) return false;
            if (control & 0x4000) v[data][lane] = old;
        } else if (store) {
            for (unsigned k = 0; k < words; ++k)
                if (!transaction.Store(address + k * 4, v[data + k][lane])) return false;
        } else {
            if (format == 2) {
                values[0] = ExpandFloat16(values[0] >> ((address & 2) * 8));
            } else if (format == 5) {
                values[1] = ExpandFloat16(values[0] >> 16);
                values[0] = ExpandFloat16(values[0]);
            } else if (format == 9) {
                const uint32_t packed = values[0];
                for (uint32_t k = 0; k < 4; ++k) {
                    const unsigned width = k == 3 ? 2 : 10;
                    const unsigned sign = 1u << (width - 1);
                    const unsigned raw = (packed >> (k * 10)) & (2 * sign - 1);
                    const int sample = static_cast<int>(raw ^ sign) - static_cast<int>(sign);
                    values[k] = Bits((std::max)(-1.0f, static_cast<float>(sample) / (sign - 1)));
                }
            } else if (format == 10) {
                const uint32_t packed = values[0];
                for (uint32_t k = 0; k < 4; ++k)
                    values[k] = Bits(static_cast<float>((packed >> (k * 8)) & 255) / 255.f);
            } else if (format == 12) {
                const uint32_t packed[] = {values[0], values[1]};
                for (uint32_t k = 0; k < 4; ++k) {
                    const auto half = static_cast<int16_t>(packed[k / 2] >> ((k % 2) * 16));
                    values[k] = Bits((2.0f * half + 1.0f) / 65535.0f);
                }
            }
            for (unsigned k = 0; k < words; ++k) {
                if (i.encoding == InstEncoding::MUBUF && (format == 2 || format == 9 || format == 12)) {
                    const unsigned select = (descriptor[3] >> (k * 3)) & 7;
                    if (select == 2 || select == 3) return false;
                    v[data + k][lane] = select >= 4 ? values[select - 4] : Bits(static_cast<float>(select));
                } else {
                    v[data + k][lane] = values[k];
                }
            }
        }
    }
    return true;
}

}  // namespace fl::shaders::compute
