// G4: the shared SPIR-V emission context for the straight-line GCN
// stage translators. Holds the writer, the memoized types, the
// preallocated global-variable handles, and the register/value
// machinery both stages share. SPIR-V numbers are pinned against the
// SPIRV-Headers spirv.py + GLSL.std.450.h grammars (L152).
#pragma once

#include <cstdint>
#include <vector>

#include "shaders/gcn_inst.h"
#include "shaders/spirv_writer.h"

namespace fl::shaders {

// SPIR-V core opcodes (SPIRV-Headers spirv.py, fetched 2026-12).
constexpr uint16_t kOpUndef = 1;
constexpr uint16_t kOpConstantTrue = 41;
constexpr uint16_t kOpConstantFalse = 42;
constexpr uint16_t kOpLoad = 61;
constexpr uint16_t kOpCompositeConstruct = 80;
// OpAccessChain = 65, NOT 82 (82 = OpCompositeInsert - the mispin
// produced CompositeInsert-shaped block accesses that the Khronos
// spirv-val rejects; verified against spirv.core.grammar.json,
// 2026-12-08). Every other pinned op in this table survives the
// grammar audit.
constexpr uint16_t kOpAccessChain = 65;
constexpr uint16_t kOpTypeArray = 28;
constexpr uint16_t kOpTypeStruct = 30;
constexpr uint16_t kOpCompositeExtract = 81;
constexpr uint16_t kOpBitcast = 124;
constexpr uint16_t kOpConvertFToU = 109;
constexpr uint16_t kOpConvertFToS = 110;
constexpr uint16_t kOpIsNan = 156;
constexpr uint16_t kOpFNegate = 127;
constexpr uint16_t kOpFMul = 133;
constexpr uint16_t kOpFDiv = 136;
constexpr uint16_t kOpFAdd = 129;  // OpFAdd (grammar-pinned)
constexpr uint16_t kOpIAdd = 128;
constexpr uint16_t kOpIMul = 132;
constexpr uint16_t kOpISub = 130;
constexpr uint16_t kOpShiftRightLogical = 194;
constexpr uint16_t kOpBitFieldUExtract = 203;
constexpr uint16_t kOpShiftLeftLogical = 196;
constexpr uint16_t kOpFSub = 131;
constexpr uint16_t kOpSampledImage = 86;
constexpr uint16_t kOpImageSampleImplicitLod = 87;
constexpr uint16_t kOpImageSampleExplicitLod = 88;
constexpr uint16_t kOpImageGather = 96;
constexpr uint16_t kOpImageFetch = 95;
constexpr uint16_t kOpSelect = 169;
// The compare opcodes are contiguous in the core grammar (spirv.core
// .grammar.json, fetched 2026-12): 170 IEqual, 171 INotEqual, then
// U/S pairs 172-179, then the FOrd/FUnord families 180-191.
constexpr uint16_t kOpIEqual = 170;
constexpr uint16_t kOpINotEqual = 171;
constexpr uint16_t kOpUGreaterThan = 172;
constexpr uint16_t kOpSGreaterThan = 173;
constexpr uint16_t kOpUGreaterThanEqual = 174;
constexpr uint16_t kOpSGreaterThanEqual = 175;
constexpr uint16_t kOpULessThan = 176;
constexpr uint16_t kOpSLessThan = 177;
constexpr uint16_t kOpULessThanEqual = 178;
constexpr uint16_t kOpSLessThanEqual = 179;
constexpr uint16_t kOpLogicalOr = 166;
constexpr uint16_t kOpLogicalAnd = 167;
constexpr uint16_t kOpLogicalNot = 168;
constexpr uint16_t kOpFOrdEqual = 180;
constexpr uint16_t kOpFUnordEqual = 181;
constexpr uint16_t kOpFOrdNotEqual = 182;
constexpr uint16_t kOpFUnordNotEqual = 183;
constexpr uint16_t kOpFOrdLessThan = 184;
constexpr uint16_t kOpFUnordLessThan = 185;
constexpr uint16_t kOpFOrdGreaterThan = 186;
constexpr uint16_t kOpFUnordGreaterThan = 187;
constexpr uint16_t kOpFOrdLessThanEqual = 188;
constexpr uint16_t kOpFUnordLessThanEqual = 189;
constexpr uint16_t kOpFOrdGreaterThanEqual = 190;
constexpr uint16_t kOpFUnordGreaterThanEqual = 191;
constexpr uint16_t kOpBitwiseOr = 197;
constexpr uint16_t kOpBitwiseAnd = 199;
constexpr uint16_t kOpBitwiseXor = 198;
constexpr uint16_t kOpNot = 200;
constexpr uint16_t kOpConvertSToF = 111;
// Structured control flow (grammar numbers).
constexpr uint16_t kOpLoopMerge = 246;
constexpr uint16_t kOpSelectionMerge = 247;
constexpr uint16_t kOpBranch = 249;
constexpr uint16_t kOpBranchConditional = 250;
constexpr uint16_t kOpVariable = 59;
constexpr uint16_t kOpFunction = 54;
constexpr uint16_t kOpLabel = 248;
constexpr uint16_t kOpKill = 252;
constexpr uint16_t kOpReturn = 253;
constexpr uint16_t kOpFunctionEnd = 56;
// GLSL.std.450 extended instructions (GLSL.std.450.h).
constexpr uint32_t kGlslRoundEven = 2;
constexpr uint32_t kGlslFAbs = 4;
constexpr uint32_t kGlslFloor = 8;
constexpr uint32_t kGlslFract = 10;
constexpr uint32_t kGlslSin = 13;
constexpr uint32_t kGlslCos = 14;
constexpr uint32_t kGlslExp2 = 29;
constexpr uint32_t kGlslLog2 = 30;
constexpr uint32_t kGlslFma = 50;
constexpr uint32_t kGlslPackHalf2x16 = 58;
constexpr uint32_t kGlslPackUnorm2x16 = 57;
constexpr uint32_t kGlslUnpackUnorm2x16 = 61;
constexpr uint32_t kGlslUnpackHalf2x16 = 62;
constexpr uint32_t kGlslSqrt = 31;
constexpr uint32_t kGlslInverseSqrt = 32;
constexpr uint32_t kGlslFMin = 37;
constexpr uint32_t kGlslFMax = 40;
constexpr uint32_t kGlslFClamp = 43;
constexpr uint32_t kGlslNClamp = 81;
// Storage classes / decorations / models / modes.
constexpr uint32_t kStorageInput = 1;
constexpr uint32_t kStorageOutput = 3;
constexpr uint32_t kStoragePushConstant = 9;  // 6 = Private (wrong)
constexpr uint32_t kStorageUniformConstant = 0;
constexpr uint32_t kStorageFunction = 7;
constexpr uint32_t kDecBuiltIn = 11;
constexpr uint32_t kDecFlat = 14;
constexpr uint32_t kDecLocation = 30;
constexpr uint32_t kDecDescriptorSet = 34;
constexpr uint32_t kDecBinding = 33;
constexpr uint32_t kDecNoContraction = 42;
// GFX7 VOP3 source ABS, CLAMP, OMOD, and source NEG modifiers are
// not represented by GcnInst; V_MAD applies the source modifiers
// (G12-153) and rejects the OMOD half, the other families reject the
// whole set.
constexpr uint64_t kVop3ModifierMask = (7ull << 8) | (1ull << 11) |
                                       (3ull << 59) | (7ull << 61);
inline bool Vop3HasModifiers(const GcnInst& inst) {
    return (inst.hex & kVop3ModifierMask) != 0;
}
constexpr uint32_t kModelVertex = 0;
constexpr uint32_t kModelFragment = 4;
constexpr uint32_t kModeOriginUpperLeft = 7;
constexpr uint32_t kBuiltInPosition = 0;
constexpr uint32_t kBuiltInFragCoord = 15;
constexpr uint32_t kBuiltInVertexIndex = 42;

// The shared translator state. Usage: allocate the globals with the
// Reg* calls, then BeginPrelude() -> EmitGlobals() -> BeginFunction()
// -> the per-instruction emission -> Finish().
struct GcnSpirvCtx {
    SpirvWriter w;
    // The execution model the entry point declares.
    uint32_t model = kModelFragment;
    bool hasTexBuf = false;
    bool hasScalarBuf = false;
    bool hasUintImage = false;
    bool hasVolumeImage = false;
    // Preallocated ids.
    uint32_t entry = 0;
    uint32_t fnType = 0;           // the void() function type
                                   // (declared IN the type section,
                                   // never after the globals)
    uint32_t glsl = 0;
    uint32_t tF32 = 0, tU32 = 0, tI32 = 0, tBool = 0, tV2 = 0, tV4 = 0, tUVec2 = 0;
    uint32_t tImage2D = 0, tImage2DUint = 0, tSamplerT = 0, tSampImg = 0, tBufImage = 0;
    uint32_t tV3 = 0, tImage3D = 0, tSampImg3D = 0;
    bool zeroDepthEqual = false;
    uint32_t psColorExportTarget = 0;
    bool psUnorm16Export = false;
    uint32_t psPositionDepth = 0;
    uint32_t psStencilReplaceByte = UINT32_MAX;
    uint32_t psDepthCompareWidth = 0;
    bool dx10Clamp = false;
    uint32_t psDepthCompareHeight = 0;
    bool psDepthCompareGreaterEqual = false;
    uint32_t psTypedBuffer = 0;
    uint32_t psTypedSgpr = UINT32_MAX;
    uint32_t psTypedRecords = 0;
    uint32_t psRawBuffer = 0;
    uint32_t psRawStride = 0;
    uint32_t psRawRecords = 0;
    uint32_t psRawSgprMask = 0;
    bool psRawLinearOffsets = false;
    uint32_t tScalarBuf = 0, tUVec4 = 0;
    uint32_t ptrF32Fn = 0, ptrBoolFn = 0;
    uint32_t undefF32 = 0;
    // Registered globals (id + their interface metadata). The kind
    // tag is separate from the location/set/binding parameters.
    struct Global {
        uint32_t id;
        uint32_t kind;
        uint32_t a;  // location / set / unused
        uint32_t b;  // binding / unused
    };
    enum Kind : uint32_t {
        kOutV4 = 0,
        kPosV4,  // the vertex Position output: BuiltIn only, no Location
        kInV4,
        kFragCoord,
        kImage,
        kUintImage,
        kVolumeImage,
        kSampler,
        kTexBuf,
        kScalarBuf,
        kVcc,
        kVertIdx,
        kUserData,
        kOutU32,
    };
    std::vector<Global> globals;
    uint32_t vVars[256] = {};
    uint32_t vRegCount = 32;   // the allocated file (floor 32, cap 256)
    uint32_t vRegRequired = 0;  // the raw stream requirement (no floor)
    uint32_t sLoaded[104] = {};  // SPIR-V uint values from scalar loads
    uint32_t sPredicates[104] = {};  // per-lane view of scalar compare masks
    uint32_t sConst[104] = {};   // tracked scalar constants (raw bits)
    uint32_t sConstSet[104] = {};  // 0 = unknown, 1 = sConst[code] valid
    // The flow mode (G12-153): a stream carrying branches cannot keep
    // scalars as SSA values (an SSA id defined in one SPIR-V block is
    // not reachable from another), so every scalar register becomes a
    // function-storage u32 variable and the condition registers
    // (vcc/exec as raw 64-bit masks, scc as a bool) become variables
    // too. The user-data s0..s7 are initialized from the push-constant
    // block at function entry.
    bool hasFlow = false;
    uint32_t sVars[104] = {};    // the u32 scalar-register variables
    uint32_t vccLoVar = 0, vccHiVar = 0;    // the vcc pair (raw u32)
    uint32_t execLoVar = 0, execHiVar = 0;  // the exec pair (raw u32)
    uint32_t sccVar = 0;         // the scc condition (bool)
    uint32_t ptrU32Fn = 0;       // the Function-storage u32 pointer type
    uint32_t vccVar = 0;
    uint32_t userDataVar = 0;      // the push-constant struct variable
    uint32_t userDataStageBase = 0;  // 0 = PS half, 8 = VS half
    uint32_t ptrUserData = 0;      // the struct's pointer type
    uint32_t posVarId = 0;         // the Position output: its BuiltIn
                                   // decoration lives in the prelude's
                                   // annotation pass (before the types)

