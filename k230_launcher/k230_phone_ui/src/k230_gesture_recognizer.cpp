#include <algorithm>
#include <atomic>
#include <cerrno>
#include <chrono>
#include <csignal>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <string>
#include <tuple>
#include <vector>

#include <linux/videodev2.h>
#include <sys/ioctl.h>
#include <unistd.h>
#include <v4l2-drm.h>

#include <opencv2/imgcodecs.hpp>
#include <opencv2/imgproc.hpp>

#include "hand_detection.h"
#include "hand_keypoint.h"
#include "sensor_buf_manager.h"
#include "setting.h"

static std::atomic<bool> live_stop(false);

static Bbox gesture_hand_bbox(const BoxInfo &hand, int image_w, int image_h)
{
    const int w = static_cast<int>(hand.x2 - hand.x1 + 1.0F);
    const int h = static_cast<int>(hand.y2 - hand.y1 + 1.0F);
    const int radius = static_cast<int>(1.26F * std::max(w, h) / 2.0F);
    const int cx = static_cast<int>((hand.x1 + hand.x2) / 2.0F);
    const int cy = static_cast<int>((hand.y1 + hand.y2) / 2.0F);
    const int x1 = std::max(0, cx - radius);
    const int y1 = std::max(0, cy - radius);
    const int x2 = std::min(image_w - 1, cx + radius);
    const int y2 = std::min(image_h - 1, cy + radius);

    return Bbox{static_cast<float>(x1), static_cast<float>(y1),
                static_cast<float>(x2 - x1 + 1),
                static_cast<float>(y2 - y1 + 1)};
}

static std::string largest_gesture(const std::vector<BoxInfo> &hands,
                                   const std::vector<HandKeyPointInfo> &keypoints)
{
    std::string gesture = "no_hand";
    float largest_area = -1.0F;

    for(size_t i = 0; i < hands.size() && i < keypoints.size(); i++) {
        const float area = (hands[i].x2 - hands[i].x1) *
                           (hands[i].y2 - hands[i].y1);
        if(area > largest_area && keypoints[i].pred.size() >= 42U) {
            std::vector<double> angles = hand_angle(
                const_cast<float *>(keypoints[i].pred.data()));
            gesture = h_gesture(angles);
            if(gesture == "other" && angles.size() == 5U &&
               angles[0] > 53.0 && angles[1] < 49.0 &&
               angles[2] < 49.0 && angles[3] < 49.0 &&
               angles[4] < 49.0) {
                gesture = "four";
            }
            largest_area = area;
        }
    }
    return gesture;
}

static void draw_no_hand(cv::Mat &image)
{
    const char *message = "Show one hand";
    int baseline = 0;
    cv::Size size = cv::getTextSize(message, cv::FONT_HERSHEY_SIMPLEX,
                                    0.8, 2, &baseline);
    cv::Point origin((image.cols - size.width) / 2,
                     image.rows - size.height);
    cv::rectangle(image,
                  cv::Rect(origin.x - 12, origin.y - size.height - 10,
                           size.width + 24, size.height + 20),
                  cv::Scalar(10, 16, 22), cv::FILLED);
    cv::putText(image, message, origin, cv::FONT_HERSHEY_SIMPLEX, 0.8,
                cv::Scalar(60, 190, 255), 2, cv::LINE_AA);
}

static void draw_live_keypoints(cv::Mat &image, const BoxInfo &hand,
                                const HandKeyPointInfo &result)
{
    if(result.pred.size() < 42U) return;
    const float sx = static_cast<float>(image.cols) / SENSOR_WIDTH;
    const float sy = static_cast<float>(image.rows) / SENSOR_HEIGHT;
    auto point = [&](size_t index) {
        int x = static_cast<int>(result.pred[index * 2] * sx);
        int y = image.rows - 1 -
                static_cast<int>(result.pred[index * 2 + 1] * sy);
        return cv::Point(x, y);
    };

    int x1 = static_cast<int>(hand.x1 * sx);
    int x2 = static_cast<int>(hand.x2 * sx);
    int y1 = image.rows - 1 - static_cast<int>(hand.y2 * sy);
    int y2 = image.rows - 1 - static_cast<int>(hand.y1 * sy);
    cv::rectangle(image, cv::Point(x1, y1), cv::Point(x2, y2),
                  cv::Scalar(80, 220, 255), 3, cv::LINE_AA);

    const cv::Scalar colors[5] = {
        cv::Scalar(0, 90, 255), cv::Scalar(220, 80, 255),
        cv::Scalar(0, 220, 255), cv::Scalar(90, 230, 90),
        cv::Scalar(255, 130, 70),
    };
    for(size_t finger = 0; finger < 5; finger++) {
        size_t start = finger * 4U + 1U;
        cv::line(image, point(0), point(start), colors[finger], 3, cv::LINE_AA);
        for(size_t joint = 0; joint < 3; joint++) {
            cv::line(image, point(start + joint), point(start + joint + 1U),
                     colors[finger], 3, cv::LINE_AA);
        }
    }
    for(size_t i = 0; i < 21U; i++) {
        cv::circle(image, point(i), 4, cv::Scalar(255, 255, 255), cv::FILLED,
                   cv::LINE_AA);
    }
}

