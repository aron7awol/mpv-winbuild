#include <opencv2/core.hpp>
#include <opencv2/video/tracking.hpp>

#include <condition_variable>
#include <cstdint>
#include <cstring>
#include <deque>
#include <mutex>
#include <thread>
#include <vector>

namespace {
struct Job {
    uint64_t first, second;
    int width, height;
    std::vector<uint8_t> previous, current;
    std::vector<float> vectors;
};

class Flow {
public:
    Flow() : worker(&Flow::run, this) {}
    ~Flow() {
        {
            std::lock_guard<std::mutex> lock(mutex);
            stopping = true;
        }
        wake.notify_one();
        worker.join();
    }
    void submit(uint64_t a, uint64_t b, int w, int h, const uint8_t *prev, const uint8_t *cur) {
        size_t n = static_cast<size_t>(w) * h;
        Job job{a,b,w,h,{prev,prev+n},{cur,cur+n},{}};
        {
            std::lock_guard<std::mutex> lock(mutex);
            if (pending.size() == 2) pending.pop_front();
            pending.push_back(std::move(job));
        }
        wake.notify_one();
    }
    bool read(uint64_t a, uint64_t b, int w, int h, float *out) {
        std::lock_guard<std::mutex> lock(mutex);
        for (const Job &job : completed) {
            if (job.first == a && job.second == b && job.width == w && job.height == h) {
                std::memcpy(out,job.vectors.data(),job.vectors.size()*sizeof(*out));
                return true;
            }
        }
        return false;
    }

private:
    std::mutex mutex;
    std::condition_variable wake;
    std::deque<Job> pending, completed;
    bool stopping = false;
    std::thread worker;
    void run() noexcept {
        try {
            auto dis = cv::DISOpticalFlow::create(cv::DISOpticalFlow::PRESET_MEDIUM);
            dis->setFinestScale(0);
            for (;;) {
                Job job{};
                {
                    std::unique_lock<std::mutex> lock(mutex);
                    wake.wait(lock,[this]{return stopping || !pending.empty();});
                    if (stopping) return;
                    job = std::move(pending.front());
                    pending.pop_front();
                }
                cv::Mat a(job.height,job.width,CV_8UC1,job.previous.data());
                cv::Mat b(job.height,job.width,CV_8UC1,job.current.data());
                cv::Mat forward, backward;
                dis->calc(a,b,forward);
                dis->calc(b,a,backward);
                job.vectors.resize(static_cast<size_t>(job.width)*job.height*4);
                cv::Mat out(job.height,job.width,CV_32FC4,job.vectors.data());
                const cv::Mat fields[]{forward, backward};
                cv::merge(fields,2,out);
                std::lock_guard<std::mutex> lock(mutex);
                if (completed.size()==4) completed.pop_front();
                completed.push_back(std::move(job));
            }
        } catch (...) {
            // A missing result leaves the corresponding film frame clean.
        }
    }
};
}

extern "C" __declspec(dllexport) void *motion_flow_create_v1() noexcept {
    try {
        static std::once_flag init;
        std::call_once(init, [] { cv::setNumThreads(4); });
        return new Flow;
    } catch (...) { return nullptr; }
}
extern "C" __declspec(dllexport) void motion_flow_destroy_v1(void *context) noexcept {
    delete static_cast<Flow *>(context);
}
extern "C" __declspec(dllexport) int motion_flow_submit_v1(void *context, uint64_t a, uint64_t b,
        int w, int h, const uint8_t *prev, const uint8_t *cur) noexcept {
    if (!context || !prev || !cur || w<16 || h<16 || w>1024 || h>1024) return 0;
    try { static_cast<Flow *>(context)->submit(a,b,w,h,prev,cur); return 1; }
    catch (...) { return 0; }
}
extern "C" __declspec(dllexport) int motion_flow_read_v1(void *context, uint64_t a, uint64_t b,
        int w, int h, float *out) noexcept {
    if (!context || !out) return 0;
    try { return static_cast<Flow *>(context)->read(a,b,w,h,out); }
    catch (...) { return 0; }
}