    // --- allocation phase ---
    uint32_t RegOutV4(uint32_t location, bool flat = false);
    uint32_t RegOutU32(uint32_t location);
    uint32_t RegPosV4();  // the gl_Position output (BuiltIn-only)
    uint32_t RegInV4(uint32_t location, bool flat = false);
    uint32_t RegFragCoord();
    uint32_t RegImage(uint32_t set, uint32_t binding, bool volume = false);
    uint32_t RegUintImage(uint32_t set, uint32_t binding);
    uint32_t RegSampler(uint32_t set, uint32_t binding);
    uint32_t RegTexBuf(uint32_t set, uint32_t binding);
    uint32_t RegScalarBuf(uint32_t set, uint32_t binding);
    // The SMRD S_BUFFER family (op 8..15, immediate): R32_UINT texel
    // fetches at the instruction's dword offset; the results land in
    // the sLoaded cache (the PS's and VS's scalar law - G12-348 moves
    // it here for the display writer's vertex shader).
    void EmitScalarBufferLoad(const GcnInst& inst, uint32_t buffer,
                              uint32_t baseOffset);
    uint32_t RegVcc();
    uint32_t RegVertexIndex();
    // The user-data push-constant block: one float[16] array in a
    // struct (Vulkan requires a struct root for PushConstant). The
    // PS maps its s0..s7 onto slots 0..7, the VS onto 8..15 (the
    // stage halves), per the E-G5.2 binding law.
    uint32_t RegUserData(uint32_t stageBase);

