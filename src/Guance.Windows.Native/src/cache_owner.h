#pragma once
#include <cstdint>
#include <filesystem>
#include <random>
#include <string>
#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <fcntl.h>
#include <sys/file.h>
#include <unistd.h>
#endif

namespace guance::rum {
inline std::string cache_owner_id() {
    std::random_device random;
    std::string id;
    for (int i = 0; i < 4; ++i) {
        const auto value = static_cast<uint32_t>(random());
        for (int shift = 28; shift >= 0; shift -= 4) id += "0123456789abcdef"[(value >> shift) & 15];
    }
    return id;
}

// The kernel releases this lock on process death. Do not infer death from elapsed time/PID.
class CacheOwnerLock {
public:
    CacheOwnerLock(const std::filesystem::path& path, bool create) {
#if defined(_WIN32)
        handle_ = CreateFileW(path.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr,
            create ? CREATE_NEW : OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
#else
        handle_ = ::open(path.c_str(), O_RDWR | O_CLOEXEC | (create ? O_CREAT | O_EXCL : 0), 0600);
        if (handle_ >= 0 && ::flock(handle_, LOCK_EX | LOCK_NB) != 0) {
            ::close(handle_);
            handle_ = -1;
        }
#endif
    }
    ~CacheOwnerLock() {
#if defined(_WIN32)
        if (valid()) CloseHandle(handle_);
#else
        if (valid()) ::close(handle_);
#endif
    }
    CacheOwnerLock(const CacheOwnerLock&) = delete;
    CacheOwnerLock& operator=(const CacheOwnerLock&) = delete;
    bool valid() const {
#if defined(_WIN32)
        return handle_ != INVALID_HANDLE_VALUE;
#else
        return handle_ >= 0;
#endif
    }
private:
#if defined(_WIN32)
    HANDLE handle_ = INVALID_HANDLE_VALUE;
#else
    int handle_ = -1;
#endif
};

inline void remove_empty_cache_owner(const std::filesystem::path& directory) {
    std::error_code ec;
    for (const auto* name : {"active", "sending"}) {
        std::filesystem::remove(directory / name, ec);
        if (ec) return;
    }
    std::filesystem::remove(directory / "owner.lock", ec);
    if (!ec) std::filesystem::remove(directory, ec);
}
} // namespace guance::rum
