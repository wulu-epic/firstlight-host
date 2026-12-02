// ffmpeg decoder backend - see docs/third-party.md (LGPL build, hash-pinned).
// Compiled only when vendor/ffmpeg is present (CMake FL_HAVE_FFMPEG).
#include "media/ffmpeg_decoder.h"

#include <cstring>
#include <deque>
#include <vector>

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavutil/imgutils.h>
}

namespace fl::media {

namespace {
// A decoded I420 frame with owned storage (VideoFrame planes point here).
struct OwnedFrame {
    int width = 0, height = 0;
    std::vector<uint8_t> y, u, v;
    int strides[3] = {0, 0, 0};
};
}  // namespace

struct FFmpegDecoder::Impl {
    const AVCodec* codec = nullptr;
    AVCodecContext* ctx = nullptr;
    AVCodecParserContext* parser = nullptr;
    AVPacket* packet = nullptr;
    AVFrame* frame = nullptr;
    std::deque<OwnedFrame> ready;
    OwnedFrame held;
    double fps = 0.0;

    ~Impl() {
        if (frame) av_frame_free(&frame);
        if (packet) av_packet_free(&packet);
        if (parser) av_parser_close(parser);
        if (ctx) avcodec_free_context(&ctx);
    }

    bool Init() {
        codec = avcodec_find_decoder(AV_CODEC_ID_H264);
        if (!codec) return false;
        ctx = avcodec_alloc_context3(codec);
        parser = av_parser_init(codec->id);
        packet = av_packet_alloc();
        frame = av_frame_alloc();
        if (!ctx || !parser || !packet || !frame) return false;
        return avcodec_open2(ctx, codec, nullptr) >= 0;
    }

    // Pumps one parser output packet through the decoder into `ready`.
    void DrainOne() {
        int ret = avcodec_send_packet(ctx, packet);
        if (ret < 0 && ret != AVERROR(EAGAIN)) return;
        for (;;) {
            ret = avcodec_receive_frame(ctx, frame);
            if (ret < 0) return;  // EAGAIN/EOF: need more input
            OwnedFrame out;
            out.width = frame->width;
            out.height = frame->height;
            if (frame->format == AV_PIX_FMT_YUV420P ||
                frame->format == AV_PIX_FMT_YUVJ420P) {
                out.y.resize(static_cast<size_t>(frame->width) * frame->height);
                out.u.resize(static_cast<size_t>(frame->width / 2) * (frame->height / 2));
                out.v = out.u;
                for (int r = 0; r < frame->height; ++r)
                    std::memcpy(out.y.data() + static_cast<size_t>(r) * frame->width,
                                frame->data[0] + r * frame->linesize[0], frame->width);
                for (int r = 0; r < frame->height / 2; ++r) {
                    std::memcpy(out.u.data() + static_cast<size_t>(r) * (frame->width / 2),
                                frame->data[1] + r * frame->linesize[1], frame->width / 2);
                    std::memcpy(out.v.data() + static_cast<size_t>(r) * (frame->width / 2),
                                frame->data[2] + r * frame->linesize[2], frame->width / 2);
                }
                out.strides[0] = frame->width;
                out.strides[1] = out.strides[2] = frame->width / 2;
            } else {
                return;  // unsupported pixel format: drop (x264 output is 420)
            }
            ready.push_back(std::move(out));
            if (ctx->framerate.num > 0 && ctx->framerate.den > 0) {
                fps = static_cast<double>(ctx->framerate.num) / ctx->framerate.den;
            }
        }
    }
};

FFmpegDecoder::FFmpegDecoder() : impl_(new Impl()) {}
FFmpegDecoder::~FFmpegDecoder() = default;

bool FFmpegDecoder::Open() { return impl_->Init(); }

bool FFmpegDecoder::Feed(const uint8_t* data, size_t size) {
    if (!impl_->ctx) return false;
    if (!data || size == 0) {
        // End of stream: flush the parser's last packet, then the decoder.
        uint8_t* out = nullptr;
        int outSize = 0;
        av_parser_parse2(impl_->parser, impl_->ctx, &out, &outSize, nullptr, 0,
                         AV_NOPTS_VALUE, AV_NOPTS_VALUE, 0);
        if (outSize > 0) {
            impl_->packet->data = out;
            impl_->packet->size = outSize;
            impl_->DrainOne();
        }
        impl_->packet->data = nullptr;  // null packet = decoder drain signal
        impl_->packet->size = 0;
        impl_->DrainOne();
        return true;
    }
    const uint8_t* cursor = data;
    size_t left = size;
    while (left > 0) {
        uint8_t* out = nullptr;
        int outSize = 0;
        const int used = av_parser_parse2(impl_->parser, impl_->ctx, &out, &outSize,
                                          cursor, static_cast<int>(left),
                                          AV_NOPTS_VALUE, AV_NOPTS_VALUE, 0);
        if (used < 0) return false;
        cursor += used;
        left -= static_cast<size_t>(used);
        if (outSize > 0) {
            impl_->packet->data = out;
            impl_->packet->size = outSize;
            impl_->DrainOne();
        }
        if (used == 0 && outSize == 0) break;
    }
    return true;
}

bool FFmpegDecoder::Next(VideoFrame& out) {
    if (impl_->ready.empty()) return false;
    // `held` owns the plane storage until the next Next() call - the seam
    // contract says the pointers live until the next Feed()/Close().
    impl_->held = std::move(impl_->ready.front());
    impl_->ready.pop_front();
    out.width = impl_->held.width;
    out.height = impl_->held.height;
    out.planes[0] = impl_->held.y.data();
    out.planes[1] = impl_->held.u.data();
    out.planes[2] = impl_->held.v.data();
    out.strides[0] = impl_->held.strides[0];
    out.strides[1] = impl_->held.strides[1];
    out.strides[2] = impl_->held.strides[2];
    return true;
}

double FFmpegDecoder::FrameRate() const { return impl_->fps; }

void FFmpegDecoder::Close() {
    impl_.reset(new Impl());
}

}  // namespace fl::media
