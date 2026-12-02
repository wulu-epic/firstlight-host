#pragma once
// ffmpeg-backed H.264 decoder for .bsf elementary streams (vendored LGPL
// build - docs/third-party.md).  Only compiled when vendor/ffmpeg exists
// (CMake gate); the header is dependency-free so callers do not see ffmpeg.
#include <memory>

#include "media/video_decoder.h"

namespace fl::media {

class FFmpegDecoder : public VideoDecoder {
   public:
    FFmpegDecoder();
    ~FFmpegDecoder() override;
    FFmpegDecoder(const FFmpegDecoder&) = delete;
    FFmpegDecoder& operator=(const FFmpegDecoder&) = delete;

    bool Open() override;
    bool Feed(const uint8_t* data, size_t size) override;
    bool Next(VideoFrame& out) override;
    double FrameRate() const override;
    void Close() override;

   private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace fl::media
