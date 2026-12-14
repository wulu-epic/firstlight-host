// G4: the SPIR-V word-stream writer (spirv_writer). Structural
// synthetic tests: the module header fields, the (wordcount<<16)|opcode
// packing, the id-bound backpatch, and the shapes of the preamble and
// type/constant emissions. SPIR-V numbers are pinned against the
// SPIRV-Headers spirv.py and GLSL.std.450.h grammars (fetched 2026-12),
// not from memory.

#include "shaders/spirv_writer.h"

#include "test_harness.h"

using fl::shaders::SpirvWriter;

TEST(spirv_writer_late_arithmetic_decorations_stay_in_annotation_section) {
    SpirvWriter w;
    const uint32_t entry = w.Id();
    w.OpCapability(1);
    w.OpMemoryModel(0, 1);
    w.OpEntryPoint(4, entry, "main");
    w.OpExecutionMode(entry, 7);
    const uint32_t f32 = w.TypeFloat(32);
    const uint32_t voidT = w.TypeVoid();
    const uint32_t fnT = w.TypeFunction(voidT, nullptr, 0);
    const uint32_t a = w.ConstF32(f32, 1.0f);
    const uint32_t b = w.ConstF32(f32, 2.0f);
    const uint32_t fnOps[2] = {0u, fnT};
    w.EmitOpAt(voidT, entry, 54, fnOps, 2);
    w.EmitLabel();
    const uint32_t mulOps[2] = {a, b};
    const uint32_t mul = w.EmitOp(f32, 133, mulOps, 2);
    const uint32_t addOps[2] = {mul, a};
    const uint32_t add = w.EmitOp(f32, 129, addOps, 2);
    w.OpDecorate(mul, 42);  // NoContraction
    w.OpDecorate(add, 42);
    w.EmitVoidOp(253, nullptr, 0);
    w.EmitVoidOp(56, nullptr, 0);

    const std::vector<uint32_t> m = w.Take();
    size_t firstType = m.size(), firstFunction = m.size();
    size_t mulOp = m.size(), addOp = m.size();
    size_t mulDecoration = m.size(), addDecoration = m.size();
    for (size_t i = 5; i < m.size(); i += m[i] >> 16) {
        const uint16_t op = static_cast<uint16_t>(m[i] & 0xFFFFu);
        if (op >= 19 && op <= 33 && firstType == m.size()) firstType = i;
        if (op == 54 && firstFunction == m.size()) firstFunction = i;
        if (op == 133 && m[i + 2] == mul) mulOp = i;
        if (op == 129 && m[i + 2] == add) addOp = i;
        if (op == 71 && m[i + 1] == mul && m[i + 2] == 42)
            mulDecoration = i;
        if (op == 71 && m[i + 1] == add && m[i + 2] == 42)
            addDecoration = i;
    }
    CHECK(mulDecoration < firstType);
    CHECK(addDecoration < firstType);
    CHECK(firstType < firstFunction);
    CHECK(firstType < mulOp);
    CHECK(firstType < addOp);
    CHECK(firstFunction < mulOp);
    CHECK(firstFunction < addOp);
    CHECK(mulDecoration != m.size());
    CHECK(addDecoration != m.size());
}

TEST(spirv_writer_header_and_packing) {
    SpirvWriter w;
    w.OpCapability(1);  // Shader
    std::vector<uint32_t> m = w.Take();
    // Header: magic, version, generator, bound, schema.
    CHECK_EQ(m[0], 0x07230203u);
    // The version dword is (major<<16)|(minor<<8)|patch: SPIR-V 1.0 =
    // 0x00010000. The Khronos spirv-val rejects 0x00000100 ("0.1.0")
    // as an invalid header, and the NVIDIA pipeline compiler FAULTS
    // the process on it (measured, 2026-12-08).
    CHECK_EQ(m[1], 0x00010000u);
    CHECK_EQ(m[3], 1u);  // bound = the last id + 1 (still >= 1, no ids)
    CHECK_EQ(m[4], 0u);  // schema
    // The capability word: (wordcount 2 << 16) | OpCapability(17).
    CHECK_EQ(m[5], (2u << 16) | 17u);
    CHECK_EQ(m[6], 1u);
    CHECK_EQ(m.size(), 7u);
}

