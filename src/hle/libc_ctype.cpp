#include "hle/libc_ctype.h"

#include "nids/import_registry.h"
#include "nids/nid_derive.h"

namespace fl::hle {
namespace {

// Each table is 258 u16 with the usable window at +1 so that index -1
// (the EOF slot) is valid — the `table + 1` layout the CRT family uses.
struct CTable {
    uint16_t raw[258];
    CTable() : raw{} {}
    const uint16_t* window() const { return raw + 1; }
};

const CTable& LowerTable() {
    static CTable t;
    static bool once = [] {
        for (int i = -1; i < 256; ++i) t.raw[i + 1] = static_cast<uint16_t>(i);
        for (int c = 'A'; c <= 'Z'; ++c) t.raw[c + 1] = static_cast<uint16_t>(c - 'A' + 'a');
        return true;
    }();
    (void)once;
    return t;
}

const CTable& UpperTable() {
    static CTable t;
    static bool once = [] {
        for (int i = -1; i < 256; ++i) t.raw[i + 1] = static_cast<uint16_t>(i);
        for (int c = 'a'; c <= 'z'; ++c) t.raw[c + 1] = static_cast<uint16_t>(c - 'a' + 'A');
        return true;
    }();
    (void)once;
    return t;
}

uint16_t ClassBits(uint32_t c) {
    if (c > 255) return 0;
    const int ch = static_cast<int>(c);
    uint16_t bits = 0;
    if (ch >= 'A' && ch <= 'Z') bits |= kCtypeUpper | kCtypeAlpha | kCtypeHex;
    if (ch >= 'a' && ch <= 'z') bits |= kCtypeLower | kCtypeAlpha | kCtypeHex;
    if (ch >= '0' && ch <= '9') bits |= kCtypeDigit | kCtypeHex;
    if (ch == ' ' || ch == '\t') bits |= kCtypeSpace | kCtypeBlank;
    if (ch == '\n' || ch == '\r' || ch == '\v' || ch == '\f') bits |= kCtypeSpace;
    if (ch < 32 || ch == 127) bits |= kCtypeControl;
    if (bits == 0 && ch >= 33 && ch < 127) bits |= kCtypePunct;
    return bits;
}

const CTable& CTypeTable() {
    static CTable t;
    static bool once = [] {
        for (int i = -1; i < 256; ++i) t.raw[i + 1] = ClassBits(static_cast<uint32_t>(i));
        return true;
    }();
    (void)once;
    return t;
}

const uint16_t* FL_SYSV_ABI StubGetpctype() { return Getpctype(); }
const uint16_t* FL_SYSV_ABI StubGetptolower() { return Getptolower(); }
const uint16_t* FL_SYSV_ABI StubGetptoupper() { return Getptoupper(); }
int32_t FL_SYSV_ABI StubIswctype(uint32_t ch, uint16_t desc) { return Iswctype(ch, desc); }

}  // namespace

const uint16_t* Getpctype() { return CTypeTable().window(); }
const uint16_t* Getptolower() { return LowerTable().window(); }
const uint16_t* Getptoupper() { return UpperTable().window(); }

int32_t Iswctype(uint32_t ch, uint16_t desc) {
    return (ClassBits(ch) & desc) != 0 ? 1 : 0;
}

void InstallLibcCtype(fl::nids::Registry* reg) {
    const char* mod = "libc";
    const char* lib = "libc";
    auto r = [reg, mod, lib](const char* name, void* fn) {
        reg->RegisterFn({mod, lib, nids::NidValue(name)},
                        reinterpret_cast<nids::StubFn>(fn));
    };
    r("_Getpctype", reinterpret_cast<void*>(&StubGetpctype));
    r("_Getptolower", reinterpret_cast<void*>(&StubGetptolower));
    r("_Getptoupper", reinterpret_cast<void*>(&StubGetptoupper));
    r("_Iswctype", reinterpret_cast<void*>(&StubIswctype));
}

}  // namespace fl::hle
