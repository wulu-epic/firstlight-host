#pragma once

#include <atomic>
#include <cstdint>

namespace fl::host {

inline std::atomic<uint32_t> keyboardPadButtons{0};

inline void UpdateKeyboardPadButton(uint32_t button, bool pressed) {
    if (pressed) keyboardPadButtons.fetch_or(button, std::memory_order_relaxed);
    else keyboardPadButtons.fetch_and(~button, std::memory_order_relaxed);
}

inline void ResetKeyboardPad() {
    keyboardPadButtons.store(0, std::memory_order_relaxed);
}

inline uint32_t KeyboardPadButtons() {
    return keyboardPadButtons.load(std::memory_order_relaxed);
}

}  // namespace fl::host