TEST(spirv_writer_consts_hoist_out_of_function_bodies) {
    // The constant-deferral law: an OpConstant requested at ANY point
    // (including after the body instructions start streaming) must
    // land in the types/constants section, never inside a function
    // (the Khronos spirv-val: "Constant cannot appear in a function
    // declaration"; measured 2026-12-08 via the canary's exp
    // zero-fill constants).
    SpirvWriter w;
    const uint32_t f = w.TypeFloat(32);
    // A non-section instruction (OpReturn 253) = the spill boundary.
    w.EmitVoidOp(253, nullptr, 0);
    // A constant and a type pointer requested "in the body region".
    const uint32_t c1 = w.ConstF32(f, 0.5f);
    const uint32_t ptrPc = w.TypePointer(9u, f);  // PushConstant 9
    const uint32_t c2 = w.ConstU32(f, 7u);
    CHECK(c1 != c2);
    const std::vector<uint32_t> m = w.Take();
    size_t retIdx = m.size(), c1Idx = m.size(), c2Idx = m.size();
    size_t pIdx = m.size();
    size_t i = 5;
    while (i < m.size()) {
        const uint16_t op = static_cast<uint16_t>(m[i] & 0xFFFFu);
        if (op == 253 && retIdx == m.size()) retIdx = i;
        if (op == 43 && i + 3 < m.size()) {
            // Word order: {wc|43, resultType, resultId, literal}.
            if (m[i + 3] == 0x3F000000u) c1Idx = i;  // 0.5f bits
            if (m[i + 3] == 7u) c2Idx = i;
        }
        if (op == 32 && i + 3 < m.size() &&
            m[i + 2] == 9u && m[i + 3] == f) {
            pIdx = i;
        }
        i += m[i] >> 16;
    }
    CHECK(retIdx != m.size());
    CHECK(c1Idx != m.size());
    CHECK(c2Idx != m.size());
    CHECK(pIdx != m.size());
    CHECK_EQ(m[c1Idx + 1], f);    // the named result type
    CHECK_EQ(m[c1Idx + 3], 0x3F000000u);  // 0.5f bits
    CHECK_EQ(m[c2Idx + 3], 7u);
    CHECK(pIdx < retIdx);         // the deferred pointer hoists too
    CHECK(c1Idx < retIdx);        // hoisted BEFORE the body word
    CHECK(c2Idx < retIdx);
}

TEST(spirv_writer_ids_monotonic_and_bound) {
    SpirvWriter w;
    const uint32_t a = w.Id();
    const uint32_t b = w.Id();
    const uint32_t c = w.Id();
    CHECK_EQ(a, 1u);
    CHECK_EQ(b, 2u);
    CHECK_EQ(c, 3u);
    w.OpCapability(1);
    std::vector<uint32_t> m = w.Take();
    CHECK_EQ(m[3], 4u);  // bound = the highest id + 1 (ids < bound)
}

TEST(spirv_writer_entry_point_and_name_words) {
    SpirvWriter w;
    // OpEntryPoint(model=4 fragment, fn=7, "main") packs the name as
    // null-terminated literal words then the interface list.
    w.OpEntryPoint(4, 7, "main");
    w.OpName(7, "main");
    std::vector<uint32_t> m = w.Take();
    // Word 5 = (6 << 16) | OpEntryPoint(15): ep model fn 'main' NUL
    // then the zero interface-count word ("main" = 5 bytes with NUL
    // = two string words).
    CHECK_EQ(m[5], (6u << 16) | 15u);
    CHECK_EQ(m[6], 4u);
    CHECK_EQ(m[7], 7u);
    // "main" = one word ('m' | 'a'<<8 | 'i'<<16 | 'n'<<24), then the
    // NUL pad word, then the zero interface-count word.
    CHECK_EQ(m[8], ('m' | ('a' << 8) | ('i' << 16) | ('n' << 24)));
    CHECK_EQ(m[9], 0u);
    CHECK_EQ(m[10], 0u);
    // OpName: (4 << 16) | OpName(5), target, 'main', NUL pad.
    CHECK_EQ(m[11], (4u << 16) | 5u);
    CHECK_EQ(m[12], 7u);
    CHECK_EQ(m[13], ('m' | ('a' << 8) | ('i' << 16) | ('n' << 24)));
    CHECK_EQ(m[14], 0u);
    CHECK_EQ(m.size(), 15u);
}

TEST(spirv_writer_memoized_types_and_constants) {
    SpirvWriter w;
    const uint32_t voidT = w.TypeVoid();
    const uint32_t f32 = w.TypeFloat(32);
    const uint32_t f32b = w.TypeFloat(32);
    CHECK_EQ(f32, f32b);  // memoized
    const uint32_t i32s = w.TypeInt(32, 1);
    const uint32_t i32u = w.TypeInt(32, 0);
    CHECK(!((i32s) == (i32u)));
    const uint32_t v4 = w.TypeVector(f32, 4);
    const uint32_t v4b = w.TypeVector(f32, 4);
    CHECK_EQ(v4, v4b);
    const uint32_t c1 = w.ConstU32(i32u, 42);
    const uint32_t c1b = w.ConstU32(i32u, 42);
    CHECK_EQ(c1, c1b);
    const uint32_t c2 = w.ConstU32(i32u, 43);
    CHECK(!((c1) == (c2)));
    const uint32_t cf = w.ConstF32(f32, 1.0f);
    CHECK(!((cf) == (c1)));
    // Ids grow monotonically with emission order.
    CHECK((f32) > (voidT));
    CHECK((cf) > (c1));
}

