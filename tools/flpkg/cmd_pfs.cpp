#include "cmd_pfs.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

#include "base/log.h"
#include "cmd_extract.h"
#include "cmd_ls.h"
#include "pkg/blob_source.h"
#include "pkg/ekpfs.h"
#include "pkg/pkg_file.h"
#include "pfs/pfs_image.h"

namespace fl::tool {
namespace {

std::string Hex(const std::vector<uint8_t>& v) {
    static const char* h = "0123456789abcdef";
    std::string out;
    for (uint8_t b : v) {
        out.push_back(h[b >> 4]);
        out.push_back(h[b & 15]);
    }
    return out;
}

struct PfsCtx {
    std::unique_ptr<fl::pkg::FileBlobSource> src;
    fl::pkg::Header header;
    std::vector<fl::pkg::Entry> entries;
    uint64_t imageOff = 0;
    uint64_t imageBytes = 0;
    fl::pfs::PfsSuperblock sb;
    std::vector<uint8_t> seed;
    std::vector<uint8_t> ekpfs;
};

// Verified chain (Pkg.cs GetEkpfs, docs/formats.md): ENTRY_KEYS (0x10)
// wraps dk3 under the homebrew PkgDerivedKey3Keyset; the IMAGE_KEY (0x20)
// data sits under SHA256(meta||dk3)-keyed AES-CBC; the FakeMountImageKeyset
// RSA layer yields the EKPFS. Both derived-key digests are verified.
bool Load(const std::string& pkgPath, PfsCtx* ctx, const char* err[]) {
    std::string errStr;
    ctx->src = fl::pkg::FileBlobSource::Open(pkgPath, &errStr);
    if (!ctx->src) {
        *err = errStr.c_str();
        return false;
    }
    if (!fl::pkg::ParsePkg(*ctx->src, &ctx->header, &ctx->entries, &errStr)) {
        *err = "PKG parse failed";
        return false;
    }
    ctx->imageOff = ctx->header.bodyOffset + ctx->header.bodySize;
    if (ctx->imageOff + 0x400 > ctx->src->Size()) {
        *err = "no PFS image trailer";
        return false;
    }
    ctx->imageBytes = ctx->src->Size() - ctx->imageOff;

    std::vector<uint8_t> head(512);
    if (!ctx->src->ReadAt(ctx->imageOff, head)) {
        *err = "superblock read failed";
        return false;
    }
    if (!fl::pfs::ParseSuperblock(head, &ctx->sb, &errStr)) {
        *err = "superblock parse failed";
        return false;
    }
    ctx->seed.resize(16);
    if (!ctx->src->ReadAt(ctx->imageOff + 0x370, ctx->seed)) {
        *err = "seed read failed";
        return false;
    }

    std::vector<uint8_t> entryKeys;
    std::vector<uint8_t> imageKeyData;
    std::vector<uint8_t> meta(32, 0);
    size_t tableIdx = 0;
    for (const auto& e : ctx->entries) {
        if (e.id == fl::pkg::kEntryIdEntryKeys) {
            if (!fl::pkg::ReadEntry(*ctx->src, e, &entryKeys, &errStr)) {
                *err = "entry keys unreadable";
                return false;
            }
        } else if (e.id == fl::pkg::kEntryIdImageKey) {
            if (!fl::pkg::ReadEntry(*ctx->src, e, &imageKeyData, &errStr)) {
                *err = "image key unreadable";
                return false;
            }
            // Read the RAW 32-byte meta record from the entry table — the
            // recovery chain hashes exactly these bytes (Pkg.cs GetEkpfs).
            const uint64_t metaOff = ctx->header.tableOffset + tableIdx * 0x20;
            if (!ctx->src->ReadAt(metaOff, meta)) {
                *err = "image key meta record unreadable";
                return false;
            }
        }
        ++tableIdx;
    }
    if (entryKeys.size() != 2048 || imageKeyData.size() != 256) {
        *err = "ENTRY_KEYS or IMAGE_KEY entry missing/wrong size";
        return false;
    }
    ctx->ekpfs = fl::pkg::RecoverEkpfs(entryKeys, meta, imageKeyData, err);
    return ctx->ekpfs.size() == 32;
}

int ProbeMatrix(PfsCtx& ctx) {
    // Only the superblock newCrypt flag remains as a knob (PFS flags bit 61);
    // everything else in the chain is source-verified. Try both.
    const uint64_t probeBytes = std::min<uint64_t>(ctx.imageBytes, 8u << 20);
    for (bool newCrypt : {false, true}) {
        fl::pkg::PfsKeys keys = fl::pkg::DerivePfsKeys(ctx.ekpfs, ctx.seed, newCrypt);
        fl::pfs::DecryptOptions opts;
        opts.maxBytes = probeBytes;
        FILE* tmp = std::tmpfile();
        std::string err;
        fl::pfs::DecryptImageTo(*ctx.src, ctx.imageOff, ctx.imageBytes, ctx.sb, keys, opts,
                                tmp, &err);
        std::rewind(tmp);
        std::vector<uint8_t> probe(probeBytes);
        const size_t got = std::fread(probe.data(), 1, probe.size(), tmp);
        std::fclose(tmp);
        fl::pkg::MemoryBlobSource probeSrc(
            std::vector<uint8_t>(probe.begin(), probe.begin() + got));
        const uint64_t hit = fl::pfs::ScanMagic(probeSrc, 0, got, std::string_view("PFSC", 4));
        if (hit != UINT64_MAX) {
            FL_LOG("MATCH newCrypt=%d pfscOff=0x%llx", newCrypt ? 1 : 0,
                   static_cast<unsigned long long>(hit));
            return 0;
        }
    }
    FL_LOG("no PFSC magic under either derivation (first 8 MiB)");
    return 1;
}

int DecryptFull(PfsCtx& ctx, const std::string& outPath, bool newCrypt) {
    fl::pkg::PfsKeys keys = fl::pkg::DerivePfsKeys(ctx.ekpfs, ctx.seed, newCrypt);
    fl::pfs::DecryptOptions opts;
    FILE* out = std::fopen(outPath.c_str(), "wb");
    if (!out) {
        FL_LOG("cannot open output %s", outPath.c_str());
        return 1;
    }
    std::string err;
    const uint64_t written = fl::pfs::DecryptImageTo(*ctx.src, ctx.imageOff, ctx.imageBytes,
                                                     ctx.sb, keys, opts, out, &err);
    std::fclose(out);
    if (written == 0) {
        FL_LOG("decrypt failed: %s", err.c_str());
        return 1;
    }
    FL_LOG("wrote %llu bytes to %s", static_cast<unsigned long long>(written),
           outPath.c_str());
    return 0;
}

}  // namespace

int CmdPfs(int argc, char** argv) {
    if (argc < 3) {
        std::printf("usage: flpkg pfs probe <pkg>\n"
                    "       flpkg pfs decrypt <pkg> <out> [--new-crypt]\n"
                    "       flpkg pfs extract <image.dec> <outDir> [--file <path>]\n"
                    "       flpkg pfs ls <image.dec> [path]\n");
        return 2;
    }
    const std::string mode = argv[1];
    if (mode == "extract" && argc >= 4) {
        // Takes a decrypted image, not a pkg — dispatch before PKG Load.
        return CmdExtract(argc - 1, argv + 1);
    }
    if (mode == "ls" && argc >= 3) {
        // Same contract as extract: decrypted image, not a pkg.
        return CmdLs(argc - 1, argv + 1);
    }
    PfsCtx ctx;
    const char* err = "";
    if (!Load(argv[2], &ctx, &err)) {
        FL_LOG("load failed: %s", err);
        return 1;
    }
    FL_LOG("image off=0x%llx bytes=%llu block=0x%x mode=0x%x inodes=%llu",
           static_cast<unsigned long long>(ctx.imageOff),
           static_cast<unsigned long long>(ctx.imageBytes), ctx.sb.blockSize, ctx.sb.mode,
           static_cast<unsigned long long>(ctx.sb.inodeCount));
    FL_LOG("seed=%s", Hex(ctx.seed).c_str());
    FL_LOG("ekpfs=%s", Hex(ctx.ekpfs).c_str());

    if (mode == "probe") return ProbeMatrix(ctx);
    if (mode == "decrypt" && argc >= 4) {
        bool newCrypt = false;
        for (int i = 4; i < argc; ++i) {
            if (std::strcmp(argv[i], "--new-crypt") == 0) newCrypt = true;
        }
        return DecryptFull(ctx, argv[3], newCrypt);
    }
    std::printf("unknown pfs subcommand\n");
    return 2;
}

}  // namespace fl::tool
