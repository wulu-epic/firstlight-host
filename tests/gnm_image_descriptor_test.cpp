#include "gpu/gnm_image_descriptor.h"
#include "gpu/title_scene_material.h"

#include "test_harness.h"

#include <algorithm>

TEST(gnm_image_descriptor_decodes_movie_surface_shape) {
    const uint32_t words[8] = {
        0x00123400, 0x00100000, 0x710dc77f, 0x94800204,
        0x00efe000, 0, 0, 0,
    };
    const auto image = fl::gpu::DecodeGnmImageDescriptor(words);
    CHECK(image.has_value());
    CHECK_EQ(image->baseAddress, 0x12340000ull);
    CHECK_EQ(image->width, 1920u);
    CHECK_EQ(image->height, 1080u);
    CHECK_EQ(image->depth, 1u);
    CHECK_EQ(image->pitch, 1920u);
    CHECK_EQ(image->type, 9u);
    CHECK_EQ(image->tileMode, 8u);
    CHECK_EQ(image->dataFormat, 1u);
    CHECK_EQ(image->numberFormat, 0u);
    CHECK_EQ(image->destinationSelect[0], 4u);
    CHECK_EQ(image->destinationSelect[3], 1u);
}

TEST(gnm_image_descriptor_keeps_extended_address_and_mip_fields) {
    const uint32_t words[8] = {
        0x10203040, 0x3c0000e1, 0, 0xa0032000,
        0x00004005, 0, 0, 0,
    };
    const auto image = fl::gpu::DecodeGnmImageDescriptor(words);
    CHECK(image.has_value());
    CHECK_EQ(image->baseAddress, 0x211020304000ull);
    CHECK_EQ(image->type, 10u);
    CHECK_EQ(image->width, 1u);
    CHECK_EQ(image->height, 1u);
    CHECK_EQ(image->depth, 6u);
    CHECK_EQ(image->pitch, 3u);
    CHECK_EQ(image->baseLevel, 2u);
    CHECK_EQ(image->lastLevel, 3u);
    CHECK_EQ(image->numberFormat, 15u);
}

TEST(gnm_image_descriptor_rejects_untyped_user_data) {
    const uint32_t words[8] = {0x1799e77, 0x02300000, 0, 0x04d00fac};
    CHECK(!fl::gpu::DecodeGnmImageDescriptor(words).has_value());
}

TEST(gnm_image_format_describes_observed_bc_formats) {
    const auto bc1 = fl::gpu::DescribeGnmImageFormat(35, 0);
    const auto bc3 = fl::gpu::DescribeGnmImageFormat(37, 0);
    const auto bc6h = fl::gpu::DescribeGnmImageFormat(40, 0);
    CHECK(bc1.has_value());
    CHECK_EQ(bc1->blockWidth, 4u);
    CHECK_EQ(bc1->blockHeight, 4u);
    CHECK_EQ(bc1->bytesPerBlock, 8u);
    CHECK(bc3.has_value());
    CHECK_EQ(bc3->blockWidth, 4u);
    CHECK_EQ(bc3->blockHeight, 4u);
    CHECK_EQ(bc3->bytesPerBlock, 16u);
    CHECK(bc6h.has_value());
    CHECK_EQ(bc6h->blockWidth, 4u);
    CHECK_EQ(bc6h->blockHeight, 4u);
    CHECK_EQ(bc6h->bytesPerBlock, 16u);
}

TEST(gnm_image_format_rejects_unobserved_data_and_number_formats) {
    CHECK(!fl::gpu::DescribeGnmImageFormat(35, 1));
    CHECK(!fl::gpu::DescribeGnmImageFormat(37, 15));
    CHECK(!fl::gpu::DescribeGnmImageFormat(36, 0));
    CHECK(!fl::gpu::DescribeGnmImageFormat(0, 0));
}

TEST(gnm_image_linear_layout_rounds_small_dimensions_to_blocks) {
    const auto bc1 = fl::gpu::DescribeGnmImageFormat(35, 0);
    const auto onePixel = fl::gpu::ComputeGnmImageLinearLayout(
        1, 1, 1, *bc1);
    CHECK(onePixel.has_value());
    CHECK_EQ(onePixel->blocksWide, 1ull);
    CHECK_EQ(onePixel->blocksHigh, 1ull);
    CHECK_EQ(onePixel->blockCount, 1ull);
    CHECK_EQ(onePixel->byteSize, 8ull);

    const auto edgeDimensions = fl::gpu::ComputeGnmImageLinearLayout(
        3, 5, 1, *bc1);
    CHECK(edgeDimensions.has_value());
    CHECK_EQ(edgeDimensions->blocksWide, 1ull);
    CHECK_EQ(edgeDimensions->blocksHigh, 2ull);
    CHECK_EQ(edgeDimensions->blockCount, 2ull);
    CHECK_EQ(edgeDimensions->byteSize, 16ull);
}

