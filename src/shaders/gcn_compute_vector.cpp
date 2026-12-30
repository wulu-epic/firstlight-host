#include "shaders/gcn_compute_internal.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace fl::shaders::compute {
namespace {

template <class T> bool IntegerCompare(unsigned op, T a, T b) {
    switch (op & 7) {
    case 0: return false;
    case 1: return a < b;
    case 2: return a == b;
    case 3: return a <= b;
    case 4: return a > b;
    case 5: return a != b;
    case 6: return a >= b;
    default: return true;
    }
}

bool FloatCompare(unsigned op, float a, float b) {
    const unsigned relation = std::isunordered(a, b) ? 8 : a < b ? 1 : a == b ? 2 : 4;
    return (op & relation) != 0;
}

unsigned FloatClass(uint32_t value) {
    const uint32_t exponent = value & 0x7f800000;
    const uint32_t fraction = value & 0x007fffff;
    const bool negative = value >> 31;
    if (exponent == 0x7f800000) {
        if (fraction) return (fraction & 0x00400000) ? 1 : 0;
        return negative ? 2 : 9;
    }
    if (exponent) return negative ? 3 : 8;
    if (fraction) return negative ? 4 : 7;
    return negative ? 5 : 6;
}

uint32_t ConvertInt(float a, bool signedResult) {
    if (std::isnan(a)) return 0;
    if (signedResult) {
        if (a >= 2147483648.0f) return 0x7fffffff;
        if (a <= -2147483648.0f) return 0x80000000;
        return uint32_t(int32_t(a));
    }
    if (a <= 0) return 0;
    return a >= 4294967296.0f ? 0xffffffff : uint32_t(a);
}

float CubeCoordinate(unsigned opcode, float x, float y, float z) {
    const auto ax = std::fabs(x), ay = std::fabs(y), az = std::fabs(z);
    const unsigned axis = az >= ay && az >= ax ? 2 : ay >= ax ? 1 : 0;
    const float major = axis == 2 ? z : axis == 1 ? y : x;
    const float sign = std::signbit(major) ? -1.f : 1.f;
    switch (opcode) {
    case 324: return static_cast<float>(axis * 2 + (major < 0));
    case 325: return axis == 2 ? sign * x : axis == 1 ? x : -sign * z;
    case 326: return axis == 1 ? sign * z : -y;
    default: return 2.f * major;
    }
}

float RoundTiesToEven(float x) {
    if (std::fabs(x) >= 8388608.f || !std::isfinite(x)) return x;
    const float base = std::floor(x);
    const float remainder = x - base;
    const float rounded = (remainder > .5f || (remainder == .5f && std::fmod(base, 2.f) != 0)) ? base + 1.f : base;
    return std::copysign(rounded, x);
}

} // namespace

