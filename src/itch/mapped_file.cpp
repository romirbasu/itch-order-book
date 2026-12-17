#include "itch/mapped_file.hpp"

#include <system_error>
#include <utility>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

#include <cerrno>
#endif

namespace ob::itch {

#ifdef _WIN32

MappedFile::MappedFile(const std::string& path) {
    // The destructor doesn't run if the constructor throws, so clean up before throwing.
    auto fail = [&](const char* what) {
        const DWORD err = GetLastError();
        close();
        throw std::system_error(static_cast<int>(err), std::system_category(),
                                std::string(what) + " " + path);
    };

    HANDLE f = CreateFileA(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING,
                           FILE_ATTRIBUTE_NORMAL | FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
    if (f == INVALID_HANDLE_VALUE) fail("open");
    file_ = f;

    LARGE_INTEGER sz{};
    if (!GetFileSizeEx(f, &sz)) fail("GetFileSizeEx");
    size_ = static_cast<std::size_t>(sz.QuadPart);
    if (size_ == 0) return;  // an empty file can't be mapped; bytes() is just empty

    HANDLE m = CreateFileMappingA(f, nullptr, PAGE_READONLY, 0, 0, nullptr);
    if (m == nullptr) fail("CreateFileMapping");
    mapping_ = m;

    void* view = MapViewOfFile(m, FILE_MAP_READ, 0, 0, 0);
    if (view == nullptr) fail("MapViewOfFile");
    data_ = static_cast<const std::byte*>(view);
}

void MappedFile::close() noexcept {
    if (data_ != nullptr) UnmapViewOfFile(data_);
    if (mapping_ != nullptr) CloseHandle(mapping_);
    if (file_ != nullptr) CloseHandle(file_);
    data_ = nullptr;
    mapping_ = nullptr;
    file_ = nullptr;
    size_ = 0;
}

#else

MappedFile::MappedFile(const std::string& path) {
    auto fail = [&](const char* what) {
        const int err = errno;
        close();
        throw std::system_error(err, std::generic_category(), std::string(what) + " " + path);
    };

    fd_ = ::open(path.c_str(), O_RDONLY);
    if (fd_ < 0) fail("open");

    struct stat st {};
    if (::fstat(fd_, &st) != 0) fail("fstat");
    size_ = static_cast<std::size_t>(st.st_size);
    if (size_ == 0) return;

    void* view = ::mmap(nullptr, size_, PROT_READ, MAP_PRIVATE, fd_, 0);
    if (view == MAP_FAILED) fail("mmap");
    data_ = static_cast<const std::byte*>(view);
    // Hint the kernel to read ahead aggressively. Phase 6 experiment: MAP_POPULATE, or
    // huge pages, to take page faults out of the measured loop.
    ::madvise(view, size_, MADV_SEQUENTIAL);
}

void MappedFile::close() noexcept {
    if (data_ != nullptr) ::munmap(const_cast<std::byte*>(data_), size_);
    if (fd_ >= 0) ::close(fd_);
    data_ = nullptr;
    size_ = 0;
    fd_ = -1;
}

#endif

MappedFile::~MappedFile() { close(); }

MappedFile::MappedFile(MappedFile&& other) noexcept
    : data_(std::exchange(other.data_, nullptr)),
      size_(std::exchange(other.size_, 0))
#ifdef _WIN32
      ,
      file_(std::exchange(other.file_, nullptr)),
      mapping_(std::exchange(other.mapping_, nullptr))
#else
      ,
      fd_(std::exchange(other.fd_, -1))
#endif
{
}

MappedFile& MappedFile::operator=(MappedFile&& other) noexcept {
    if (this != &other) {
        close();
        data_ = std::exchange(other.data_, nullptr);
        size_ = std::exchange(other.size_, 0);
#ifdef _WIN32
        file_ = std::exchange(other.file_, nullptr);
        mapping_ = std::exchange(other.mapping_, nullptr);
#else
        fd_ = std::exchange(other.fd_, -1);
#endif
    }
    return *this;
}

}  // namespace ob::itch