static cv::Mat make_live_preview(const uint8_t *frame, int output_w,
                                 int output_h)
{
    cv::Mat image(output_h, output_w, CV_8UC3);
    const size_t plane = static_cast<size_t>(SENSOR_WIDTH) * SENSOR_HEIGHT;

    for(int y = 0; y < output_h; y++) {
        int source_y = SENSOR_HEIGHT - 1 - y * SENSOR_HEIGHT / output_h;
        cv::Vec3b *row = image.ptr<cv::Vec3b>(y);
        for(int x = 0; x < output_w; x++) {
            int source_x = x * SENSOR_WIDTH / output_w;
            size_t offset = static_cast<size_t>(source_y) * SENSOR_WIDTH +
                            static_cast<size_t>(source_x);
            row[x][0] = frame[offset];
            row[x][1] = frame[plane + offset];
            row[x][2] = frame[plane * 2U + offset];
        }
    }
    return image;
}

static int write_rgb565_atomic(const char *path, const cv::Mat &image)
{
    std::string temporary = std::string(path) + ".tmp";
    FILE *fp = std::fopen(temporary.c_str(), "wb");
    if(!fp) return -1;

    for(int y = 0; y < image.rows; y++) {
        const cv::Vec3b *row = image.ptr<cv::Vec3b>(y);
        for(int x = 0; x < image.cols; x++) {
            uint16_t value = static_cast<uint16_t>(
                ((row[x][2] & 0xF8U) << 8) |
                ((row[x][1] & 0xFCU) << 3) |
                (row[x][0] >> 3));
            unsigned char bytes[2] = {
                static_cast<unsigned char>(value & 0xFFU),
                static_cast<unsigned char>(value >> 8),
            };
            if(std::fwrite(bytes, 1, sizeof(bytes), fp) != sizeof(bytes)) {
                std::fclose(fp);
                std::remove(temporary.c_str());
                return -1;
            }
        }
    }
    if(std::fclose(fp) != 0 || std::rename(temporary.c_str(), path) != 0) {
        std::remove(temporary.c_str());
        return -1;
    }
    return 0;
}

static int write_status_atomic(const char *path, unsigned sequence,
                               const std::string &gesture, size_t hands,
                               double fps)
{
    std::string temporary = std::string(path) + ".tmp";
    std::ofstream output(temporary, std::ios::trunc);
    if(!output) return -1;
    output << sequence << " " << gesture << " " << hands << " " << fps << "\n";
    output.close();
    if(!output || std::rename(temporary.c_str(), path) != 0) {
        std::remove(temporary.c_str());
        return -1;
    }
    return 0;
}

static void live_signal_handler(int signal_number)
{
    (void)signal_number;
    live_stop.store(true);
}