TEST(gnm_image_linear_layout_computes_bc3_logical_bytes) {
    const auto bc3 = fl::gpu::DescribeGnmImageFormat(37, 0);
    const auto layout =
        fl::gpu::ComputeGnmImageLinearLayout(128, 32, 2, *bc3);
    CHECK(layout.has_value());
    CHECK_EQ(layout->blocksWide, 32ull);
    CHECK_EQ(layout->blocksHigh, 8ull);
    CHECK_EQ(layout->blockCount, 512ull);
    CHECK_EQ(layout->byteSize, 8192ull);
}

TEST(gnm_image_linear_layout_rejects_invalid_dimensions_and_overflow) {
    const auto bc3 = fl::gpu::DescribeGnmImageFormat(37, 0);
    CHECK(!fl::gpu::ComputeGnmImageLinearLayout(0, 1, 1, *bc3));
    CHECK(!fl::gpu::ComputeGnmImageLinearLayout(1, 0, 1, *bc3));
    CHECK(!fl::gpu::ComputeGnmImageLinearLayout(1, 1, 0, *bc3));
    const fl::gpu::GnmImageFormatInfo invalidFormat{0, 4, 8};
    CHECK(!fl::gpu::ComputeGnmImageLinearLayout(
        1, 1, 1, invalidFormat));
    CHECK(!fl::gpu::ComputeGnmImageLinearLayout(
        UINT32_MAX, UINT32_MAX, 1, *bc3));
    CHECK(!fl::gpu::ComputeGnmImageLinearLayout(
        UINT32_MAX, UINT32_MAX, UINT32_MAX, *bc3));
}

TEST(gnm_buffer_descriptor_decodes_address_and_bounds) {
    const uint32_t words[] = {0x24680000, 0x00100001, 9, 0x20077fac};
    const auto buffer = fl::gpu::DecodeGnmBufferDescriptor(words);
    CHECK(buffer.has_value());
    CHECK_EQ(buffer->baseAddress, 0x124680000ull);
    CHECK_EQ(buffer->stride, 16u);
    CHECK_EQ(buffer->ByteSize(), 144u);

    const uint32_t raw[] = {0x24680000, 0, 37, 0};
    CHECK_EQ(fl::gpu::DecodeGnmBufferDescriptor(raw)->ByteSize(), 37u);
    const uint32_t image[] = {0x24680000, 0, 37, 0x94000000};
    CHECK(!fl::gpu::DecodeGnmBufferDescriptor(image));
}
TEST(scene_bc_mips_detile_padded_tail) {
    const fl::gpu::GnmImageDescriptor desc{
        .width = 64, .height = 32, .depth = 1, .pitch = 64,
        .dataFormat = 39, .type = 9, .tileMode = 13, .lastLevel = 6,
    };
    const auto mips = fl::gpu::SceneBcMips(desc);
    CHECK_EQ(mips.size(), 7u);
    CHECK_EQ(mips[0].sourceBytes, 2048u);
    CHECK_EQ(mips[1].sourceOffset, 2048u);
    CHECK_EQ(mips[1].sourceBytes, 1024u);
    CHECK_EQ(mips[1].linearBytes, 512u);
    CHECK_EQ(mips.back().linearBytes, 16u);
    std::vector<uint8_t> source(mips[1].sourceBytes);
    source[3 * 16] = 73;
    std::vector<uint8_t> output(mips[1].linearBytes);
    CHECK(fl::gpu::DetileSceneBcMip(mips[1], 16, source, output));
    CHECK_EQ(output[(8 + 1) * 16], 73u);
    CHECK(!fl::gpu::DetileSceneBcMip(mips[1], 16, std::span(source).first(16), output));
}
TEST(scene_linear_rows_copy_strided_pitch) {
    std::vector<uint8_t> source(12 * 3, 0);
    source[12 + 3] = 91;
    std::vector<uint8_t> dest(8 * 3);
    CHECK(fl::gpu::CopyLinearSceneRows(dest, source, 8, 3, 12));
    CHECK_EQ(dest[8 + 3], 91u);
    CHECK_EQ(dest[2 * 8 + 7], 0u);
    CHECK(!fl::gpu::CopyLinearSceneRows(dest, std::span(source).first(12 * 2), 8, 3, 12));
    CHECK(!fl::gpu::CopyLinearSceneRows({}, source, 8, 3, 12));
    CHECK(!fl::gpu::CopyLinearSceneRows(dest, source, 8, 3, 4));
}
TEST(scene_inline_material_texture_substitutes_user_data) {
    // G12-543: the half-res writer's inline texture descriptor (the
    // observed ud0..7 words) must decode and copy over the empty
    // table slot; junk user data must be rejected.
    std::array<uint32_t, 16> ud{};
    ud[0] = 0x01855900;
    ud[1] = 0x1c500000;
    ud[2] = 0x710dc77f;
    ud[3] = 0x94e0022c;
    ud[4] = 0x00efe000;
    std::array<uint32_t, 8> out{};
    CHECK(fl::gpu::InlineMaterialTexture(ud, out));
    CHECK_EQ(out[0], 0x01855900u);
    CHECK_EQ(out[4], 0x00efe000u);
    const auto image = fl::gpu::DecodeGnmImageDescriptor(out);
    CHECK(image.has_value());
    CHECK_EQ(image->type, 9u);
    std::array<uint32_t, 16> zero{};
    CHECK(!fl::gpu::InlineMaterialTexture(zero, out));
}

