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

    // Movable, not copyable: exactly one object owns the mapping. A moved-from object is
    // empty and safe to destroy; move assignment releases what *this held first.
    MappedFile(MappedFile&& other) noexcept;
    MappedFile& operator=(MappedFile&& other) noexcept;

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