static int run_live(const char *det_model, const char *keypoint_model,
                    const char *preview_path, const char *status_path,
                    int preview_w, int preview_h)
{
    struct v4l2_drm_context context;
    int type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
    constexpr unsigned buffer_count = 3;
    unsigned sequence = 0;
    unsigned skipped = 0;
    std::string stable_gesture = "no_hand";
    std::string candidate_gesture;
    unsigned candidate_count = 0;
    auto fps_started = std::chrono::steady_clock::now();

    std::signal(SIGTERM, live_signal_handler);
    std::signal(SIGINT, live_signal_handler);
    std::remove(preview_path);
    std::remove(status_path);

    std::memset(&context, 0, sizeof(context));
    v4l2_drm_default_context(&context);
    context.device = 1;
    context.display = false;
    context.width = SENSOR_WIDTH;
    context.height = SENSOR_HEIGHT;
    context.video_format = v4l2_fourcc('B', 'G', '3', 'P');
    context.buffer_num = buffer_count;
    if(v4l2_drm_setup(&context, 1, nullptr) != 0) {
        std::fprintf(stderr, "live camera setup failed\n");
        return 4;
    }
    if(v4l2_drm_start(&context) != 0) {
        std::fprintf(stderr, "live camera start failed\n");
        v4l2_drm_stop(&context);
        return 4;
    }

    HandDetection detector(det_model, 0.15F, 0.4F,
                           FrameSize{SENSOR_WIDTH, SENSOR_HEIGHT},
                           FrameCHWSize{SENSOR_CHANNEL, SENSOR_HEIGHT,
                                        SENSOR_WIDTH}, 0);
    HandKeypoint keypoints(keypoint_model,
                           FrameCHWSize{SENSOR_CHANNEL, SENSOR_HEIGHT,
                                        SENSOR_WIDTH}, 0);
    std::vector<std::tuple<int, void *>> buffers;
    for(unsigned i = 0; i < buffer_count; i++) {
        buffers.emplace_back(context.buffers[i].fd, context.buffers[i].mmap);
    }
    SensorBufManager sensor(FrameCHWSize{SENSOR_CHANNEL, SENSOR_HEIGHT,
                                         SENSOR_WIDTH}, buffers);

    while(!live_stop.load()) {
        std::memset(&context.vbuffer, 0, sizeof(context.vbuffer));
        context.vbuffer.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
        context.vbuffer.memory = V4L2_MEMORY_MMAP;
        if(v4l2_drm_dump(&context, 1000) != 0) {
            if(errno == EINTR) continue;
            std::fprintf(stderr, "live frame dequeue failed\n");
            break;
        }
        if(context.vbuffer.index >= buffer_count ||
           !context.buffers[context.vbuffer.index].mmap) {
            v4l2_drm_dump_release(&context);
            continue;
        }
        if(skipped++ < 6U) {
            v4l2_drm_dump_release(&context);
            continue;
        }

        runtime_tensor &tensor = sensor.get_buf_for_index(context.vbuffer.index);
        std::vector<BoxInfo> hands;
        std::vector<HandKeyPointInfo> hand_keypoints;
        detector.pre_process(tensor);
        detector.inference();
        detector.post_process(hands);
        for(auto &hand : hands) {
            Bbox bbox = gesture_hand_bbox(hand, SENSOR_WIDTH, SENSOR_HEIGHT);
            HandKeyPointInfo result;
            keypoints.pre_process(tensor, bbox);
            keypoints.inference();
            keypoints.post_process(bbox, result);
            hand_keypoints.push_back(result);
        }

        std::string current = largest_gesture(hands, hand_keypoints);
        if(current == candidate_gesture) {
            candidate_count++;
        } else {
            candidate_gesture = current;
            candidate_count = 1;
        }
        if(candidate_count >= 2U) stable_gesture = candidate_gesture;

        const uint8_t *frame = static_cast<const uint8_t *>(
            context.buffers[context.vbuffer.index].mmap);
        cv::Mat preview = make_live_preview(frame, preview_w, preview_h);
        for(size_t i = 0; i < hands.size() && i < hand_keypoints.size(); i++) {
            draw_live_keypoints(preview, hands[i], hand_keypoints[i]);
        }
        if(hands.empty()) draw_no_hand(preview);

        sequence++;
        auto now = std::chrono::steady_clock::now();
        double seconds = std::chrono::duration<double>(now - fps_started).count();
        double fps = seconds > 0.0 ? sequence / seconds : 0.0;
        if(write_rgb565_atomic(preview_path, preview) == 0) {
            write_status_atomic(status_path, sequence, stable_gesture,
                                hands.size(), fps);
        }
        v4l2_drm_dump_release(&context);
        usleep(100000);
    }

    ioctl(context.video_fd, VIDIOC_STREAMOFF, &type);
    v4l2_drm_stop(&context);
    return 0;
}

static int run_image(const char *det_model, const char *keypoint_model,
                     const char *input_path, const char *output_path,
                     const char *result_path)
{
    cv::Mat image = cv::imread(input_path);
    if(image.empty()) {
        std::fprintf(stderr, "Unable to read input image: %s\n", input_path);
        return 3;
    }

    std::vector<BoxInfo> hands;
    std::vector<HandKeyPointInfo> all_keypoints;
    HandDetection detector(det_model, 0.15F, 0.4F,
                           FrameSize{static_cast<size_t>(image.cols),
                                     static_cast<size_t>(image.rows)}, 0);
    HandKeypoint keypoints(keypoint_model, 0);
    detector.pre_process(image);
    detector.inference();
    detector.post_process(hands);

    for(auto &hand : hands) {
        Bbox bbox = gesture_hand_bbox(hand, image.cols, image.rows);
        HandKeyPointInfo result;
        keypoints.pre_process(image, bbox);
        keypoints.inference();
        keypoints.post_process(bbox, result);
        all_keypoints.push_back(result);
        HandKeypoint::draw_keypoints(image, hand, all_keypoints.back(), true);
    }
    if(hands.empty()) draw_no_hand(image);
    if(!cv::imwrite(output_path, image)) return 4;

    std::ofstream result_file(result_path, std::ios::trunc);
    if(!result_file) return 5;
    result_file << largest_gesture(hands, all_keypoints) << "\n";
    return 0;
}

int main(int argc, char **argv)
{
    if(argc == 8 && std::string(argv[1]) == "--live") {
        int width = std::atoi(argv[6]);
        int height = std::atoi(argv[7]);
        if(width < 160 || height < 120 || width > 1280 || height > 720) {
            std::fprintf(stderr, "Invalid live preview size\n");
            return 2;
        }
        return run_live(argv[2], argv[3], argv[4], argv[5], width, height);
    }
    if(argc == 6) {
        return run_image(argv[1], argv[2], argv[3], argv[4], argv[5]);
    }
    std::fprintf(stderr,
        "Usage: %s DET KEYPOINT INPUT OUTPUT RESULT\n"
        "       %s --live DET KEYPOINT PREVIEW STATUS WIDTH HEIGHT\n",
        argv[0], argv[0]);
    return 2;
}
