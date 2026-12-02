#pragma once
// fl::media - video decode seam (Milestone 2 splash; ADR-017 presentation).
// The decoder consumes Annex-B H.264 byte chunks (the game's .bsf files ARE
// raw Annex-B elementary streams - observed: the file begins 00 00 00 01 06
// with the x264 SEI user-data) and yields I420 frames.  Backends: the
// vendored LGPL ffmpeg (tools/vendor/fetch_ffmpeg.py) and test fakes.
#include <cstddef>
#include <cstdint>

namespace fl::media {

// One decoded I420 frame.  The plane pointers reference decoder-owned
// storage that stays valid until the next Feed()/Close().
struct VideoFrame {
    int width = 0;
    int height = 0;
    const uint8_t* planes[3] = {nullptr, nullptr, nullptr};  // Y, U, V
    int strides[3] = {0, 0, 0};
};

class VideoDecoder {
   public:
    virtual ~VideoDecoder() = default;
    virtual bool Open() = 0;
    // Feed Annex-B stream bytes (any chunking; the backend's parser
    // re-assembles NAL units).  Feed(nullptr, 0) signals end of stream and
    // flushes buffered frames.
    virtual bool Feed(const uint8_t* data, size_t size) = 0;
    // Pop one decoded frame.  false = need more input (or end of stream).
    virtual bool Next(VideoFrame& out) = 0;
    // Frame rate from the stream's VUI timing, 0 if unknown.
    virtual double FrameRate() const = 0;
    virtual void Close() = 0;
};

}  // namespace fl::media
