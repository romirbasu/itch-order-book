#pragma once
#include <cstddef>
#include <span>
#include <string>

namespace ob::itch {

// Read-only memory map of a whole file (RAII: unmapped in the destructor).
// The OS pages the file in on demand, so a 10 GB ITCH file costs no up-front read.
class MappedFile {
public:
    explicit MappedFile(const std::string& path);  // throws std::system_error
    ~MappedFile();

    MappedFile(const MappedFile&) = delete;
    MappedFile& operator=(const MappedFile&) = delete;

    // TODO(exercise): implement move construction and move assignment (rule of five).
    // The moved-from object must end up empty and safe to destroy, and move assignment must
    // release what `*this` already holds. Then delete these two `= delete`s.
    MappedFile(MappedFile&&) = delete;
    MappedFile& operator=(MappedFile&&) = delete;

    [[nodiscard]] std::span<const std::byte> bytes() const noexcept { return {data_, size_}; }

private:
    void close() noexcept;

    const std::byte* data_ = nullptr;
    std::size_t size_ = 0;
#ifdef _WIN32
    void* file_ = nullptr;     // HANDLE
    void* mapping_ = nullptr;  // HANDLE
#else
    int fd_ = -1;
#endif
};

}  // namespace ob::itch
