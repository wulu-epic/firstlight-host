#include "pkg/blob_source.h"

#include <cstdio>
#include <cstring>

namespace fl::pkg {

bool MemoryBlobSource::ReadAt(uint64_t off, std::span<uint8_t> out) const {
    if (out.empty()) return true;
    if (off > bytes_.size() || out.size() > bytes_.size() - off) return false;
    std::memcpy(out.data(), bytes_.data() + off, out.size());
    return true;
}

namespace {
#ifdef _WIN32
int SeekI64(std::FILE* f, int64_t off) { return _fseeki64(f, off, SEEK_SET); }
#else
int SeekI64(std::FILE* f, int64_t off) { return fseeko(f, off, SEEK_SET); }
#endif
}  // namespace

FileBlobSource::~FileBlobSource() {
    if (file_ != nullptr) std::fclose(static_cast<std::FILE*>(file_));
}

std::unique_ptr<FileBlobSource> FileBlobSource::Open(const std::string& path, std::string* err) {
    std::FILE* f = std::fopen(path.c_str(), "rb");
    if (f == nullptr) {
        if (err != nullptr) *err = "cannot open file";
        return nullptr;
    }
    SeekI64(f, 0);
#ifdef _WIN32
    _fseeki64(f, 0, SEEK_END);
    const __int64 size = _ftelli64(f);
#else
    fseeko(f, 0, SEEK_END);
    const int64_t size = ftello(f);
#endif
    if (size < 0) {
        std::fclose(f);
        if (err != nullptr) *err = "cannot determine file size";
        return nullptr;
    }
    return std::unique_ptr<FileBlobSource>(new FileBlobSource(f, static_cast<uint64_t>(size)));
}

bool FileBlobSource::ReadAt(uint64_t off, std::span<uint8_t> out) const {
    if (out.empty()) return true;
    if (off > size_ || out.size() > size_ - off) return false;
    std::FILE* f = static_cast<std::FILE*>(file_);
    if (SeekI64(f, static_cast<int64_t>(off)) != 0) return false;
    return std::fread(out.data(), 1, out.size(), f) == out.size();
}

}  // namespace fl::pkg
