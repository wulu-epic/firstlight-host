#include "gpu/gnm_image_descriptor.h"

#include "test_harness.h"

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

TEST(gnm_image_format_describes_observed_bc_unorm_formats) {
    const auto bc1 = fl::gpu::DescribeGnmImageFormat(35, 0);
    const auto bc3 = fl::gpu::DescribeGnmImageFormat(37, 0);
    CHECK(bc1.has_value());
    CHECK_EQ(bc1->blockWidth, 4u);
    CHECK_EQ(bc1->blockHeight, 4u);
    CHECK_EQ(bc1->bytesPerBlock, 8u);
    CHECK(bc3.has_value());
    CHECK_EQ(bc3->blockWidth, 4u);
    CHECK_EQ(bc3->blockHeight, 4u);
    CHECK_EQ(bc3->bytesPerBlock, 16u);
}

TEST(gnm_image_format_rejects_unobserved_data_and_number_formats) {
    CHECK(!fl::gpu::DescribeGnmImageFormat(35, 1));
    CHECK(!fl::gpu::DescribeGnmImageFormat(37, 15));
    CHECK(!fl::gpu::DescribeGnmImageFormat(36, 0));
    CHECK(!fl::gpu::DescribeGnmImageFormat(40, 0));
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
