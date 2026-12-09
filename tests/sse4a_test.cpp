// SSE4a emulation core (Gate C, G7-54): the guest's EXTRQ/INSERTQ are
// AMD-SSE4a-only and #UD on the Intel host CPU; the crash filter
// emulates them. These tests pin the decode shapes and the bit-field
// semantics (AMD manual AMD24592; len==0 means 64; the upper
// destination quadword clears - the Zen-observed shape).

#include <windows.h>

#include "sse4a.h"

#include <cstdint>
#include <cstring>

#include "test_harness.h"

namespace {

fl::bootdiag::Sse4aOp Dec(uint32_t b0, uint32_t b1, uint32_t b2,
                          uint32_t b3, uint32_t b4 = 0, uint32_t b5 = 0) {
  const uint8_t code[6] = {static_cast<uint8_t>(b0),
                           static_cast<uint8_t>(b1),
                           static_cast<uint8_t>(b2),
                           static_cast<uint8_t>(b3),
                           static_cast<uint8_t>(b4),
                           static_cast<uint8_t>(b5)};
  fl::bootdiag::Sse4aOp op;
  uint32_t len = 0;
  if (!fl::bootdiag::DecodeSse4a(code, &op, &len)) {
    return fl::bootdiag::Sse4aOp{};
  }
  (void)len;  // instruction length; the imm-form checks below use op.len
  return op;
}

M128A XmmOf(uint64_t low) {
  M128A v{};
  v.Low = low;
  return v;
}

}  // namespace

TEST(sse4a_extrq_imm_form_decodes_len_then_idx) {
  // 66 0F 78 C2 08 04: EXTRQ xmm2, len=8, idx=4 (immediates: len first).
  const auto op = Dec(0x66, 0x0F, 0x78, 0xC2, 0x08, 0x04);
  CHECK(op.kind == fl::bootdiag::Sse4aKind::kExtrqImm);
  CHECK(op.dst == 2);
  CHECK(op.len == 8);
  CHECK(op.idx == 4);
}

TEST(sse4a_extrq_imm_rejects_nonzero_reg_field_and_mod0) {
  // reg field != 0 is not the /0 form.
  CHECK(Dec(0x66, 0x0F, 0x78, 0xE2, 0x08, 0x04).kind ==
        fl::bootdiag::Sse4aKind::kNone);
  // mod=00 (memory operand) is undefined.
  CHECK(Dec(0x66, 0x0F, 0x78, 0x02, 0x08, 0x04).kind ==
        fl::bootdiag::Sse4aKind::kNone);
}

TEST(sse4a_extrq_reg_form_decodes) {
  // 66 0F 79 E7: EXTRQ xmm4, xmm7 (the Gate C crash instruction).
  const auto op = Dec(0x66, 0x0F, 0x79, 0xE7);
  CHECK(op.kind == fl::bootdiag::Sse4aKind::kExtrqReg);
  CHECK(op.dst == 4);
  CHECK(op.src == 7);
}

TEST(sse4a_insertq_forms_decode) {
  // F2 0F 78 F7 0A 02: INSERTQ xmm6, xmm7, len=10, idx=2.
  const auto imm = Dec(0xF2, 0x0F, 0x78, 0xF7, 0x0A, 0x02);
  CHECK(imm.kind == fl::bootdiag::Sse4aKind::kInsertqImm);
  CHECK(imm.dst == 6);
  CHECK(imm.src == 7);
  // F2 0F 79 F3: INSERTQ xmm6, xmm3.
  const auto reg = Dec(0xF2, 0x0F, 0x79, 0xF3);
  CHECK(reg.kind == fl::bootdiag::Sse4aKind::kInsertqReg);
  CHECK(reg.dst == 6);
  CHECK(reg.src == 3);
}

TEST(sse4a_rex_extended_registers_decode) {
  // 66 44 0F 79 E5: mod=11, reg=100 (+REX.R) -> dst=xmm12, rm=101 -> src=xmm5.
  const auto op = Dec(0x66, 0x44, 0x0F, 0x79, 0xE5);
  CHECK(op.kind == fl::bootdiag::Sse4aKind::kExtrqReg);
  CHECK(op.dst == 12);
  CHECK(op.src == 5);
}