TEST(scene_actor_material_binds_inline_image_and_two_constant_buffers) {
    using namespace fl::gpu;
    const std::array<uint32_t, 16> ud{
        0x00123400, 0x02300000, 0x00ffc3ff, 0x96da0fac, 0x007fe000, 0, 0, 0,
        0x490, 0x00fff000, 0x0af00000, 0, 0x12345600, 0, 0, 0};
    std::array<uint32_t, 8> table{
        0x23456700, 0x00100000, 4, 0x20077fac, 0x34567800, 0x00100001, 11, 0x20077fac};
    const auto material = DecodeTitleActorMaterial(ud, table);
    CHECK(material.has_value());
    CHECK_EQ(material->images.size(), 1u);
    CHECK_EQ(material->images[0].baseAddress, 0x12340000ull);
    CHECK_EQ(material->scalars.size(), 3u);
    CHECK_EQ(material->scalars[0].address, 0x12345600u);
    CHECK_EQ(material->scalars[1].bytes, 64u);
    CHECK_EQ(material->scalars[2].address, 0x134567800ull);
    CHECK_EQ(material->scalars[2].bytes, 176u);
    table[6] = 10;
    CHECK(!DecodeTitleActorMaterial(ud, table));
}

TEST(scene_actor_body_material_binds_five_table_images) {
    using namespace fl::gpu;
    const std::array<uint32_t, 16> ud{
        0x00123400, 0x02300000, 0x00ffc3ff, 0x96da0fac, 0x007fe000, 0, 0, 0,
        0x490, 0x00fff000, 0x0af00000, 0, 0x12345600, 0, 0, 0};
    std::array<uint32_t, 52> table{};
    for (unsigned offset = 0; offset < 40; offset += 8) {
        std::copy_n(ud.data(), 8, table.data() + offset);
        table[offset] += offset + 1;
    }
    const uint32_t resources[] = {
        0x480, 0x00fff000, 0x0af00000, 0,
        0x23456700, 0x00100000, 15, 0x20077fac,
        0x34567800, 0x00100001, 21, 0x20077fac,
    };
    std::copy_n(resources, std::size(resources), table.data() + 40);
    const auto material = DecodeTitleActorBodyMaterial(ud, table, TitleActorMaterial::DelsinBody);
    CHECK(material.has_value());
    CHECK_EQ(material->images.size(), 6u);
    CHECK_EQ(material->images[5].baseAddress, 0x12342100ull);
    CHECK_EQ(material->samplers[1][0], 0x480u);
    CHECK_EQ(material->scalars[1].bytes, 240u);
    CHECK_EQ(material->scalars[2].bytes, 336u);
    CHECK(!DecodeTitleActorBodyMaterial(ud, std::span(table).first(48), TitleActorMaterial::DelsinBody));
}

TEST(scene_actor_raster_facing_preserves_the_guest_cull_mode) {
    using fl::gpu::TitleMeshRasterFacing;
    CHECK_EQ(TitleMeshRasterFacing(0x15b1c3800ull, 0x15b1f2400ull, 13440, 0x242), 2u);
    CHECK_EQ(TitleMeshRasterFacing(0x158bf2d00ull, 0x158c0e400ull, 12672, 0x245), 5u);
    CHECK_EQ(TitleMeshRasterFacing(0x15b1c3800ull, 0x15b1f2400ull, 3, 0x242), 0u);
    CHECK_EQ(TitleMeshRasterFacing(0, 0x15c68b700ull, 120, 0x242), 2u);
}