TEST(spirv_writer_minimal_module_shape) {
    // A complete minimal module: entry id, capability, types, memory
    // model, entry point, an empty main function. Structural
    // parse-back: every op's word count must cover itself exactly.
    SpirvWriter w;
    const uint32_t entry = w.Id();                           // 1
    w.OpCapability(1);                                       // Shader
    const uint32_t voidT = w.TypeVoid();                     // 2
    const uint32_t fnT = w.TypeFunction(voidT, nullptr, 0);  // 3
    w.OpMemoryModel(0, 1);                                   // Logical GLSL450
    w.OpEntryPoint(0, entry, "main");
    const uint32_t fnOps[2] = {0u, fnT};
    const uint32_t fn = w.EmitOp(voidT, 54, fnOps, 2);  // OpFunction 4
    w.EmitLabel();                                           // OpLabel 5
    w.EmitVoidOp(253, nullptr, 0);                           // OpReturn
    w.EmitVoidOp(56, nullptr, 0);                            // OpFunctionEnd
    std::vector<uint32_t> m = w.Take();
    CHECK_EQ(m[0], 0x07230203u);
    CHECK_EQ(m[3], 6u);   // bound = the last id + 1 (ids < bound)
    CHECK_EQ(m[4], 0u);   // schema
    CHECK_EQ(fn, 4u);
    // Walk the op stream: each op's word count must cover itself.
    size_t i = 5;
    while (i < m.size()) {
        const uint32_t wc = m[i] >> 16;
        const uint32_t op = m[i] & 0xFFFFu;
        CHECK((wc) >= (1u));
        CHECK((op) < (65536u));
        i += wc;
    }
    CHECK_EQ(i, m.size());  // no trailing junk
    // Layout: capability, TypeVoid, TypeFunction, memory model,
    // entry point, OpFunction, OpLabel, OpReturn, OpFunctionEnd.
    CHECK_EQ(m[5], (2u << 16) | 17u);   // OpCapability Shader
    CHECK_EQ(m[7], (2u << 16) | 19u);   // OpTypeVoid -> id 2
    CHECK_EQ(m[9], (3u << 16) | 33u);   // OpTypeFunction -> id 3
    CHECK_EQ(m[11], voidT);
    CHECK_EQ(m[12], (3u << 16) | 14u);  // OpMemoryModel
    CHECK_EQ(m[15], (6u << 16) | 15u);  // OpEntryPoint 'main'
    CHECK_EQ(m[16], 0u);                // Vertex
    CHECK_EQ(m[17], 1u);                // entry
    CHECK_EQ(m[21], (5u << 16) | 54u);  // OpFunction
    CHECK_EQ(m[22], voidT);
    CHECK_EQ(m[23], 4u);                // fn id
    CHECK_EQ(m[24], 0u);                // function control
    CHECK_EQ(m[25], fnT);
    CHECK_EQ(m[26], (2u << 16) | 248u);  // OpLabel
    CHECK_EQ(m[27], 5u);
    CHECK_EQ(m[28], (1u << 16) | 253u);  // OpReturn
    CHECK_EQ(m[29], (1u << 16) | 56u);   // OpFunctionEnd
    CHECK_EQ(m.size(), 30u);
}

TEST(spirv_writer_ext_inst_import_and_extinst) {
    SpirvWriter w;
    const uint32_t glsl = w.ExtInstImport("GLSL.std.450");
    // OpExtInstImport: count-word, result id, then the string padded
    // to words (12 chars + NUL = 13 bytes = 4 words) -> 6 words.
    std::vector<uint32_t> m = w.Take();
    CHECK_EQ(m[5], (6u << 16) | 11u);
    CHECK_EQ(m[6], glsl);
    const char* name = "GLSL.std.450";
    uint32_t packed[4] = {0, 0, 0, 0};
    for (int i = 0; i < 13; ++i) {
        packed[i / 4] |= static_cast<uint32_t>(
            static_cast<unsigned char>(i < 12 ? name[i] : 0))
            << (8 * (i % 4));
    }
    CHECK_EQ(m[7], packed[0]);
    CHECK_EQ(m[8], packed[1]);
    CHECK_EQ(m[9], packed[2]);
    CHECK_EQ(m[10], packed[3]);
    CHECK_EQ(m.size(), 11u);
}
