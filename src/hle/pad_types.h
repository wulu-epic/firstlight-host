#pragma once
// Pad/VideoOut guest POD overlays. Layouts verified against the OpenOrbis
// headers orbis/_types/pad.h and orbis/_types/video.h (GPL-3.0). One
// responsibility: exact guest-memory shapes for the pad and video-out
// services.
#include <cstdint>
#include <cstddef>

namespace fl::hle {

struct GuestStick { uint8_t x; uint8_t y; };
struct GuestAnalog { uint8_t l2; uint8_t r2; };
struct GuestVec3 { float x, y, z; };
struct GuestVec4 { float x, y, z, w; };
struct GuestTouch { uint16_t x, y; uint8_t finger; uint8_t pad[3]; };
struct GuestTouchData {
    uint8_t fingers;
    uint8_t pad1[3];
    uint32_t pad2;
    GuestTouch touch[2];
};

// OrbisPadData (verified: pad.h).
struct GuestPadData {
    uint32_t buttons;
    GuestStick leftStick;
    GuestStick rightStick;
    GuestAnalog analogButtons;
    uint16_t padding;
    GuestVec4 orientation;
    GuestVec3 acceleration;
    GuestVec3 angularVelocity;
    GuestTouchData touch;
    uint8_t connected;
    uint64_t timestamp;
    uint8_t ext[16];
    uint8_t connectedCount;
    uint8_t reserved[15];
};
static_assert(sizeof(GuestPadData) == 120);
static_assert(offsetof(GuestPadData, connectedCount) == 104);

// OrbisPadInformation (verified: pad.h).
struct GuestPadInformation {
    float touchpadDensity;
    uint16_t touchResolutionX;
    uint16_t touchResolutionY;
    uint8_t stickDeadzoneL;
    uint8_t stickDeadzoneR;
    uint8_t connectionType;
    uint8_t count;
    int32_t connected;
    int32_t deviceClass;
    uint8_t unknown[8];
};

struct GuestPadColor { uint8_t r, g, b, a; };
struct GuestPadVibeParam { uint8_t lgMotor; uint8_t smMotor; };

// OrbisVideoOutBufferAttribute (verified: video.h).
struct GuestVideoBufferAttribute {
    int32_t format;
    int32_t tmode;
    int32_t aspect;
    uint32_t width;
    uint32_t height;
    uint32_t pixelPitch;
    uint64_t reserved[2];
};

// OrbisVideoOutFlipStatus (verified: video.h).
struct GuestFlipStatus {
    uint64_t num;
    uint64_t ptime;
    uint64_t stime;
    int64_t flipArg;
    uint64_t reserved[2];
    int32_t numGpuFlipPending;
    int32_t numFlipPending;
    int32_t currentBuffer;
    uint32_t reserved1;
};

}  // namespace fl::hle