    // --- emission phases ---
    void BeginPrelude();  // capability/ext import/types/memory model/
                          // entry point/execution mode
    void EmitGlobals();   // names + decorations + variables
    bool ConfigureVectorRegisters(const GcnInst* insts, uint32_t count);
    // Fail closed when a caller-pinned VGPR allocation (rsrc1's VGPRS
    // field, (N+1)*4 on Sea Islands; 0 = unpinned) cannot hold the
    // stream's requirement, or itself exceeds the architectural 256.
    bool PinVectorRegisters(uint32_t vgprCount);
    void BeginFunction();
    void Finish(std::vector<uint32_t>* out);

    // --- value machinery ---
    uint32_t VLoad(uint32_t idx);
    void VStore(uint32_t idx, uint32_t val);
    uint32_t UndefF32();
    uint32_t Load(uint32_t var, uint32_t type);
    uint32_t SrcF32(const GcnInst& inst, uint32_t k, bool* ok);
    // An SGPR read through the user-data push constants: s0..s7 =
    // the stage's user-data slots (the SPIR-V block), anything else
    // (system/undefined SGPRs, e.g. the s44 junk read) = OpUndef.
    // EXCEPTION (E130): a scalar the program itself defined - the
    // movie PS's s_mov_b32 s0, 0.004789 threshold - reads back the
    // constant, not the ud slot (the MOVIE moves OVERWRITE the ud-
    // aliased s0 with a plain literal the ud never held).
    uint32_t SgprF32(uint32_t code);
    // The scalar-stream note (E130): tracks s_mov_b32 constant moves
    // in sConst[] (bits), invalidates on everything else. No SPIR-V
    // emitted - straight-line scalars only feed later reads.
    void EmitScalarOp(const GcnInst& inst);
    uint32_t SrcU32(const GcnInst& inst, uint32_t k, bool* ok);
    // The flow-mode scalar register access (G12-153). The register
    // codes follow the SGPR numbering: 0..103 = the SGPR file,
    // 106/107 = the vcc lo/hi, 108/109 = the exec lo/hi, 125 = scc.
    // The u32 loads/stores model the raw 64-bit masks as two halves.
    uint32_t SLoad(uint32_t code);       // the low half (or the scc bool -> u32)
    void SStore(uint32_t code, uint32_t v);
    uint32_t SLoadHi(uint32_t code);     // the high half
    void SStoreHi(uint32_t code, uint32_t v);
    uint32_t SLoadBool(uint32_t code);   // the register != 0, as a bool
    // The condition value a vcc-style register feeds a branch: the
    // low half != 0 (the per-fragment mask is 0 or all-ones, so the
    // low half carries the whole test).
    uint32_t CondBool(uint32_t code);
    // The VOPC compare family (the shadPS4/GCN3 numbering: the F32
    // compares 0-31, the I32 128-159, the U32 192-223, with the CMPX
    // variants in the +16 half of each family; the VOP3 window
    // reuses the codes below 256 with the dst = the SDST code).
    // Writes the raw mask halves to vcc (or the SDST scalar pair)
    // and, for the CMPX variants, to exec as well.
    bool EmitVopcCompare(const GcnInst& inst, uint32_t op);
    // The flow-mode scalar stream: the SOP1/SOP2/SOPC emission with
    // the live register variables (SLoad/SStore). Returns false for
    // anything outside the supported subset.
    bool EmitFlowScalar(const GcnInst& inst);
    bool EmitRawBufferLoad(const GcnInst& inst);
    // The 64-bit scalar source under flow: the (lo, hi) id pair for a
    // b64 operand - a register pair, vcc/exec, or an inline constant
    // replicated (0 / +n) or sign-extended (-n) to both halves.
    bool ScalarPair(const GcnInst& inst, uint32_t k, uint32_t* lo,
                    uint32_t* hi);
    uint32_t ExtInst1(uint32_t type, uint32_t instr, uint32_t a);
    uint32_t ExtInst2(uint32_t type, uint32_t instr, uint32_t a, uint32_t b);
    uint32_t ExtInst3(uint32_t type, uint32_t instr, uint32_t a, uint32_t b,
                      uint32_t c);
    // GFX7 V_MAC_F32 and V_MAD_F32 round the multiply before the add.
    // NoContraction on both arithmetic results prevents SPIR-V contraction
    // and reassociation from changing those two operations.
    uint32_t EmitSeparateMulAddF32(uint32_t a, uint32_t b, uint32_t addend);
    bool EmitCubeCoordinate(const GcnInst& inst);
    uint32_t EmitCubeFaceUv(uint32_t u, uint32_t v, uint32_t face, bool singleTexel);
    // The shared value-op emission (VOP1/VOP2/VOPC after any VOP3
    // canonicalization the stage applies). Returns false when the
    // (encoding, opcode) is outside the supported subset.
    bool EmitValueOp(const GcnInst& inst, uint32_t enc, uint32_t op);
};

// The verified GFX7 v_cvt_pkrtz_f16_f32 lowering (G12-86..88, the
// G12-83 packed-export path): a per-f32-lane integer bit program (no
// Float16 capability, no float-controls). Lives in gcn_spirv_cvt.cpp;
// shared by the PS and VS value machinery. Returns the packed dst as
// raw bits (an f32 bitcast), src0 in the low 16 bits, src1 in the
// high 16 (G12-83). RESIDUAL UNKNOWN: the NaN result encoding is the
// RDNA2-measured best-available rule - GFX7's exact NaN payload
// behavior was never measured on Sea Islands hardware.
uint32_t EmitCvtPkrtzF16F32(GcnSpirvCtx& c, uint32_t src0, uint32_t src1);

}  // namespace fl::shaders
