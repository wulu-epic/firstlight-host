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
