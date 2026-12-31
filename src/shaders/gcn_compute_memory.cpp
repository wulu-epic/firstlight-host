#include "shaders/gcn_compute_internal.h"

#include <algorithm>
#include <cmath>

#include "gpu/gnm_image_descriptor.h"

namespace fl::shaders {

uint32_t ExpandFloat16(uint32_t bits) {
    const uint32_t sign = (bits & 0x8000u) << 16;
    const uint32_t exponent = (bits >> 10) & 31;
    const uint32_t fraction = bits & 1023;
    if (exponent == 0) return sign | compute::Bits(std::ldexp(static_cast<float>(fraction), -24));
    if (exponent == 31) return sign | 0x7f800000u | (fraction << 13);
    return sign | ((exponent + 112) << 23) | (fraction << 13);
}

uint16_t RoundFloat16(uint32_t bits) {
    const uint32_t sign = (bits >> 16) & 0x8000u;
    const int exponent = static_cast<int>((bits >> 23) & 255u) - 127;
    const uint32_t fraction = bits & 0x7fffffu;
    if (exponent == 128) return static_cast<uint16_t>(sign | 0x7c00u | (fraction ? 0x200u : 0));
    if (exponent > 15) return static_cast<uint16_t>(sign | 0x7c00u);
    if (exponent < -25) return static_cast<uint16_t>(sign);
    const auto round = [](uint32_t value, unsigned shift) {
        const uint32_t rounded = value >> shift;
        return (value + (1u << (shift - 1)) - 1 + (rounded & 1u)) >> shift;
    };
    if (exponent < -14)
        return static_cast<uint16_t>(sign | round(fraction | 0x800000u, -exponent - 1));
    const uint32_t normal = (static_cast<uint32_t>(exponent + 15) << 10) + round(fraction, 13);
    return static_cast<uint16_t>(sign | normal);
}

}  // namespace fl::shaders

