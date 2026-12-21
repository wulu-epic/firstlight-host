#pragma once

#include <vulkan/vulkan_core.h>

namespace fl::gpu {

enum class QueueSubmitStage { Submit, Wait, Complete };
struct QueueSubmitResult {
    VkResult result;
    QueueSubmitStage stage;
};

// A failed submit never reaches the queue wait. Report both boundaries so
// callers cannot mistake a lost device for a completed upload.
template <class Submit, class Wait>
QueueSubmitResult SubmitAndWait(Submit submit, Wait wait) {
    const VkResult submitted = submit();
    if (submitted != VK_SUCCESS) return {submitted, QueueSubmitStage::Submit};
    const VkResult waited = wait();
    if (waited != VK_SUCCESS) return {waited, QueueSubmitStage::Wait};
    return {VK_SUCCESS, QueueSubmitStage::Complete};
}

}  // namespace fl::gpu
