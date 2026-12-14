// G4: a minimal SPIR-V word-stream writer for the movie shader pair's
// translation. See spirv_writer.cpp for the provenance notes.
#pragma once

#include <cstdint>
#include <vector>

namespace fl::shaders {

class SpirvWriter {
public:
    SpirvWriter();

    // A fresh result id (ids grow from 1; the bound = the last issued).
    uint32_t Id();

    // Raw instruction append (the word count is derived).
    void Op(uint16_t opcode, const uint32_t* operands, uint32_t count);

    // Preamble.
    void OpCapability(uint32_t cap);
    void OpMemoryModel(uint32_t addressing, uint32_t model);
    void OpEntryPoint(uint32_t model, uint32_t fn, const char* name);
    // With an interface list (forward references are legal in SPIR-V).
    void OpEntryPointIf(uint32_t model, uint32_t fn, const char* name,
                        const uint32_t* iface, uint32_t count);
    void OpExecutionMode(uint32_t fn, uint32_t mode);
    void OpName(uint32_t target, const char* name);
    void OpDecorate(uint32_t target, uint32_t deco);
    void OpDecorateLit(uint32_t target, uint32_t deco, uint32_t lit);
    void OpMemberDecorateLit(uint32_t target, uint32_t member,
                             uint32_t deco, uint32_t lit);
    uint32_t ExtInstImport(const char* set);

    // Types (memoized).
    uint32_t TypeVoid();
    uint32_t TypeFloat(uint32_t width);
    uint32_t TypeInt(uint32_t width, uint32_t signedness);
    uint32_t TypeBool();
    uint32_t TypeSampler();
    uint32_t TypeVector(uint32_t compType, uint32_t count);
    uint32_t TypeImage(uint32_t sampledType, uint32_t dim, uint32_t depth,
                       uint32_t arrayed, uint32_t ms, uint32_t sampled,
                       uint32_t format);
    uint32_t TypeSampledImage(uint32_t imageType);
    uint32_t TypePointer(uint32_t storage, uint32_t pointee);
    uint32_t TypeFunction(uint32_t ret, const uint32_t* params,
                          uint32_t count);

    // Type instructions: {wc, id, operands...} - no result type.
    uint32_t TypeArray(uint32_t elemType, uint32_t length);
    uint32_t TypeStruct(const uint32_t* members, uint32_t count);

    // Constants (memoized by value bits).
    uint32_t ConstU32(uint32_t type, uint32_t value);
    uint32_t ConstF32(uint32_t type, float value);

    // Preallocated-result-id variants: reserve the ids with Id(),
    // let the annotation section name them, emit the instructions
    // here afterwards (the layout-decorations-before-types rule).
    void ConstU32At(uint32_t id, uint32_t type, uint32_t value);
    void TypeArrayAt(uint32_t id, uint32_t elemType, uint32_t length);
    void TypeStructAt(uint32_t id, const uint32_t* members,
                      uint32_t count);

    // Value instructions: result type + fresh id + operands.
    // EmitOp with a preallocated result id: the word order is
    // count, result type, result id, then the operands.
    void EmitOpAt(uint32_t resultType, uint32_t id, uint16_t opcode,
                  const uint32_t* operands, uint32_t count);
    uint32_t EmitOp(uint32_t resultType, uint16_t opcode,
                    const uint32_t* operands, uint32_t count);
    // Result-id-only instructions (OpLabel).
    uint32_t EmitLabel();
    // Emit with a PREALLOCATED result id (the SPIR-V layout wants
    // the entry point before the globals, so their ids are allocated
    // first and the variables are emitted later).
    void EmitVoidOpAt(uint32_t id, uint16_t opcode, const uint32_t* operands,
                      uint32_t count);
    void OpStore(uint32_t ptr, uint32_t value);
    // OpVariable with a preallocated result id: the operand order is
    // count, result type, result id, storage class.
    void OpVariableAt(uint32_t id, uint32_t ptrType, uint32_t storage);
    // No-result instructions (OpReturn, OpFunctionEnd).
    void EmitVoidOp(uint16_t opcode, const uint32_t* operands,
                    uint32_t count);

    // The module word stream (header + ops; the bound backpatched).
    std::vector<uint32_t> Take();

private:
    static bool SafeBeforeConstants(uint16_t opcode);
    // The constants family + OpTypePointer: never legal in the
    // function region; past the preamble these defer to the
    // types/constants section (spliced at Take).
    bool DeferWorthy(uint16_t opcode);

    struct VecKey {
        uint32_t comp;
        uint32_t count;
        uint32_t id;
    };
    struct ImgKey {
        uint32_t sampledType;
        uint32_t dim;
        uint32_t depth;
        uint32_t arrayed;
        uint32_t ms;
        uint32_t sampled;
        uint32_t format;
        uint32_t id;
    };
    struct PairKey {
        uint32_t a;
        uint32_t b;
        uint32_t id;
    };
    struct FnKey {
        uint32_t ret;
        std::vector<uint32_t> params;
        uint32_t id;
    };
    struct ConstKey {
        uint32_t type;
        uint32_t value[2];
        uint32_t id;
    };

    void PushString(const char* s);

    std::vector<uint32_t> words_;
    // Decorations can target instruction results emitted after the
    // type section. Keep them separate and splice them into the
    // annotation section during Take(), before the first OpType*.
    std::vector<uint32_t> annotations_;
    // The SPIR-V constant-deferral law: OpConstant is legal only in
    // the types/constants section; every constant the translator asks
    // for at ANY point lands there (Take splices them at the first
    // non-section instruction, recorded when it is emitted).
    std::vector<uint32_t> deferredConsts_;
    static constexpr size_t kNoFlushPos = static_cast<size_t>(-1);
    size_t deferredFlush_ = kNoFlushPos;
    uint32_t bound_ = 0;
    uint32_t voidId_ = 0;
    uint32_t f32Id_ = 0;
    uint32_t i32Id_ = 0;
    uint32_t u32Id_ = 0;
    uint32_t boolId_ = 0;
    uint32_t samplerId_ = 0;
    std::vector<VecKey> vecMemo_;
    std::vector<ImgKey> imgMemo_;
    std::vector<PairKey> sampImgMemo_;
    std::vector<PairKey> ptrMemo_;
    std::vector<PairKey> arrMemo_;
    std::vector<FnKey> fnMemo_;
    std::vector<ConstKey> constMemo_;
};

}  // namespace fl::shaders