bool Wave::Vector(const GcnInst& i) {
    const auto enc = i.encoding;
    const unsigned op = i.opcode;
    const uint32_t lo = uint32_t(i.hex), hi = uint32_t(i.hex >> 32);
    if (enc != InstEncoding::VOP1 && enc != InstEncoding::VOP2 &&
        enc != InstEncoding::VOP3 && enc != InstEncoding::VOPC) return false;
    const uint64_t active = Exec();
    const bool wide = enc == InstEncoding::VOP3;
    const bool compare = enc == InstEncoding::VOPC || (wide && op < 256);
    const unsigned dst = wide ? lo & 255 : (lo >> 17) & 255;
    if (enc == InstEncoding::VOP1 && op == 2) {
        if (dst >= 104 && dst != 106 && dst != 107 && dst != 124) return false;
        s[dst] = Source(lo & 511, active ? std::countr_zero(active) : 0, i.literalDword);
        return good;
    }
    if (!active) return true;
    uint64_t predicate = 0;
    uint64_t carry = Pair(106);
    for (uint64_t pending = active; pending; pending &= pending - 1) {
        const unsigned lane = std::countr_zero(pending);
        const uint64_t bit = uint64_t{1} << lane;
        const unsigned aSel = wide ? hi & 511 : lo & 511;
        const unsigned bSel = wide ? hi >> 9 & 511 : 256 + (lo >> 9 & 255);
        const unsigned cSel = wide ? hi >> 18 & 511 : 128;
        uint32_t a = Source(aSel, lane, i.literalDword);
        uint32_t b = enc == InstEncoding::VOP1 ? 0 : Source(bSel, lane, i.literalDword);
        uint32_t c = wide ? Source(cSel, lane, i.literalDword) : 0;
        if (wide) {
            uint32_t* operands[] = {&a, &b, &c};
            for (unsigned n = 0; n < 3; ++n) {
                if (lo & (1u << (8 + n))) *operands[n] &= 0x7fffffff;
                if (hi & (1u << (29 + n))) *operands[n] ^= 0x80000000;
            }
        }
        if (!good) return false;
        const float x = Float(a), y = Float(b), z = Float(c);
        if (compare) {
            bool test;
            if (op == 0x88 || op == 0x98) test = (b & (1u << FloatClass(a))) != 0;
            else if (op < 32) test = FloatCompare(op & 15, x, y);
            else if ((op & 0xe8) == 0x80) test = IntegerCompare(op, int32_t(a), int32_t(b));
            else if ((op & 0xe8) == 0xc0) test = IntegerCompare(op, a, b);
            else return false;
            if (test) predicate |= bit;
            continue;
        }
        unsigned kind = enc == InstEncoding::VOP1 ? 1 : 2;
        unsigned valueOp = op;
        if (wide) {
            if (op >= 384) { kind = 1; valueOp -= 384; }
            else if (op >= 320) kind = 3;
            else valueOp -= 256;
        }
        uint32_t value;
        if (kind == 1) {
            switch (valueOp) {
            case 1: value = a; break;
            case 4: {
                // V_CVT_F64_I32: the 64-bit result spans vdst:vdst+1. The
                // adaptive analyzer (0x16dabc200) uses it for the display
                // writer's scalar weights; without it every dispatch of
                // that shader is rejected and the writer runs on stale
                // weights.
                if (dst >= 255) return false;
                const uint64_t f64 = std::bit_cast<uint64_t>(double(int32_t(a)));
                v[dst + 1][lane] = uint32_t(f64 >> 32);
                value = uint32_t(f64);
                break;
            }
            case 16: value = Bits(std::bit_cast<float>(ExpandFloat16(a & 0xffffu))); break; // v_cvt_f32_f16
            case 5: value = Bits(float(int32_t(a))); break;
            case 6: value = Bits(float(a)); break;
            case 7: value = ConvertInt(x, false); break;
            case 8: value = ConvertInt(x, true); break;
            case 32: value = Bits(x - std::floor(x)); break;
            case 35: value = Bits(RoundTiesToEven(x)); break;
            case 36: value = Bits(std::floor(x)); break;
            case 37: value = Bits(std::exp2(x)); break;
            case 39: value = Bits(std::log2(x)); break;
            case 42: value = Bits(1.0f / x); break;
            case 46: value = Bits(1.0f / std::sqrt(x)); break;
            case 51: value = Bits(std::sqrt(x)); break;
            case 53: value = Bits(std::sin(x * (2.0f * std::numbers::pi_v<float>))); break;
            case 54: value = Bits(std::cos(x * (2.0f * std::numbers::pi_v<float>))); break;
            default: return false;
            }
        } else if (kind == 3) {
            switch (valueOp) {
            case 321: value = Bits(x * y + z); break;
            case 322: {
                const auto signed24 = [](uint32_t value) {
                    return static_cast<int32_t>((value & 0xffffffu) ^ 0x800000u) - 0x800000;
                };
                value = static_cast<uint32_t>(int64_t{signed24(a)} * signed24(b)) + c;
                break;
            }
            case 323: value = (a & 0xffffffu) * (b & 0xffffffu) + c; break;
            case 324: case 325: case 326: case 327: value = Bits(CubeCoordinate(valueOp, x, y, z)); break;
            case 328: {
                const uint32_t width = c & 31;
                value = (a >> (b & 31)) & ((uint32_t{1} << width) - 1);
                break;
            }
            case 331: value = Bits(std::fma(x, y, z)); break;
            case 337: value = Bits(std::fmin(x, std::fmin(y, z))); break;
            case 338: value = uint32_t((std::min)({int32_t(a), int32_t(b), int32_t(c)})); break;
            case 340: value = Bits(std::fmax(x, std::fmax(y, z))); break;
            case 341: value = uint32_t((std::max)({int32_t(a), int32_t(b), int32_t(c)})); break;
            case 343: value = Bits(std::fmax(std::fmin(x, y), std::fmin(std::fmax(x, y), z))); break;
            case 349: value = (a >= b ? a - b : b - a) + c; break;
            case 363: value = a * b; break;
            default: return false;
            }
        } else {
            switch (valueOp) {
            case 0: value = ((wide ? SourcePair(cSel, i.literalDword) : Pair(106)) & bit) ? b : a; break;
            case 3: value = Bits(x + y); break;
            case 4: value = Bits(x - y); break;
            case 5: value = Bits(y - x); break;
            case 8: value = Bits(x * y); break;
            case 15: value = Bits(std::fmin(x,y)); break;
            case 16: value = Bits(std::fmax(x, y)); break;
            case 17: value = uint32_t((std::min)(int32_t(a), int32_t(b))); break;
            case 18: value = uint32_t((std::max)(int32_t(a), int32_t(b))); break;
            case 19: value = (std::min)(a, b); break;
            case 20: value = (std::max)(a, b); break;
            case 21: value = a >> (b & 31); break;
            case 22: value = b >> (a & 31); break;
            case 23: value = uint32_t(int32_t(a) >> (b & 31)); break;
            case 24: value = uint32_t(int32_t(b) >> (a & 31)); break;
            case 25: value = a << (b & 31); break;
            case 26: value = b << (a & 31); break;
            case 27: value = a & b; break;
            case 28: value = a | b; break;
            case 29: value = a ^ b; break;
            case 31: value = Bits(x * y + Float(v[dst][lane])); break;
            case 32: value = Bits(x * Float(i.literalDword) + y); break;
            case 33: value = Bits(x * y + Float(i.literalDword)); break;
            case 35: case 36: {
                const unsigned below = valueOp == 35 ? (std::min)(lane, 32u) : lane > 32 ? lane - 32 : 0;
                const uint32_t mask = below == 32 ? ~0u : (uint32_t{1} << below) - 1;
                value = b + std::popcount(a & mask);
                break;
            }
            case 37: case 38:
                value = valueOp == 37 ? a + b : a - b;
                if (valueOp == 37 ? value < a : a < b) carry |= bit;
                else carry &= ~bit;
                break;
            default: return false;
            }
        }
        if (wide) {
            const unsigned omod = hi >> 27 & 3;
            if (omod) value = Bits(Float(value) * (omod == 1 ? 2.f : omod == 2 ? 4.f : 0.5f));
            if (lo & (1u << 11)) value = Bits(std::clamp(Float(value), 0.f, 1.f));
        }
        v[dst][lane] = value;
    }
    if (compare) {
        const unsigned cond = wide ? dst : 106;
        if (cond >= 127) return false;
        Pair(cond, predicate);
        if (op & 16) Pair(126, predicate);
    }
    if ((enc == InstEncoding::VOP2 && (op == 37 || op == 38))) Pair(106, carry);
    return good;
}

}  // namespace fl::shaders::compute
