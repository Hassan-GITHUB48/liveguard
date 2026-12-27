#include "ingest/video_stream.hpp"

#include <new>
#include <utility>

namespace liveguard {
namespace {

std::string describe_error(const std::string& action, int code) {
    std::array<char, AV_ERROR_MAX_STRING_SIZE> text{};
    av_strerror(code, text.data(), text.size());
    return action + ": " + text.data();
}

void check(int code, const std::string& action) {
    if (code < 0) {
        throw StreamError(describe_error(action, code));
    }
}

template <typename T>
T* check_alloc(T* p) {
    if (p == nullptr) {
        throw std::bad_alloc();
    }
    return p;
}

}  // namespace

int VideoStream::Interrupt::should_abort(void* self) {
    const auto* interrupt = static_cast<const Interrupt*>(self);
    return interrupt->stop.stop_requested() || Clock::now() > interrupt->deadline ? 1 : 0;
}

VideoStream::VideoStream(const std::string& url, std::stop_token stop,
                         std::chrono::milliseconds timeout)
    : interrupt_{.stop = std::move(stop), .timeout = timeout, .deadline = {}},
      packet_(check_alloc(av_packet_alloc())),
      frame_(check_alloc(av_frame_alloc())) {
    open_input(url);
    open_decoder();
}

void VideoStream::open_input(const std::string& url) {
    AVDictionary* raw_options = nullptr;
    // TCP: a lost UDP packet would corrupt every frame until the next keyframe.
    av_dict_set(&raw_options, "rtsp_transport", "tcp", 0);
    // Do not wait to measure the frame rate, which we never use. "fflags=nobuffer" looks right
    // for low latency but discards the probed packets, which include the first keyframe.
    av_dict_set(&raw_options, "fpsprobesize", "0", 0);
    DictPtr options(raw_options);

    AVFormatContext* raw_format = check_alloc(avformat_alloc_context());
    raw_format->interrupt_callback = {.callback = &Interrupt::should_abort, .opaque = &interrupt_};

    interrupt_.restart();
    // On failure this frees raw_format itself, so ownership is taken only on success.
    raw_options = options.release();
    const int opened = avformat_open_input(&raw_format, url.c_str(), nullptr, &raw_options);
    options.reset(raw_options);
    check(opened, "cannot open stream");
    format_.reset(raw_format);

    interrupt_.restart();
    check(avformat_find_stream_info(format_.get(), nullptr), "cannot read stream info");
}

void VideoStream::open_decoder() {
    const AVCodec* decoder = nullptr;
    video_index_ = av_find_best_stream(format_.get(), AVMEDIA_TYPE_VIDEO, -1, -1, &decoder, 0);
    check(video_index_, "no decodable video stream");

    codec_.reset(check_alloc(avcodec_alloc_context3(decoder)));
    const AVStream* stream = format_->streams[video_index_];
    check(avcodec_parameters_to_context(codec_.get(), stream->codecpar), "bad codec parameters");

    // LOW_DELAY: output each frame at once. COPY_OPAQUE: carry packet->opaque to the frame.
    codec_->flags |= AV_CODEC_FLAG_LOW_DELAY | AV_CODEC_FLAG_COPY_OPAQUE;
    // Frame threading would raise throughput but delay output by one frame per extra thread.
    codec_->thread_count = 1;
    check(avcodec_open2(codec_.get(), decoder, nullptr), "cannot open decoder");
}

std::optional<DecodedFrame> VideoStream::next() {
    while (!interrupt_.stop.stop_requested()) {
        const int code = avcodec_receive_frame(codec_.get(), frame_.get());
        if (code == 0) {
            return DecodedFrame{
                .picture = frame_.get(),
                .received_at = *static_cast<const Clock::time_point*>(frame_->opaque),
                .decoded_at = Clock::now(),
                .starts_stream = std::exchange(first_frame_, false),
            };
        }
        // Corrupt data is normal when joining a live stream. Skip it and carry on.
        if (code != AVERROR(EAGAIN) && code != AVERROR_INVALIDDATA) {
            throw StreamError(describe_error("decoding failed", code));
        }
        if (!send_next_packet()) {
            break;
        }
    }
    return std::nullopt;
}

bool VideoStream::send_next_packet() {
    do {
        av_packet_unref(packet_.get());
        interrupt_.restart();
        const int code = av_read_frame(format_.get(), packet_.get());
        if (interrupt_.stop.stop_requested()) {
            return false;
        }
        // FFmpeg reports our own timeout as "Immediate exit requested", which is no help in a log.
        check(code, code == AVERROR_EXIT ? "no data before timeout" : "stream dropped");
    } while (packet_->stream_index != video_index_);

    Clock::time_point& arrival = arrival_times_.at(next_slot_);
    next_slot_ = (next_slot_ + 1) % arrival_times_.size();
    arrival = Clock::now();
    packet_->opaque = &arrival;

    const int code = avcodec_send_packet(codec_.get(), packet_.get());
    if (code != AVERROR_INVALIDDATA) {
        check(code, "decoding failed");
    }
    return true;
}

std::string VideoStream::description() const {
    return std::string(avcodec_get_name(codec_->codec_id)) + " " + std::to_string(codec_->width) +
           "x" + std::to_string(codec_->height);
}

}  // namespace liveguard
