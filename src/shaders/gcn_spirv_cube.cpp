#include "shaders/gcn_spirv_ctx.h"

namespace fl::shaders {

bool GcnSpirvCtx::EmitCubeCoordinate(const GcnInst& inst) {
    if (Vop3HasModifiers(inst) || inst.dst[0].code >= vRegCount) return false;
    bool ok = true;
    const uint32_t x = SrcF32(inst, 0, &ok);
    const uint32_t y = SrcF32(inst, 1, &ok);
    const uint32_t z = SrcF32(inst, 2, &ok);
    if (!ok) return false;

    const auto binary = [&](uint32_t type, uint16_t op, uint32_t a, uint32_t b) {
        const uint32_t args[] = {a, b};
        return w.EmitOp(type, op, args, 2);
    };
    const auto select = [&](uint32_t condition, uint32_t yes, uint32_t no) {
        const uint32_t args[] = {condition, yes, no};
        return w.EmitOp(tF32, kOpSelect, args, 3);
    };
    const auto ax = ExtInst1(tF32, kGlslFAbs, x);
    const auto ay = ExtInst1(tF32, kGlslFAbs, y);
    const auto az = ExtInst1(tF32, kGlslFAbs, z);
    const auto useY = binary(tBool, kOpFOrdGreaterThanEqual, ay, ax);
    const auto ab = ExtInst2(tF32, kGlslFMax, ax, ay);
    const auto useZ = binary(tBool, kOpFOrdGreaterThanEqual, az, ab);
    const auto major = select(useZ, z, select(useY, y, x));
    const auto negative = binary(tBool, kOpFOrdLessThan, major, w.ConstF32(tF32, 0.f));
    const auto sign = select(negative, w.ConstF32(tF32, -1.f), w.ConstF32(tF32, 1.f));
    uint32_t value = 0;
    switch (inst.opcode) {
    case 324: {
        const auto face = select(useZ, w.ConstF32(tF32, 4.f),
            select(useY, w.ConstF32(tF32, 2.f), w.ConstF32(tF32, 0.f)));
        const auto offset = select(negative, w.ConstF32(tF32, 1.f), w.ConstF32(tF32, 0.f));
        value = binary(tF32, kOpFAdd, face, offset);
        break;
    }
    case 325: {
        const auto signedX = binary(tF32, kOpFMul, sign, x);
        const auto signedZ = binary(tF32, kOpFMul, sign, z);
        value = select(useZ, signedX, select(useY, x, w.EmitOp(tF32, kOpFNegate, &signedZ, 1)));
        break;
    }
    case 326: {
        const auto signedZ = binary(tF32, kOpFMul, sign, z);
        const auto negativeY = w.EmitOp(tF32, kOpFNegate, &y, 1);
        value = select(useZ, negativeY, select(useY, signedZ, negativeY));
        break;
    }
    case 327:
        value = binary(tF32, kOpFMul, major, w.ConstF32(tF32, 2.f));
        break;
    default:
        return false;
    }
    VStore(inst.dst[0].code, value);
    return true;
}

uint32_t GcnSpirvCtx::EmitCubeFaceUv(uint32_t u, uint32_t v, uint32_t face, bool singleTexel) {
    const auto one = w.ConstF32(tF32, 1.f);
    const auto lo = w.ConstF32(tF32, 0.5f / 8);
    const auto hi = w.ConstF32(tF32, 1.f - 0.5f / 8);
    const auto faceCoordinate = [&](uint32_t coordinate) {
        if (singleTexel) return w.ConstF32(tF32, 0.5f);
        const uint32_t shift[] = {coordinate, one};
        return ExtInst3(tF32, kGlslFClamp, w.EmitOp(tF32, kOpFSub, shift, 2), lo, hi);
    };
    // GCN's projected UV has a bias of one. Clamp to each face's texel
    // centers before remapping V so filtering never crosses a face edge.
    const uint32_t row[] = {faceCoordinate(v), face};
    const uint32_t scale[] = {w.EmitOp(tF32, kOpFAdd, row, 2), w.ConstF32(tF32, 1.f / 6)};
    const uint32_t uv[] = {faceCoordinate(u), w.EmitOp(tF32, kOpFMul, scale, 2)};
    return w.EmitOp(tV2, kOpCompositeConstruct, uv, 2);
}

}  // namespace fl::shaders
