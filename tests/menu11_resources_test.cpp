#include "test_harness.h"
#include "gpu/menu11_resources.h"

TEST(menu11_resolves_table_resources_and_checks_load_bounds) {
    using namespace fl::gpu;
    DrawPlan plan{};
    plan.userDataPs[0] = 0x123400;
    plan.userDataPs[1] = 12u << 20;
    plan.userDataPs[2] = (63u << 14) | 127u;
    plan.userDataPs[3] = 0x90e00f2e;
    plan.userDataPs[4] = 127u << 13;
    plan.userDataPs[8] = 0x892;
    plan.userDataPs[9] = 0xfff000;
    plan.userDataPs[10] = 0x05000000;
    uint32_t table[32]{};
    for (unsigned offset : {0u, 8u}) {
        table[offset] = 0x345600 + offset;
        table[offset + 1] = (12u << 20) | (7u << 26);
        table[offset + 2] = (31u << 14) | 63u;
        table[offset + 3] = 0x90e00f2e;
        table[offset + 4] = 63u << 13;
    }
    table[16] = 0x892;
    table[17] = 0xfff000;
    table[18] = 0x06500000;
    for (unsigned offset : {20u, 24u, 28u}) {
        table[offset] = 0x10000000u + offset * 256;
        table[offset + 1] = 16u << 16;
        table[offset + 2] = 16;
    }
    auto resources = DecodeMenu11Resources(plan, table);
    CHECK(resources.has_value());
    CHECK_EQ(resources->imageEntry.baseAddress, 0x12340000ull);
    CHECK_EQ(resources->imagePrior.baseAddress, 0x34560000ull);
    CHECK_EQ(resources->imageHistory.baseAddress, 0x34560800ull);
    CHECK_EQ(resources->scalar50.ByteSize(), 256ull);
    table[22] = 8;
    CHECK(!DecodeMenu11Resources(plan, table).has_value());
    table[22] = 16;
    table[26] = 7;
    CHECK(!DecodeMenu11Resources(plan, table).has_value());
    table[26] = 16;
    table[30] = 5;
    CHECK(!DecodeMenu11Resources(plan, table).has_value());
    table[30] = 16;
    table[18] = 0x05000000; // sampler4 must be bilinear, not point
    CHECK(!DecodeMenu11Resources(plan, table).has_value());
}

TEST(menu11_shader_interface_uses_captured_sites_without_binding_collisions) {
    using namespace fl::gpu;
    CHECK_EQ(kMenu11Images.size(), size_t{5});
    CHECK_EQ(kMenu11Samplers.size(), size_t{2});
    CHECK_EQ(kMenu11Scalars.size(), size_t{9});
    CHECK_EQ(kMenu11Images[0].sgpr, 16u);
    CHECK_EQ(kMenu11Images[0].epoch, 0u);
    CHECK_EQ(kMenu11Images[2].epoch, 6u);
    CHECK_EQ(kMenu11Images[3].epoch, 7u);
    CHECK_EQ(kMenu11Scalars[1].instructionDword, 30u);
    CHECK_EQ(kMenu11Scalars[1].binding, 11u);
    for (const auto& image : kMenu11Images) {
        for (const auto& sampler : kMenu11Samplers) CHECK(image.binding != sampler.binding);
        for (const auto& scalar : kMenu11Scalars) CHECK(image.binding != scalar.binding);
    }
    for (const auto& sampler : kMenu11Samplers)
        for (const auto& scalar : kMenu11Scalars) CHECK(sampler.binding != scalar.binding);
}

TEST(menu11_tiled_guest_image_requires_zero_contents) {
    using namespace fl::gpu;
    GnmImageDescriptor desc{};
    desc.width = 2; desc.height = 2; desc.pitch = 2;
    desc.dataFormat = 12; desc.tileMode = 14;
    std::array<uint8_t, 128 * 64 * 8> bytes{};
    CHECK(Menu11GuestImageIsUsable(desc, bytes));
    bytes[21] = 1;
    CHECK(!Menu11GuestImageIsUsable(desc, bytes));
    desc.tileMode = 8;
    CHECK(Menu11GuestImageIsUsable(desc, std::span(bytes).first<32>()));
    CHECK(!Menu11GuestImageIsUsable(desc, std::span(bytes).first<31>()));
    desc.tileMode = 14;
    CHECK(!Menu11GuestImageIsUsable(desc, std::span(bytes).first<32>()));
}