namespace fl::shaders::compute {

bool Wave::LocalDataOp(const GcnInst& i, std::span<uint32_t> lds) {
    const uint32_t op = i.opcode;
    const bool pair = op == 77 || op == 118;
    const bool two = op == 14 || op == 55;
    const unsigned address = i.src[0].code;
    const unsigned data = i.src[1].code;
    const unsigned dst = i.dst[0].code;
    const unsigned offsets = static_cast<uint32_t>(i.hex) & 0xffffu;
    if (lds.empty() || (op != 0 && op != 5 && op != 6 && op != 7 && op != 8 && op != 13 &&
                        op != 14 && op != 32 && op != 54 && op != 55 && op != 77 && op != 118) ||
        (op == 77 && data == 255) || ((op == 55 || op == 118) && dst == 255)) return false;

    const auto wordLimit = (std::min)(lds.size(), size_t{s[124] / 4});
    for (uint64_t active = Exec(); active; active &= active - 1) {
        const auto lane = std::countr_zero(active);
        const uint32_t base = v[address][lane];
        const uint32_t index = (base + (two ? (offsets & 255u) * 4 : offsets)) / (pair ? 8 : 4) * (pair ? 2 : 1);
        const uint32_t second = two ? (base + (offsets >> 8) * 4) / 4 : index + 1;
        const auto read = [&](uint32_t slot) { return slot < wordLimit ? lds[slot] : 0; };
        const auto write = [&](uint32_t slot, uint32_t value) { if (slot < wordLimit) lds[slot] = value; };
        const uint32_t value = v[data][lane];
        switch (op) {
            case 0: write(index, read(index) + value); break;
            case 5: write(index, uint32_t((std::min)(int32_t(read(index)), int32_t(value)))); break;
            case 6: write(index, uint32_t((std::max)(int32_t(read(index)), int32_t(value)))); break;
            case 7: write(index, (std::min)(read(index), value)); break;
            case 8: write(index, (std::max)(read(index), value)); break;
            case 13: write(index, value); break;
            case 14: write(index, value); write(second, v[i.src[2].code][lane]); break;
            case 32: {
                const uint32_t old = read(index);
                write(index, old + value);
                v[dst][lane] = old;
                break;
            }
            case 54: v[dst][lane] = read(index); break;
            case 55:
            case 118: v[dst][lane] = read(index); v[dst + 1][lane] = read(second); break;
            case 77: write(index, value); write(second, v[data + 1][lane]); break;
        }
    }
    return true;
}

bool Wave::MemoryOp(const GcnInst& i, Transaction& transaction) {
    if (i.encoding == InstEncoding::MIMG) {
        const uint32_t flags = static_cast<uint32_t>(i.hex);
        const unsigned base = i.src[2].code * 4;
        const unsigned address = i.src[0].code;
        const unsigned data = i.src[1].code;
        const unsigned mask = (flags >> 8) & 15;
        const bool array = (flags & (1u << 14)) != 0;
        const bool loadMip = i.opcode == 1;
        const bool store = i.opcode == 8;
        const bool sampleLod = i.opcode == 36;
        const bool sample = sampleLod || i.opcode == 39;
        if ((!loadMip && !store && !sample && i.opcode != 0) || (flags & ((1u << 16) | (1u << 17))) != 0 ||
            (store && array) || base + 8 > 104 ||
            data + std::popcount(mask) > 256) return false;
        const auto resource = std::span<const uint32_t, 8>(s.data() + base, 8);
        const uint32_t type = resource[3] >> 28;
        const bool oneDimensional = type == 8 || type == 12;
        const bool hasLayer = array || type == 11;
        const unsigned dimensions = (oneDimensional ? 1u : 2u) + hasLayer;
        const unsigned used = dimensions + (sampleLod || loadMip);
        const unsigned samplerIndex = i.src[3].code * 4;
        if (type == 10 || address + used > 256 || (sample && samplerIndex + 4 > 104)) return false;
        for (uint64_t active = Exec(); active; active &= active - 1) {
            const auto lane = std::countr_zero(active);
            std::array<uint32_t, 4> texel{};
            const auto x = v[address][lane];
            const auto y = oneDimensional ? 0u : v[address + 1][lane];
            if (store) {
                unsigned reg = data;
                for (unsigned component = 0; component < texel.size(); ++component)
                    if (mask & (1u << component)) texel[component] = v[reg++][lane];
                if (!transaction.memory.WriteImageTexel(resource, x, y, mask, texel)) return false;
            } else {
                const auto layer = hasLayer ? v[address + dimensions - 1][lane] : 0;
                if (sample) {
                    const ImageSampleCoord coord{Float(x), Float(y), Float(layer),
                                                 sampleLod ? Float(v[address + dimensions][lane]) : 0};
                    const auto sampler = std::span<const uint32_t, 4>(s.data() + samplerIndex, 4);
                    if (!transaction.memory.SampleImageTexel(resource, sampler, coord, texel)) return false;
                } else {
                    const ImageTexelCoord coord{x, y, layer, loadMip ? v[address + dimensions][lane] : 0};
                    if (!transaction.memory.ReadImageTexel(resource, coord, texel)) return false;
                }
                unsigned reg = data;
                for (unsigned component = 0; component < texel.size(); ++component)
                    if (mask & (1u << component)) v[reg++][lane] = texel[component];
            }
        }
        return true;
    }
    if (i.encoding == InstEncoding::DS) {
        constexpr uint32_t gdsSelect = 1u << 17;
        if (!(uint32_t(i.hex) & gdsSelect)) return LocalDataOp(i, transaction.lds);
        if (i.opcode != 62) return false;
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
    bool uint16 = false;
    bool uint16x4 = false;
    bool sint16x4 = false;
    bool store;
    if (typed) {
        words = (i.opcode & 3) + 1;
        store = i.opcode >= 4;
        format = i.encoding == InstEncoding::MTBUF ? i.mtbufDfmt :
            (descriptor[3] >> 15) & 15;
        const unsigned number = i.encoding == InstEncoding::MTBUF ? i.mtbufNfmt : (descriptor[3] >> 12) & 7;
        uint16 = format == 2 && number == 4;
        uint16x4 = format == 12 && number == 4;
        sint16x4 = format == 12 && number == 5;
        constexpr unsigned components[] = {0, 0, 1, 0, 1, 2, 0, 0, 0, 4, 4, 2, 4, 3, 4, 0};
        if (components[format] < words ||
            ((format == 2 || format == 5) && !uint16 && (store || number != 7)) ||
            (format == 9 && (store || number != 1)) ||
            (format == 10 && (store || number != 0)) ||
            (format == 12 && (store || (!uint16x4 && !sint16x4 && number != 6)))) return false;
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
            if (uint16) {
                const auto shift = (address & 2) * 8;
                const uint32_t value = (std::min)(v[data][lane], 0xffffu);
                const uint32_t merged = (values[0] & ~(0xffffu << shift)) | (value << shift);
                if (!transaction.Store(address & ~uint64_t{3}, merged)) return false;
            } else {
                for (unsigned k = 0; k < words; ++k)
                    if (!transaction.Store(address + k * 4, v[data + k][lane])) return false;
            }
        } else {
            if (format == 2) {
                const uint32_t raw = (values[0] >> ((address & 2) * 8)) & 0xffffu;
                values[0] = uint16 ? raw : ExpandFloat16(raw);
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
                    const uint16_t raw = packed[k / 2] >> ((k % 2) * 16);
                    const auto half = static_cast<int16_t>(raw);
                    values[k] = uint16x4 ? raw : sint16x4 ? static_cast<uint32_t>(half)
                                                         : Bits((2.0f * half + 1.0f) / 65535.0f);
                }
            }
            for (unsigned k = 0; k < words; ++k) {
                if (i.encoding == InstEncoding::MUBUF && (format == 2 || format == 9 || format == 12)) {
                    const unsigned select = (descriptor[3] >> (k * 3)) & 7;
                    if (select == 2 || select == 3) return false;
                    const uint32_t constant = uint16 || uint16x4 || sint16x4 ? select : Bits(static_cast<float>(select));
                    v[data + k][lane] = select >= 4 ? values[select - 4] : constant;
                } else {
                    v[data + k][lane] = values[k];
                }
            }
        }
    }
    return true;
}

}  // namespace fl::shaders::compute
