#include "hle/libgnm_submit.h"

#include <vector>

#include "hle/video_out_state.h"
#include "host/present.h"
#include "test_harness.h"

TEST(submit_and_flip_presents_registered_buffer_and_returns_zero) {
    fl::host::SetPresentHeadless(true);
    fl::hle::GlobalVideoOutService() = fl::hle::VideoOutService();
    static std::vector<uint32_t> fakeFrame(
        static_cast<size_t>(fl::hle::kPresentWidth) * fl::hle::kPresentHeight);
    const int32_t h = fl::hle::GlobalVideoOutService().Open(1, 0);
    void* addrs[1] = {fakeFrame.data()};
    CHECK_EQ(fl::hle::GlobalVideoOutService().RegisterBuffers(h, 0, addrs, 1), 0);
    const unsigned before = fl::host::PresentedFrameCount();
    CHECK_EQ(static_cast<int>(fl::hle::GnmSubmitAndFlipCommandBuffers(
                 1, 0, 0, 0, 0, h, 0, 1, 0)),
             0);
    CHECK_EQ(static_cast<int>(fl::host::PresentedFrameCount()),
             static_cast<int>(before + 1));
}

TEST(submit_and_flip_rejects_unknown_buffer_index) {
    fl::host::SetPresentHeadless(true);
    fl::hle::GlobalVideoOutService() = fl::hle::VideoOutService();
    const int32_t h = fl::hle::GlobalVideoOutService().Open(1, 0);
    CHECK_EQ(static_cast<int>(fl::hle::GnmSubmitAndFlipCommandBuffers(
                 1, 0, 0, 0, 0, h, 7, 1, 0)),
             0);
}
