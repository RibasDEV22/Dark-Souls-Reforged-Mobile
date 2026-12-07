#pragma once
#include <condition_variable>
#include <cstdio>
#include <mutex>
#include <string>
#include <thread>
#include <utility>

namespace dsr::hle::nvn {
// One in-flight report plus one replaceable pending snapshot. No renderer pointers,
// GPU resources or live guest state cross the thread boundary.
class AsyncStatusWriter {
    std::mutex mutex_;
    std::condition_variable cv_;
    std::string path_, data_;
    bool pending_ = false, stopping_ = false;
    std::thread worker_;
    void Run() {
        for (;;) {
            std::string path, data;
            {
                std::unique_lock<std::mutex> lock(mutex_);
                cv_.wait(lock, [this] { return pending_ || stopping_; });
                if (!pending_) return;
                path.swap(path_);
                data.swap(data_);
                pending_ = false;
            }
            const std::string tmp = path + ".tmp";
            if (FILE* out = std::fopen(tmp.c_str(), "wb")) {
                const bool written = std::fwrite(data.data(), 1, data.size(), out) == data.size();
                const bool closed = std::fclose(out) == 0;
                if (written && closed && std::rename(tmp.c_str(), path.c_str()) == 0) continue;
                std::remove(tmp.c_str());
            }
        }
    }
public:
    AsyncStatusWriter() = default;
    AsyncStatusWriter(const AsyncStatusWriter&) = delete;
    AsyncStatusWriter& operator=(const AsyncStatusWriter&) = delete;
    ~AsyncStatusWriter() {
        {
            std::lock_guard<std::mutex> lock(mutex_);
            stopping_ = true;
        }
        cv_.notify_one();
        if (worker_.joinable()) worker_.join();
    }
    void Submit(std::string path, std::string data) {
        {
            std::lock_guard<std::mutex> lock(mutex_);
            if (!worker_.joinable()) worker_ = std::thread([this] { Run(); });
            path_ = std::move(path);
            data_ = std::move(data);
            pending_ = true;
        }
        cv_.notify_one();
    }
};
}
