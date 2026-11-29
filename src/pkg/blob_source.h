#pragma once
#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <vector>

namespace fl::pkg {

// Random-access byte source. Packages run to tens of GB, so parsers read
// ranges — never the whole file. Tests use MemoryBlobSource; the CLI uses
// FileBlobSource. (No god file: this is the interface + the two impls.)

class BlobSource {
public:
    virtual ~BlobSource() = default;
    virtual uint64_t Size() const = 0;
    // Reads exactly out.size() bytes at off; false on short/failed read.
    virtual bool ReadAt(uint64_t off, std::span<uint8_t> out) const = 0;

    bool ReadAtVec(uint64_t off, uint64_t len, std::vector<uint8_t>* out) const {
        if (len > Size() || off > Size() - len) return false;
        out->resize(static_cast<size_t>(len));
        return len == 0 || ReadAt(off, *out);
    }
};

class MemoryBlobSource : public BlobSource {
public:
    explicit MemoryBlobSource(std::vector<uint8_t> bytes) : bytes_(std::move(bytes)) {}
    uint64_t Size() const override { return bytes_.size(); }
    bool ReadAt(uint64_t off, std::span<uint8_t> out) const override;

private:
    std::vector<uint8_t> bytes_;
};

class FileBlobSource : public BlobSource {
public:
    ~FileBlobSource() override;
    // Opens read-only. Returns nullptr + *err on failure.
    static std::unique_ptr<FileBlobSource> Open(const std::string& path, std::string* err);
    uint64_t Size() const override { return size_; }
    bool ReadAt(uint64_t off, std::span<uint8_t> out) const override;

private:
    FileBlobSource(void* file, uint64_t size) : file_(file), size_(size) {}
    void* file_ = nullptr;  // FILE* (opaque to keep <cstdio> out of headers)
    uint64_t size_ = 0;
};

}  // namespace fl::pkg
