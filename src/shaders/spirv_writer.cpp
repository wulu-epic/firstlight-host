// G4: a minimal SPIR-V word-stream writer for the movie shader pair's
// translation. Emits the module header (magic 0x07230203, version
// 1.0, the generator id, the id bound backpatched at Take, schema 0)
// and packs every instruction as (wordcount << 16) | opcode. The
// opcode/decoration/builtin numbers below are pinned against the
// SPIRV-Headers spirv.py and GLSL.std.450.h grammars (fetched
// 2026-12), not from memory. Types and constants are memoized so the
// translator can call the lookups freely. No game data.

#include "shaders/spirv_writer.h"

#include <cstring>

namespace fl::shaders {

namespace {
constexpr uint32_t kMagic = 0x07230203u;
constexpr uint32_t kVersion = 0x00010000u;  // SPIR-V 1.0
constexpr uint32_t kGenerator = 0u;     // firstlight-host
}  // namespace

SpirvWriter::SpirvWriter() {
    // Reserve the header words; Take() overwrites them.
    words_.push_back(kMagic);
    words_.push_back(kVersion);
    words_.push_back(kGenerator);
    words_.push_back(0);  // bound placeholder
    words_.push_back(0);  // schema
}

uint32_t SpirvWriter::Id() { return ++bound_; }

bool SpirvWriter::SafeBeforeConstants(uint16_t opcode) {
    // The sections OpConstant may precede: debug + annotation
    // (OpName 5, OpExtInstImport 11, OpMemoryModel 14, OpEntryPoint
    // 15, OpExecutionMode 16, OpCapability 17, OpDecorate 71,
    // OpMemberDecorate 72) and the type family itself (19..33).
    if (opcode == 43) return true;  // a constant is its own section
    return (opcode >= 5 && opcode <= 5) ||
           (opcode >= 11 && opcode <= 17) || opcode == 71 ||
           opcode == 72 || (opcode >= 19 && opcode <= 33);
}

// The constants family + type pointers, all of which must live in
// the types/constants section (never in the function region): see
// the deferral law in Op()/EmitOp().
bool SpirvWriter::DeferWorthy(uint16_t opcode) {
    // OpConstant(True 41 / False 42 / 43 / Composite 44) + 32.
    return opcode == 43 || opcode == 32 || opcode == 42 ||
           opcode == 41 || opcode == 44;
}

void SpirvWriter::Op(uint16_t opcode, const uint32_t* operands,
                     uint32_t count) {
    if (DeferWorthy(opcode) && deferredFlush_ != kNoFlushPos) {
        // The constants family defers as one: OpConstant 43,
        // OpConstantFalse 40, OpConstantTrue 41, OpConstantComposite
        // 44 - plus OpTypePointer 32 (a body-path type word: the
        // push-constant access chain asks for the float pointer
        // mid-function; types/constants may not live in the function
        // declaration region; the Khronos spirv-val names each
        // violation).
        // OpConstant is legal only in the types/constants section,
        // but the GCN translator emits literals from deep inside the
        // body walk (the imm-float operand table, export zero-fills).
        // While the preamble sections are still streaming (no spill
        // point yet) a constant belongs inline exactly where it was
        // asked for - types may NOT forward-reference constants
        // (measured: OpTypeArray %float %uint_16 with a deferred
        // length = "Operand requires a previous definition"). Once
        // the body region started, defer and splice at the spill
        // point in Take().
        if (deferredFlush_ != kNoFlushPos) {
            deferredConsts_.push_back(
                (static_cast<uint32_t>(count + 1) << 16) | opcode);
            deferredConsts_.insert(deferredConsts_.end(), operands,
                                   operands + count);
            return;
        }
    }
    if (deferredFlush_ == kNoFlushPos && !SafeBeforeConstants(opcode)) {
        // The first instruction outside the safe prefix = the spill
        // point (an OpVariable starts the globals; a label starts the
        // code). Constants splice before this word.
        deferredFlush_ = words_.size();
    }
    words_.push_back((static_cast<uint32_t>(count + 1) << 16) | opcode);
    words_.insert(words_.end(), operands, operands + count);
}

void SpirvWriter::OpCapability(uint32_t cap) { Op(17, &cap, 1); }

void SpirvWriter::OpMemoryModel(uint32_t addressing, uint32_t model) {
    const uint32_t ops[2] = {addressing, model};
    Op(14, ops, 2);
}

void SpirvWriter::OpEntryPoint(uint32_t model, uint32_t fn,
                               const char* name) {
    const size_t before = words_.size();
    words_.push_back(0);  // count-word placeholder
    words_.push_back(model);
    words_.push_back(fn);
    PushString(name);
    words_.push_back(0);  // the interface id list (empty)
    const uint32_t count = static_cast<uint32_t>(words_.size() - before);
    words_[before] = (count << 16) | 15u;
}

void SpirvWriter::OpEntryPointIf(uint32_t model, uint32_t fn,
                                 const char* name, const uint32_t* iface,
                                 uint32_t count) {
    const size_t before = words_.size();
    words_.push_back(0);  // count-word placeholder
    words_.push_back(model);
    words_.push_back(fn);
    PushString(name);
    words_.insert(words_.end(), iface, iface + count);
    const uint32_t cnt = static_cast<uint32_t>(words_.size() - before);
    words_[before] = (cnt << 16) | 15u;
}

void SpirvWriter::OpExecutionMode(uint32_t fn, uint32_t mode) {
    const uint32_t ops[2] = {fn, mode};
    Op(16, ops, 2);
}

void SpirvWriter::OpName(uint32_t target, const char* name) {
    const size_t before = words_.size();
    words_.push_back(0);  // count-word placeholder
    words_.push_back(target);
    PushString(name);
    const uint32_t count = static_cast<uint32_t>(words_.size() - before);
    words_[before] = (count << 16) | 5u;
}

void SpirvWriter::OpDecorate(uint32_t target, uint32_t deco) {
    annotations_.push_back((3u << 16) | 71u);
    annotations_.push_back(target);
    annotations_.push_back(deco);
}

void SpirvWriter::OpDecorateLit(uint32_t target, uint32_t deco,
                                uint32_t lit) {
    annotations_.push_back((4u << 16) | 71u);
    annotations_.push_back(target);
    annotations_.push_back(deco);
    annotations_.push_back(lit);
}

void SpirvWriter::OpMemberDecorateLit(uint32_t target, uint32_t member,
                                      uint32_t deco, uint32_t lit) {
    // OpMemberDecorate (72): target, member, decoration, literal.
    annotations_.push_back((5u << 16) | 72u);
    annotations_.push_back(target);
    annotations_.push_back(member);
    annotations_.push_back(deco);
    annotations_.push_back(lit);
}

uint32_t SpirvWriter::ExtInstImport(const char* set) {
    const uint32_t id = Id();
    const size_t before = words_.size();
    words_.push_back(0);  // count-word placeholder
    words_.push_back(id);
    PushString(set);
    const uint32_t count = static_cast<uint32_t>(words_.size() - before);
    words_[before] = (count << 16) | 11u;
    return id;
}

uint32_t SpirvWriter::TypeVoid() {
    if (voidId_ == 0) {
        voidId_ = Id();
        Op(19, &voidId_, 1);
    }
    return voidId_;
}

uint32_t SpirvWriter::TypeFloat(uint32_t width) {
    if (width == 32 && f32Id_ != 0) return f32Id_;
    const uint32_t id = Id();
    const uint32_t ops[2] = {id, width};
    Op(22, ops, 2);
    if (width == 32) f32Id_ = id;
    return id;
}

uint32_t SpirvWriter::TypeInt(uint32_t width, uint32_t signedness) {
    if (width == 32) {
        if (signedness && i32Id_ != 0) return i32Id_;
        if (!signedness && u32Id_ != 0) return u32Id_;
    }
    const uint32_t id = Id();
    const uint32_t ops[3] = {id, width, signedness};
    Op(21, ops, 3);
    if (width == 32) {
        if (signedness) {
            i32Id_ = id;
        } else {
            u32Id_ = id;
        }
    }
    return id;
}

uint32_t SpirvWriter::TypeSampler() {
    if (samplerId_ == 0) {
        samplerId_ = Id();
        Op(26, &samplerId_, 1);
    }
    return samplerId_;
}

uint32_t SpirvWriter::TypeBool() {
    if (boolId_ == 0) {
        boolId_ = Id();
        Op(20, &boolId_, 1);
    }
    return boolId_;
}

uint32_t SpirvWriter::TypeVector(uint32_t compType, uint32_t count) {
    for (const VecKey& k : vecMemo_) {
        if (k.comp == compType && k.count == count) return k.id;
    }
    const uint32_t id = Id();
    const uint32_t ops[3] = {id, compType, count};
    Op(23, ops, 3);
    vecMemo_.push_back({compType, count, id});
    return id;
}

uint32_t SpirvWriter::TypeImage(uint32_t sampledType, uint32_t dim,
                                uint32_t depth, uint32_t arrayed,
                                uint32_t ms, uint32_t sampled,
                                uint32_t format) {
    for (const ImgKey& k : imgMemo_) {
        if (k.sampledType == sampledType && k.dim == dim &&
            k.depth == depth && k.arrayed == arrayed && k.ms == ms &&
            k.sampled == sampled && k.format == format) {
            return k.id;
        }
    }
    const uint32_t id = Id();
    const uint32_t ops[8] = {id,     sampledType, dim, depth,
                             arrayed, ms,          sampled, format};
    Op(25, ops, 8);
    imgMemo_.push_back({sampledType, dim,  depth, arrayed,
                        ms,          sampled, format, id});
    return id;
}

uint32_t SpirvWriter::TypeSampledImage(uint32_t imageType) {
    for (const PairKey& k : sampImgMemo_) {
        if (k.a == imageType) return k.id;
    }
    const uint32_t id = Id();
    const uint32_t ops[2] = {id, imageType};
    Op(27, ops, 2);
    sampImgMemo_.push_back({imageType, id});
    return id;
}

uint32_t SpirvWriter::TypePointer(uint32_t storage, uint32_t pointee) {
    for (const PairKey& k : ptrMemo_) {
        if (k.a == storage && k.b == pointee) return k.id;
    }
    const uint32_t id = Id();
    const uint32_t ops[3] = {id, storage, pointee};
    Op(32, ops, 3);
    ptrMemo_.push_back({storage, pointee, id});
    return id;
}

uint32_t SpirvWriter::TypeArray(uint32_t elemType, uint32_t length) {
    for (const PairKey& k : arrMemo_) {
        if (k.a == elemType && k.b == length) return k.id;
    }
    const uint32_t id = Id();
    const uint32_t ops[3] = {id, elemType, length};
    Op(28, ops, 3);
    arrMemo_.push_back({elemType, length, id});
    return id;
}

uint32_t SpirvWriter::TypeStruct(const uint32_t* members, uint32_t count) {
    const uint32_t id = Id();
    std::vector<uint32_t> ops(1 + count);
    ops[0] = id;
    for (uint32_t i = 0; i < count; ++i) ops[1 + i] = members[i];
    Op(30, ops.data(), static_cast<uint32_t>(ops.size()));
    return id;
}

uint32_t SpirvWriter::TypeFunction(uint32_t ret, const uint32_t* params,
                                   uint32_t count) {
    for (const FnKey& k : fnMemo_) {
        if (k.ret == ret && k.params == std::vector<uint32_t>(
                                                 params, params + count)) {
            return k.id;
        }
    }
    const uint32_t id = Id();
    const size_t before = words_.size();
    words_.push_back(0);  // count-word placeholder
    words_.push_back(id);
    words_.push_back(ret);
    words_.insert(words_.end(), params, params + count);
    const uint32_t countW = static_cast<uint32_t>(words_.size() - before);
    words_[before] = (countW << 16) | 33u;
    fnMemo_.push_back({ret, std::vector<uint32_t>(params, params + count),
                       id});
    return id;
}

// Preallocated-result-id variants: the SPIR-V logical layout wants
// a module's layout decorations (Block/ArrayStride/Offset) in the
// annotation section BEFORE every OpType* word, but the decorations
// name ids whose instructions come later - so the ids must be
// reserved first and their type/constant instructions emitted at the
// reserved ids afterwards (the Khronos spirv-val rejects the
// decoration-in-type-section form, and the NVIDIA pipeline compiler
// faults the process on such a module; measured 2026-12-08).
void SpirvWriter::ConstU32At(uint32_t id, uint32_t type, uint32_t value) {
    const uint32_t ops[3] = {type, id, value};
    Op(43, ops, 3);
}

void SpirvWriter::TypeArrayAt(uint32_t id, uint32_t elemType,
                              uint32_t length) {
    const uint32_t ops[3] = {id, elemType, length};
    Op(28, ops, 3);
}

void SpirvWriter::TypeStructAt(uint32_t id, const uint32_t* members,
                               uint32_t count) {
    std::vector<uint32_t> ops(1 + count);
    ops[0] = id;
    for (uint32_t i = 0; i < count; ++i) ops[1 + i] = members[i];
    Op(30, ops.data(), static_cast<uint32_t>(ops.size()));
}

uint32_t SpirvWriter::ConstU32(uint32_t type, uint32_t value) {
    for (const ConstKey& k : constMemo_) {
        if (k.type == type && k.value[0] == value) return k.id;
    }
    const uint32_t id = Id();
    const uint32_t ops[3] = {type, id, value};
    Op(43, ops, 3);
    constMemo_.push_back({type, {value, 0}, id});
    return id;
}

uint32_t SpirvWriter::ConstF32(uint32_t type, float value) {
    uint32_t bits = 0;
    std::memcpy(&bits, &value, 4);
    for (const ConstKey& k : constMemo_) {
        if (k.type == type && k.value[0] == bits) return k.id;
    }
    const uint32_t id = Id();
    const uint32_t ops[3] = {type, id, bits};
    Op(43, ops, 3);
    constMemo_.push_back({type, {bits, 0}, id});
    return id;
}

uint32_t SpirvWriter::EmitOp(uint32_t resultType, uint16_t opcode,
                             const uint32_t* operands, uint32_t count) {
    // count-word + result type + result id + operands.
    const uint32_t id = Id();
    if (DeferWorthy(opcode) && deferredFlush_ != kNoFlushPos) {
        // A result-typed constant defers WHOLE (the operands below
        // would otherwise append mid-function); Take() splices it at
        // the spill point.
        deferredConsts_.push_back(
            (static_cast<uint32_t>(count + 3) << 16) | opcode);
        deferredConsts_.push_back(resultType);
        deferredConsts_.push_back(id);
        deferredConsts_.insert(deferredConsts_.end(), operands,
                               operands + count);
        return id;
    }
    const uint32_t ops[2] = {resultType, id};
    Op(opcode, ops, 2);
    words_.insert(words_.end(), operands, operands + count);
    words_[words_.size() - count - 3] =
        (static_cast<uint32_t>(count + 3) << 16) | opcode;
    return id;
}

void SpirvWriter::EmitOpAt(uint32_t resultType, uint32_t id, uint16_t opcode,
                           const uint32_t* operands, uint32_t count) {
    // count-word + result type + result id + operands.
    const uint32_t ops[2] = {resultType, id};
    Op(opcode, ops, 2);
    words_.insert(words_.end(), operands, operands + count);
    words_[words_.size() - count - 3] =
        (static_cast<uint32_t>(count + 3) << 16) | opcode;
}

// Result-id-only instructions (OpLabel).
uint32_t SpirvWriter::EmitLabel() {
    const uint32_t id = Id();
    const uint32_t ops[1] = {id};
    Op(248, ops, 1);
    return id;
}

// No-result instructions (OpReturn, OpFunctionEnd, OpMemoryModel).
void SpirvWriter::EmitVoidOp(uint16_t opcode, const uint32_t* operands,
                             uint32_t count) {
    Op(opcode, operands, count);
}

std::vector<uint32_t> SpirvWriter::Take() {
    // The SPIR-V header bound: every id in the module must be LESS
    // than the bound (the spec's physical-layout rule), so the bound
    // = the highest issued id + 1.
    words_[3] = bound_ + 1;
    // Decorations can target ids created in the function body. Keep
    // them in the annotation section by splicing after preamble/debug
    // instructions and before the first type/constant instruction.
    if (!annotations_.empty()) {
        size_t insertion = words_.size();
        size_t i = 5;
        while (i < words_.size()) {
            const uint16_t op =
                static_cast<uint16_t>(words_[i] & 0xFFFFu);
            if (op == 71 || op == 72 || op == 43 ||
                (op >= 19 && op <= 33) ||
                (op >= 41 && op <= 44) || !SafeBeforeConstants(op)) {
                insertion = i;
                break;
            }
            i += words_[i] >> 16;
        }
        words_.insert(words_.begin() + static_cast<long>(insertion),
                      annotations_.begin(), annotations_.end());
        annotations_.clear();
    }
    // Splice the deferred constants into the types/constants
    // section: BEFORE the module's first instruction that does not
    // belong to the preamble sections (the scan, not the emit-time
    // cursor - many emission helpers write words_ directly, so the
    // spill point is found from the finished stream). A module with
    // no such instruction keeps them at the end (still valid - the
    // section runs to the end of the module).
    if (!deferredConsts_.empty()) {
        size_t spill = words_.size();
        size_t i = 5;
        while (i < words_.size()) {
            const uint16_t op =
                static_cast<uint16_t>(words_[i] & 0xFFFFu);
            if (!SafeBeforeConstants(op)) {
                spill = i;
                break;
            }
            i += words_[i] >> 16;
        }
        words_.insert(words_.begin() + static_cast<long>(spill),
                      deferredConsts_.begin(), deferredConsts_.end());
        deferredConsts_.clear();
    }
    return std::move(words_);
}

void SpirvWriter::PushString(const char* s) {
    const size_t len = std::strlen(s);
    uint32_t word = 0;
    for (size_t i = 0; i <= len; ++i) {
        const uint32_t c = i < len ? static_cast<unsigned char>(s[i]) : 0;
        word |= c << (8 * (i % 4));
        if ((i + 1) % 4 == 0) {
            words_.push_back(word);
            word = 0;
        }
    }
    if ((len + 1) % 4 != 0) {
        words_.push_back(word);
    }
}


void SpirvWriter::EmitVoidOpAt(uint32_t id, uint16_t opcode,
                               const uint32_t* operands, uint32_t count) {
    // count-word + result id + operands.
    const uint32_t ops[1] = {id};
    Op(opcode, ops, 1);
    words_.insert(words_.end(), operands, operands + count);
    words_[words_.size() - count - 2] =
        (static_cast<uint32_t>(count + 2) << 16) | opcode;
}

void SpirvWriter::OpVariableAt(uint32_t id, uint32_t ptrType,
                               uint32_t storage) {
    words_.push_back((4u << 16) | 59u);
    words_.push_back(ptrType);
    words_.push_back(id);
    words_.push_back(storage);
}

void SpirvWriter::OpStore(uint32_t ptr, uint32_t value) {
    const uint32_t ops[2] = {ptr, value};
    EmitVoidOp(62, ops, 2);
}

}  // namespace fl::shaders