TEST(sse4a_non_sse4a_shapes_are_rejected) {
  // vmread (no 66/F2 prefix).
  CHECK(Dec(0x0F, 0x78, 0xC0, 0).kind == fl::bootdiag::Sse4aKind::kNone);
  // F3 prefix shape.
  CHECK(Dec(0xF3, 0x0F, 0x78, 0xC0, 0).kind == fl::bootdiag::Sse4aKind::kNone);
  // Wrong escape.
  CHECK(Dec(0x66, 0x0E, 0x78, 0xC0, 0).kind == fl::bootdiag::Sse4aKind::kNone);
}

static void ApplyCtx(CONTEXT* ctx, const fl::bootdiag::Sse4aOp& op,
                     uint32_t length) {
  ctx->Xmm0 = XmmOf(0);
  fl::bootdiag::ApplySse4a(ctx, op, length);
}

TEST(sse4a_extrq_imm_extracts_zero_extended) {
  CONTEXT c{};
  c.Xmm2 = XmmOf(0x0000000000000A50ull);  // bits 11:4 = 0xA5 under len=8 idx=4
  const auto op = Dec(0x66, 0x0F, 0x78, 0xC2, 0x08, 0x04);
  ApplyCtx(&c, op, op.len);
  CHECK(c.Xmm2.Low == 0xA5);
  CHECK(c.Xmm2.High == 0);  // upper quadword clears
}

TEST(sse4a_extrq_reg_takes_len_idx_from_source_bytes) {
  CONTEXT c{};
  c.Xmm4 = XmmOf(0x000000000000000Aull);  // value to extract from
  c.Xmm7 = XmmOf(0x0000000000000104ull);  // len=4 (b0), idx=1 (b1)
  const auto op = Dec(0x66, 0x0F, 0x79, 0xE7);
  ApplyCtx(&c, op, op.len);
  // (0xA >> 1) & 0xF = 0x5
  CHECK(c.Xmm4.Low == 0x5);
}

TEST(sse4a_len_zero_means_64) {
  CONTEXT c{};
  c.Xmm2 = XmmOf(0x123456789ABCDEF0ull);
  const auto op = Dec(0x66, 0x0F, 0x78, 0xC2, 0x00, 0x00);
  ApplyCtx(&c, op, op.len);
  CHECK(c.Xmm2.Low == 0x123456789ABCDEF0ull);
}

TEST(sse4a_insertq_imm_splices_without_touching_other_bits) {
  CONTEXT c{};
  c.Xmm6 = XmmOf(0x00000000000000FFull);  // dst: bits 3:0 must survive
  c.Xmm7 = XmmOf(0x000000000000005Aull);  // src low bits
  const auto op = Dec(0xF2, 0x0F, 0x78, 0xF7, 0x04, 0x02);  // dst=xmm6,src=xmm7,len=4,idx=2
  ApplyCtx(&c, op, op.len);
  // bits 5:2 <- 0xA, bits 1:0 stay 11 -> 0b11101011 = 0xEB
  CHECK(c.Xmm6.Low == 0xEB);
}

TEST(sse4a_insertq_reg_takes_len_idx_from_source_bytes_8_9) {
  CONTEXT c{};
  c.Xmm6 = XmmOf(0x0000000000000000ull);
  // len in src byte 8 (upper qword byte 0), idx in src byte 9.
  M128A src = XmmOf(0x0000000000000001ull);  // src low bit = 1
  src.High = 0x0000000000000101ll;           // byte8=1 (len), byte9=1 (idx)
  c.Xmm3 = src;
  const auto op = Dec(0xF2, 0x0F, 0x79, 0xF3);
  ApplyCtx(&c, op, op.len);
  CHECK(c.Xmm6.Low == 0x2);  // src low bit inserted at idx 1
}
