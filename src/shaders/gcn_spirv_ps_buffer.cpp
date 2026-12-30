#include "shaders/gcn_spirv_ctx.h"

namespace fl::shaders {

bool GcnSpirvCtx::EmitRawBufferLoad(const GcnInst& inst) {
    const uint32_t opcode = inst.opcode;
    constexpr uint32_t counts[] = {1, 2, 4, 3};
    const uint32_t count = counts[opcode & 3];
    const uint32_t start = inst.bufOffset / 4;
    const uint32_t dest = inst.src[1].code;
    const uint32_t group = inst.src[2].code;
    const uint32_t words = psRawStride * psRawRecords;
    if (!psRawBuffer || opcode < 12 || opcode > 15 || !inst.bufIdxen || inst.bufOffen ||
        (inst.hex & 0x8000) || inst.bufOffset % 4 || inst.src[3].field != OperandField::ConstZero ||
        group >= 32 || !(psRawSgprMask & (1u << group)) ||
        start + count > (psRawLinearOffsets ? words : psRawStride) ||
        dest + count > vRegCount) return false;

    bool ok = true;
    const uint32_t record = SrcU32(inst, 0, &ok);
    if (!ok) return false;
    const uint32_t zero = w.ConstU32(tU32, 0);
    // The instruction's byte offset is applied after the indexed stride.
    // A load can cross a record boundary while staying inside the V#.
    const uint32_t recordLimit = (words - start - count) / psRawStride + 1;
    const uint32_t bounds[] = {record, w.ConstU32(tU32, recordLimit)};
    const uint32_t inBounds = w.EmitOp(tBool, kOpULessThan, bounds, 2);
    const uint32_t selectRecord[] = {inBounds, record, zero};
    const uint32_t safeRecord = w.EmitOp(tU32, kOpSelect, selectRecord, 3);
    const uint32_t scale[] = {safeRecord, w.ConstU32(tU32, psRawStride)};
    const uint32_t base = w.EmitOp(tU32, kOpIMul, scale, 2);
    const uint32_t image = Load(psRawBuffer, tScalarBuf);
    for (uint32_t word = 0; word < count; ++word) {
        const uint32_t add[] = {base, w.ConstU32(tU32, start + word)};
        const uint32_t address = w.EmitOp(tU32, kOpIAdd, add, 2);
        const uint32_t fetch[] = {image, address};
        const uint32_t texel = w.EmitOp(tUVec4, kOpImageFetch, fetch, 2);
        const uint32_t extract[] = {texel, 0};
        const uint32_t bits = w.EmitOp(tU32, kOpCompositeExtract, extract, 2);
        const uint32_t selectValue[] = {inBounds, bits, zero};
        const uint32_t value = w.EmitOp(tU32, kOpSelect, selectValue, 3);
        VStore(dest + word, w.EmitOp(tF32, kOpBitcast, &value, 1));
    }
    return true;
}

}  // namespace fl::shaders
