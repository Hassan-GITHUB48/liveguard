#include "ingest/snapshot_thread.hpp"

#ifdef __APPLE__
#include <pthread/qos.h>
#else
#include <sys/resource.h>
#endif

#include <algorithm>
#include <exception>
#include <format>
#include <stdexcept>
#include <utility>

#include "core/log.hpp"

namespace liveguard {
namespace {

constexpr int kMaxWidth = 960;   // Enough for the page, and keeps 4K cameras cheap.
constexpr int kJpegQuality = 5;  // FFmpeg's scale: 2 is best, 31 is worst.

// Lets the scheduler prefer the decoder and the workers when the CPU is busy.
void lower_priority_of_this_thread() {
#ifdef __APPLE__
    pthread_set_qos_class_self_np(QOS_CLASS_UTILITY, 0);
#else
    setpriority(PRIO_PROCESS, 0, 10);  // On Linux this affects only the calling thread.
#endif
}

void check(bool ok, const char* step) {
    if (!ok) {
        throw std::runtime_error(std::format("cannot {} the snapshot", step));
    }
}

class JpegEncoder {
  public:
    Snapshot encode(const AVFrame& picture) {
        const int width = std::min(picture.width, kMaxWidth);
        const int height = std::max(1, picture.height * width / picture.width);
        if (!codec_ || codec_->width != width || codec_->height != height) {
            open(width, height);
        }

        // Also converts video's brightness range (16 to 235) to JPEG's (0 to 255).
        scaler_.reset(sws_getCachedContext(scaler_.release(), picture.width, picture.height,
                                           static_cast<AVPixelFormat>(picture.format), width,
                                           height, codec_->pix_fmt, SWS_BILINEAR, nullptr, nullptr,
                                           nullptr));
        check(scaler_ != nullptr && av_frame_make_writable(scaled_.get()) == 0, "scale");
        sws_scale(scaler_.get(), picture.data, picture.linesize, 0, picture.height, scaled_->data,
                  scaled_->linesize);

        ++scaled_->pts;
        check(avcodec_send_frame(codec_.get(), scaled_.get()) == 0 &&
                  avcodec_receive_packet(codec_.get(), packet_.get()) == 0,
              "encode");
        Snapshot snapshot{.width = picture.width, .height = picture.height};
        snapshot.jpeg.assign(packet_->data, packet_->data + packet_->size);
        av_packet_unref(packet_.get());
        return snapshot;
    }

  private:
    void open(int width, int height) {
        const AVCodec* jpeg = avcodec_find_encoder(AV_CODEC_ID_MJPEG);
        check(jpeg != nullptr, "find an encoder for");
        codec_.reset(avcodec_alloc_context3(jpeg));
        scaled_.reset(av_frame_alloc());
        packet_.reset(av_packet_alloc());
        check(codec_ && scaled_ && packet_, "allocate");

        codec_->width = width;
        codec_->height = height;
        codec_->pix_fmt = AV_PIX_FMT_YUVJ420P;
        codec_->time_base = {.num = 1, .den = 1};
        codec_->flags |= AV_CODEC_FLAG_QSCALE;
        codec_->global_quality = kJpegQuality * FF_QP2LAMBDA;
        check(avcodec_open2(codec_.get(), jpeg, nullptr) == 0, "open the encoder for");

        scaled_->width = width;
        scaled_->height = height;
        scaled_->format = codec_->pix_fmt;
        scaled_->quality = codec_->global_quality;
        scaled_->pts = 0;
        check(av_frame_get_buffer(scaled_.get(), 0) == 0, "allocate");
    }

    ScalerPtr scaler_;
    CodecPtr codec_;
    FramePtr scaled_;
    PacketPtr packet_;
};

}  // namespace

SnapshotThread::SnapshotThread(std::chrono::milliseconds interval, Sink sink)
    : interval_(interval),
      sink_(std::move(sink)),
      thread_([this](const std::stop_token& stop) { run(stop); }) {}

void SnapshotThread::offer(const AVFrame& picture) {
    const auto now = Clock::now();
    if (now < next_due_) {
        return;
    }
    next_due_ = now + interval_;
    FramePtr reference(av_frame_clone(&picture));
    {
        const std::scoped_lock lock(mutex_);
        waiting_.swap(reference);
    }
    arrived_.notify_one();
}  // Frees the picture that was replaced, if any, after unlocking.

void SnapshotThread::run(const std::stop_token& stop) {
    lower_priority_of_this_thread();
    JpegEncoder encoder;
    while (true) {
        FramePtr picture;
        {
            std::unique_lock lock(mutex_);
            if (!arrived_.wait(lock, stop, [this] { return waiting_ != nullptr; })) {
                return;
            }
            picture = std::move(waiting_);
        }
        if (stop.stop_requested()) {
            return;
        }
        try {
            sink_(encoder.encode(*picture));
        } catch (const std::exception& error) {
            log_line(error.what());  // The preview is optional: keep going without it.
        }
    }
}

}  // namespace liveguard
