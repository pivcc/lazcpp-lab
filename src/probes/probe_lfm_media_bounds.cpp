// Generic rule-based .lfm embedded-media boundary & truncation anomaly probe.
// Dynamically synthesizes minimal PNG/BMP/ICO/GIF payloads in memory (no raw
// malformed binary fixtures committed), wraps them in valid text .lfm TImage
// Picture.Data payloads, and executes each case in an isolated child process
// with timeout, fault classification, and repeat non-determinism heuristics
// (repeat checks run on CaseKind::Trunc cases).

#include "lazcpp.hpp"

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <climits>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

#ifdef _WIN32
#  ifndef NOMINMAX
#    define NOMINMAX
#  endif
#  include <windows.h>
#else
#  include <fcntl.h>
#  include <poll.h>
#  include <signal.h>
#  include <sys/types.h>
#  include <sys/wait.h>
#  include <unistd.h>
#  ifdef __APPLE__
#    include <mach-o/dyld.h>
#  endif
#endif

namespace {

using Bytes = std::vector<uint8_t>;
constexpr size_t kMaxOutputBytes = 64u * 1024u;

void pushU8(Bytes &b, uint8_t v) { b.push_back(v); }
void pushU16LE(Bytes &b, uint16_t v) {
    b.push_back(static_cast<uint8_t>(v & 0xFFu));
    b.push_back(static_cast<uint8_t>((v >> 8) & 0xFFu));
}
void pushU32LE(Bytes &b, uint32_t v) {
    b.push_back(static_cast<uint8_t>(v & 0xFFu));
    b.push_back(static_cast<uint8_t>((v >> 8) & 0xFFu));
    b.push_back(static_cast<uint8_t>((v >> 16) & 0xFFu));
    b.push_back(static_cast<uint8_t>((v >> 24) & 0xFFu));
}
void pushU32BE(Bytes &b, uint32_t v) {
    b.push_back(static_cast<uint8_t>((v >> 24) & 0xFFu));
    b.push_back(static_cast<uint8_t>((v >> 16) & 0xFFu));
    b.push_back(static_cast<uint8_t>((v >> 8) & 0xFFu));
    b.push_back(static_cast<uint8_t>(v & 0xFFu));
}

uint32_t crc32(const uint8_t *data, size_t len) {
    uint32_t crc = 0xFFFFFFFFu;
    for (size_t i = 0; i < len; ++i) {
        crc ^= data[i];
        for (int k = 0; k < 8; ++k) {
            crc = (crc & 1u) ? ((crc >> 1) ^ 0xEDB88320u) : (crc >> 1);
        }
    }
    return crc ^ 0xFFFFFFFFu;
}

uint32_t adler32(const uint8_t *data, size_t len) {
    uint32_t s1 = 1u;
    uint32_t s2 = 0u;
    for (size_t i = 0; i < len; ++i) {
        s1 = (s1 + data[i]) % 65521u;
        s2 = (s2 + s1) % 65521u;
    }
    return (s2 << 16) | s1;
}

Bytes makeZlibStored(const Bytes &raw) {
    if (raw.size() > 65535u) {
        throw std::length_error("makeZlibStored payload exceeds 65535 bytes");
    }
    // Minimal RFC 1950 zlib stream with a single uncompressed deflate block.
    Bytes z;
    pushU8(z, 0x78); // CMF: deflate, 32K window
    pushU8(z, 0x01); // FLG: no dict, check bits valid (0x7801 % 31 == 0)
    const uint16_t len = static_cast<uint16_t>(raw.size());
    const uint16_t nlen = static_cast<uint16_t>(~len);
    pushU8(z, 0x01); // BFINAL=1, BTYPE=00 (stored)
    pushU16LE(z, len);
    pushU16LE(z, nlen);
    z.insert(z.end(), raw.begin(), raw.end());
    pushU32BE(z, adler32(raw.data(), raw.size()));
    return z;
}

void pushPngChunk(Bytes &out, const char type[4], const Bytes &payload) {
    if (payload.size() > 0x7FFFFFFFu) {
        throw std::length_error("pushPngChunk payload exceeds PNG chunk limit");
    }
    pushU32BE(out, static_cast<uint32_t>(payload.size()));
    const size_t crcStart = out.size();
    for (int i = 0; i < 4; ++i) pushU8(out, static_cast<uint8_t>(type[i]));
    out.insert(out.end(), payload.begin(), payload.end());
    const uint32_t c = crc32(out.data() + crcStart, out.size() - crcStart);
    pushU32BE(out, c);
}

Bytes makePng(uint32_t w, uint32_t h, uint8_t bitDepth, uint8_t colorType, const Bytes &scanBytes) {
    Bytes out = {0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A};
    Bytes ihdr;
    pushU32BE(ihdr, w);
    pushU32BE(ihdr, h);
    pushU8(ihdr, bitDepth);
    pushU8(ihdr, colorType);
    pushU8(ihdr, 0); // compression
    pushU8(ihdr, 0); // filter
    pushU8(ihdr, 0); // interlace
    pushPngChunk(out, "IHDR", ihdr);
    if (colorType == 3) {
        Bytes plte = {0xFF, 0x00, 0x00, 0x00, 0x00, 0x00};
        pushPngChunk(out, "PLTE", plte);
    }
    Bytes z = makeZlibStored(scanBytes);
    pushPngChunk(out, "IDAT", z);
    pushPngChunk(out, "IEND", Bytes{});
    return out;
}

Bytes makeBmp(uint32_t w, uint32_t h, uint16_t bpp, uint32_t compression,
              uint32_t dibHeaderSize, uint32_t maskR, uint32_t maskG, uint32_t maskB,
              uint32_t maskA, const Bytes &pixels) {
    if (pixels.size() > 0x10000000u) {
        throw std::length_error("makeBmp pixels exceed probe limit");
    }
    Bytes out;
    const bool hasInlineMasks = (dibHeaderSize == 40u && compression == 3u);
    const bool hasV4Masks = (dibHeaderSize >= 108u);
    const uint32_t offBits = 14u + dibHeaderSize + (hasInlineMasks ? 12u : 0u);
    const uint32_t fileSize = offBits + static_cast<uint32_t>(pixels.size());
    pushU8(out, 'B');
    pushU8(out, 'M');
    pushU32LE(out, fileSize);
    pushU32LE(out, 0);
    pushU32LE(out, offBits);

    pushU32LE(out, dibHeaderSize);
    pushU32LE(out, w);
    pushU32LE(out, h);
    pushU16LE(out, 1);
    pushU16LE(out, bpp);
    pushU32LE(out, compression);
    pushU32LE(out, static_cast<uint32_t>(pixels.size()));
    pushU32LE(out, 0);
    pushU32LE(out, 0);
    pushU32LE(out, 0);
    pushU32LE(out, 0);

    if (hasV4Masks) {
        pushU32LE(out, maskR);
        pushU32LE(out, maskG);
        pushU32LE(out, maskB);
        pushU32LE(out, maskA);
        while (out.size() < 14u + dibHeaderSize) pushU8(out, 0);
    } else if (hasInlineMasks) {
        pushU32LE(out, maskR);
        pushU32LE(out, maskG);
        pushU32LE(out, maskB);
    }
    out.insert(out.end(), pixels.begin(), pixels.end());
    return out;
}

Bytes makeIco(uint16_t count, uint8_t iw, uint8_t ih, uint16_t bpp,
              uint32_t bytesInRes, uint32_t imageOffset, const Bytes &imgData) {
    Bytes out;
    pushU16LE(out, 0);     // reserved
    pushU16LE(out, 1);     // type = icon
    pushU16LE(out, count); // count
    if (count > 0) {
        pushU8(out, iw);
        pushU8(out, ih);
        pushU8(out, 0); // colors
        pushU8(out, 0); // reserved
        pushU16LE(out, 1);
        pushU16LE(out, bpp);
        pushU32LE(out, bytesInRes);
        pushU32LE(out, imageOffset);
    }
    out.insert(out.end(), imgData.begin(), imgData.end());
    return out;
}

Bytes makeMinimalValidIco() {
    // 1x1 32bpp DIB payload (height doubled = 2 for XOR+AND masks)
    Bytes dib;
    pushU32LE(dib, 40);
    pushU32LE(dib, 1);
    pushU32LE(dib, 2);
    pushU16LE(dib, 1);
    pushU16LE(dib, 32);
    pushU32LE(dib, 0);
    pushU32LE(dib, 8);
    pushU32LE(dib, 0);
    pushU32LE(dib, 0);
    pushU32LE(dib, 0);
    pushU32LE(dib, 0);
    pushU8(dib, 0); pushU8(dib, 0); pushU8(dib, 255); pushU8(dib, 255);
    pushU32LE(dib, 0);
    return makeIco(1, 1, 1, 32, static_cast<uint32_t>(dib.size()), 22u, dib);
}

Bytes makeGif(uint16_t w, uint16_t h) {
    Bytes out = {'G', 'I', 'F', '8', '9', 'a'};
    pushU16LE(out, w);
    pushU16LE(out, h);
    pushU8(out, 0x80); // GCT flag, 2 colors
    pushU8(out, 0x00);
    pushU8(out, 0x00);
    out.insert(out.end(), {0xFF, 0x00, 0x00, 0x00, 0x00, 0x00});
    pushU8(out, 0x2C);
    pushU16LE(out, 0);
    pushU16LE(out, 0);
    pushU16LE(out, w);
    pushU16LE(out, h);
    pushU8(out, 0x00);
    out.insert(out.end(), {0x02, 0x02, 0x44, 0x01, 0x00, 0x3B});
    return out;
}

std::string buildLfmWithPictureData(const std::string &graphicClass, const Bytes &payload) {
    if (graphicClass.size() > 255u || payload.size() > 0x10000000u) {
        throw std::length_error("buildLfmWithPictureData input exceeds ShortString/size limits");
    }
    Bytes data;
    data.push_back(static_cast<uint8_t>(graphicClass.size()));
    data.insert(data.end(), graphicClass.begin(), graphicClass.end());
    pushU32LE(data, static_cast<uint32_t>(payload.size()));
    data.insert(data.end(), payload.begin(), payload.end());

    static const char kHex[] = "0123456789ABCDEF";
    std::ostringstream oss;
    oss << "object ProbeForm: TForm\n"
        << "  Left = -2000\n"
        << "  Top = -2000\n"
        << "  Width = 64\n"
        << "  Height = 64\n"
        << "  object ProbeImg: TImage\n"
        << "    Left = 0\n"
        << "    Top = 0\n"
        << "    Width = 32\n"
        << "    Height = 32\n"
        << "    Picture.Data = {\n      ";
    for (size_t i = 0; i < data.size(); ++i) {
        const uint8_t b = data[i];
        oss << kHex[(b >> 4) & 0x0Fu] << kHex[b & 0x0Fu];
        if ((i + 1) % 32 == 0 && i + 1 < data.size()) {
            oss << "\n      ";
        }
    }
    oss << "\n    }\n"
        << "  end\n"
        << "end\n";
    return oss.str();
}

enum class CaseKind {
    Control,
    Wrap,
    MaskExtreme,
    Trunc,
};

struct ProbeCase {
    std::string id;
    std::string graphicClass;
    CaseKind kind;
    Bytes payload;
};

// Returns false when unit <= 1 (cannot wrap 32-bit multiplication without exceeding UINT32_MAX).
bool tryWrapEdgeU32(uint32_t unit, uint32_t &outEdge) {
    if (unit <= 1u) return false;
    const uint64_t edge = (0x100000000ULL / static_cast<uint64_t>(unit)) + 1ULL;
    if (edge > 0xFFFFFFFFULL) return false;
    outEdge = static_cast<uint32_t>(edge);
    return true;
}

std::vector<ProbeCase> generateCases() {
    std::vector<ProbeCase> cases;

    // Valid controls (verify .lfm Picture.Data framing itself works).
    const Bytes validPng = makePng(1, 1, 16, 6, Bytes{0, 0xFF, 0xFF, 0, 0, 0, 0, 0xFF, 0xFF});
    const Bytes validBmp = makeBmp(1, 1, 32, 0, 40, 0, 0, 0, 0, Bytes{0, 0, 0xFF, 0xFF});
    const Bytes validIco = makeMinimalValidIco();
    const Bytes validGif = makeGif(1, 1);

    cases.push_back({"control/png_1x1_rgba16", "TPortableNetworkGraphic", CaseKind::Control, validPng});
    cases.push_back({"control/bmp_1x1_32", "TBitmap", CaseKind::Control, validBmp});
    cases.push_back({"control/ico_1x1_32", "TIcon", CaseKind::Control, validIco});
    cases.push_back({"control/gif_1x1", "TGIFImage", CaseKind::Control, validGif});

    // Rule 1: Generic 32/64-bit integer-wrap dimension matrix for PNG.
    struct PngFmt { uint8_t bd; uint8_t ct; uint32_t channels; const char *tag; };
    const PngFmt pngFmts[] = {
        {16, 6, 4, "rgba16"},
        {8,  6, 4, "rgba8"},
        {16, 2, 3, "rgb16"},
        {8,  2, 3, "rgb8"},
        {16, 4, 2, "ga16"},
        {16, 0, 1, "g16"},
        {8,  3, 1, "idx8"},
    };
    for (const auto &f : pngFmts) {
        const uint32_t byteWidth = f.channels * (f.bd >= 16 ? 2u : 1u);
        const Bytes dummyRow(1 + byteWidth, 0);
        uint32_t wByteWrap = 0;
        uint32_t wBitWrap = 0;
        if (tryWrapEdgeU32(byteWidth, wByteWrap)) {
            cases.push_back({std::string("wrap/png_") + f.tag + "_w_bytewrap",
                             "TPortableNetworkGraphic", CaseKind::Wrap,
                             makePng(wByteWrap, 1, f.bd, f.ct, dummyRow)});
        }
        if (tryWrapEdgeU32(byteWidth * 8u, wBitWrap) && wBitWrap != wByteWrap) {
            cases.push_back({std::string("wrap/png_") + f.tag + "_w_bitwrap",
                             "TPortableNetworkGraphic", CaseKind::Wrap,
                             makePng(wBitWrap, 1, f.bd, f.ct, dummyRow)});
        }
    }
    cases.push_back({"wrap/png_rgba8_qword_wh", "TPortableNetworkGraphic", CaseKind::Wrap,
                     makePng(0x20000000u, 0x40000000u, 8, 6, Bytes(5, 0))});
    cases.push_back({"wrap/png_rgba16_w_intmax", "TPortableNetworkGraphic", CaseKind::Wrap,
                     makePng(0x7FFFFFFFu, 1, 16, 6, Bytes(9, 0))});

    // Rule 2: Generic 32/64-bit integer-wrap & extreme-header matrix for BMP.
    const uint16_t bmpBpps[] = {32, 24, 16, 8, 4, 1};
    for (uint16_t bpp : bmpBpps) {
        const uint32_t bytePerPx = std::max<uint32_t>(1u, (bpp + 7u) / 8u);
        uint32_t wBitWrap = 0;
        uint32_t wByteWrap = 0;
        if (tryWrapEdgeU32(bpp, wBitWrap)) {
            cases.push_back({"wrap/bmp_" + std::to_string(bpp) + "bpp_w_bitwrap",
                             "TBitmap", CaseKind::Wrap,
                             makeBmp(wBitWrap, 1, bpp, 0, 40, 0, 0, 0, 0, Bytes(4, 0))});
        }
        if (bpp >= 8 && tryWrapEdgeU32(bytePerPx, wByteWrap) && wByteWrap != wBitWrap) {
            cases.push_back({"wrap/bmp_" + std::to_string(bpp) + "bpp_w_bytewrap",
                             "TBitmap", CaseKind::Wrap,
                             makeBmp(wByteWrap, 1, bpp, 0, 40, 0, 0, 0, 0, Bytes(4, 0))});
        }
    }
    cases.push_back({"wrap/bmp_32bpp_qword_wh", "TBitmap", CaseKind::Wrap,
                     makeBmp(0x20000000u, 0x40000000u, 32, 0, 40, 0, 0, 0, 0, Bytes(4, 0))});
    cases.push_back({"wrap/bmp_32bpp_neg_intmin_h", "TBitmap", CaseKind::Wrap,
                     makeBmp(1, 0x80000000u, 32, 0, 40, 0, 0, 0, 0, Bytes(4, 0))});
    cases.push_back({"wrap/bmp_32bpp_w_intmax", "TBitmap", CaseKind::Wrap,
                     makeBmp(0x7FFFFFFFu, 1, 32, 0, 40, 0, 0, 0, 0, Bytes(4, 0))});

    // Rule 3: BI_BITFIELDS mask extremes (full-mask / zero-mask).
    cases.push_back({"mask/bmp_bf_v3_fullmask_r", "TBitmap", CaseKind::MaskExtreme,
                     makeBmp(1, 1, 32, 3, 40, 0xFFFFFFFFu, 0x0000FF00u, 0x000000FFu, 0, Bytes{0, 0, 0x01, 0})});
    cases.push_back({"mask/bmp_bf_v4_fullmask_a", "TBitmap", CaseKind::MaskExtreme,
                     makeBmp(1, 1, 32, 3, 108, 0x00FF0000u, 0x0000FF00u, 0x000000FFu, 0xFFFFFFFFu, Bytes{0, 0, 0x01, 0})});
    cases.push_back({"mask/bmp_bf_v3_zeromasks", "TBitmap", CaseKind::MaskExtreme,
                     makeBmp(1, 1, 32, 3, 40, 0, 0, 0, 0, Bytes{0, 0, 0x01, 0})});

    // Rule 4: Extreme ICO directory entries.
    cases.push_back({"wrap/ico_count_max", "TIcon", CaseKind::Wrap,
                     makeIco(0xFFFFu, 1, 1, 32, 4, 22, Bytes{0, 0, 0, 0})});
    cases.push_back({"wrap/ico_offset_max", "TIcon", CaseKind::Wrap,
                     makeIco(1, 1, 1, 32, 40, 0xFFFFFF00u, Bytes(40, 0))});

    // Rule 5: Progressive non-empty header truncation sweep on minimal valid containers.
    // 0-byte streams are excluded because LCL treats empty TGraphic streams as valid clears.
    struct TruncSrc { const char *name; const char *cls; const Bytes *buf; };
    const TruncSrc srcs[] = {
        {"png", "TPortableNetworkGraphic", &validPng},
        {"bmp", "TBitmap", &validBmp},
        {"ico", "TIcon", &validIco},
        {"gif", "TGIFImage", &validGif},
    };
    const size_t cutPoints[] = {1, 2, 4, 6, 8, 12, 14, 16, 20, 22, 24, 26, 30, 34, 40, 54};
    for (const auto &src : srcs) {
        for (size_t cut : cutPoints) {
            if (cut >= src.buf->size()) continue;
            Bytes prefix(src.buf->begin(), src.buf->begin() + static_cast<std::ptrdiff_t>(cut));
            cases.push_back({std::string("trunc/") + src.name + "_" + std::to_string(cut) + "b",
                             src.cls, CaseKind::Trunc, std::move(prefix)});
        }
    }

    return cases;
}

bool containsCaseInsensitive(const std::string &haystack, const char *needle) {
    if (!needle || !*needle) return true;
    std::string h = haystack;
    std::string n = needle;
    std::transform(h.begin(), h.end(), h.begin(), [](unsigned char c) {
        return static_cast<char>(c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c);
    });
    std::transform(n.begin(), n.end(), n.begin(), [](unsigned char c) {
        return static_cast<char>(c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c);
    });
    return h.find(n) != std::string::npos;
}

enum class FaultClass {
    None,
    OomSafe,
    ArithOrRange,
    MemoryFault,
};

FaultClass classifyErrorMessage(const std::string &msg) {
    if (containsCaseInsensitive(msg, "access violation") ||
        containsCaseInsensitive(msg, "invalid pointer") ||
        containsCaseInsensitive(msg, "sigsegv") ||
        containsCaseInsensitive(msg, "sigbus") ||
        containsCaseInsensitive(msg, "sigabrt") ||
        containsCaseInsensitive(msg, "stack overflow")) {
        return FaultClass::MemoryFault;
    }
    if (containsCaseInsensitive(msg, "division by zero") ||
        containsCaseInsensitive(msg, "range check") ||
        containsCaseInsensitive(msg, "floating point")) {
        return FaultClass::ArithOrRange;
    }
    if (containsCaseInsensitive(msg, "out of memory")) {
        return FaultClass::OomSafe;
    }
    return FaultClass::None;
}

std::string sanitizeOneLine(std::string s) {
    for (char &c : s) {
        if (c == '\r' || c == '\n' || c == '\t') c = ' ';
    }
    if (s.size() > 220) s.resize(220);
    return s;
}

// Mask hex pointer literals (0x... / $...) before comparing repeat runs so ASLR doesn't trigger false drift.
std::string normalizeForDeterminism(const std::string &s) {
    std::string out;
    out.reserve(s.size());
    auto isHex = [](char c) {
        return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
    };
    size_t i = 0;
    while (i < s.size()) {
        if (s[i] == '0' && i + 2 < s.size() && (s[i + 1] == 'x' || s[i + 1] == 'X') && isHex(s[i + 2])) {
            out += "0xHEX";
            i += 2;
            while (i < s.size() && isHex(s[i])) ++i;
            continue;
        }
        if (s[i] == '$' && i + 4 < s.size() && isHex(s[i + 1]) && isHex(s[i + 2]) &&
            isHex(s[i + 3]) && isHex(s[i + 4])) {
            out += "$HEX";
            ++i;
            while (i < s.size() && isHex(s[i])) ++i;
            continue;
        }
        out.push_back(s[i]);
        ++i;
    }
    return out;
}

bool parseNonNegInt(const char *s, int &out) {
    if (!s || !*s) return false;
    errno = 0;
    char *end = nullptr;
    long v = std::strtol(s, &end, 10);
    if (errno != 0 || end == s || *end != '\0' || v < 0 || v > INT_MAX) return false;
    out = static_cast<int>(v);
    return true;
}

void appendCapped(std::string &dst, const char *data, size_t n) {
    if (dst.size() >= kMaxOutputBytes || n == 0) return;
    const size_t avail = kMaxOutputBytes - dst.size();
    dst.append(data, n < avail ? n : avail);
}

int runSingleCase(const ProbeCase &c, const char *dllPath) {
    try {
        laz::Runtime rt(dllPath);
        laz::Application::instance().title("probe_lfm_media_bounds").initialize();

        auto form = laz::Form::createStandalone();
        if (!form) {
            std::cout << "RESULT=ERR RC=-1 MSG=createStandalone_failed\n" << std::flush;
            return 2;
        }

        const std::string lfm = buildLfmWithPictureData(c.graphicClass, c.payload);
        LAZ_INVOKE0(laz_clear_error);
        const int32_t rc = LAZ_INVOKE(laz_load_lfm_memory, form->raw(), lfm.data(),
                                      static_cast<int32_t>(lfm.size()));
        const int32_t errCode = rt.lastErrorCode();
        const std::string errMsg = sanitizeOneLine(rt.lastErrorMessage());

        if (rc == LAZ_OK) {
            // Exercise canvas lookup, repaint request, and message pump without forcing window activation.
            LazHandle img = LAZ_INVOKE(laz_find_component, form->raw(), "ProbeImg");
            if (img) {
                LAZ_INVOKE(laz_repaint, img);
                (void)LAZ_INVOKE(laz_prop_get_obj, img, "Canvas.Pen");
            }
            laz::Application::instance().processMessages();
            const int32_t postErrCode = rt.lastErrorCode();
            const std::string postErrMsg = sanitizeOneLine(rt.lastErrorMessage());
            if (postErrCode != LAZ_OK || !postErrMsg.empty()) {
                std::cout << "RESULT=POST_ERR RC=" << postErrCode << " MSG=" << postErrMsg << "\n" << std::flush;
            } else {
                std::cout << "RESULT=OK RC=0 MSG=\n" << std::flush;
            }
        } else {
            std::cout << "RESULT=REJECTED RC=" << (errCode != 0 ? errCode : rc)
                      << " MSG=" << errMsg << "\n" << std::flush;
        }
        return 0;
    } catch (const std::exception &e) {
        std::cout << "RESULT=INIT_ERR RC=-2 MSG=" << sanitizeOneLine(e.what()) << "\n" << std::flush;
        return 3;
    } catch (...) {
        std::cout << "RESULT=INIT_ERR RC=-3 MSG=unknown_cpp_exception\n" << std::flush;
        return 3;
    }
}

struct ChildResult {
    bool timedOut = false;
    bool spawnFailed = false;
    int exitCode = -1;
    double elapsedMs = 0.0;
    std::string output;
};

#ifdef _WIN32
std::wstring argToWide(const char *s) {
    if (!s || !*s) return L"";
    int len = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, s, -1, nullptr, 0);
    UINT cp = CP_UTF8;
    if (len <= 0) {
        cp = CP_ACP;
        len = MultiByteToWideChar(cp, 0, s, -1, nullptr, 0);
    }
    if (len <= 0) return L"";
    std::wstring w(static_cast<size_t>(len), L'\0');
    MultiByteToWideChar(cp, 0, s, -1, &w[0], len);
    w.resize(static_cast<size_t>(len - 1));
    return w;
}

std::wstring quoteWinArg(const std::wstring &arg) {
    if (!arg.empty() && arg.find_first_of(L" \t\"") == std::wstring::npos) {
        return arg;
    }
    std::wstring out;
    out.push_back(L'"');
    size_t backslashes = 0;
    for (wchar_t c : arg) {
        if (c == L'\\') {
            ++backslashes;
        } else if (c == L'"') {
            out.append(backslashes * 2u + 1u, L'\\');
            out.push_back(L'"');
            backslashes = 0;
        } else {
            out.append(backslashes, L'\\');
            backslashes = 0;
            out.push_back(c);
        }
    }
    out.append(backslashes * 2u, L'\\');
    out.push_back(L'"');
    return out;
}

std::wstring getSelfExeWide() {
    std::wstring buf(MAX_PATH, L'\0');
    for (;;) {
        const DWORD n = GetModuleFileNameW(nullptr, &buf[0], static_cast<DWORD>(buf.size()));
        if (n == 0) return L"";
        if (n < buf.size() - 1u) {
            buf.resize(n);
            return buf;
        }
        buf.resize(buf.size() * 2u);
    }
}

void drainWinPipe(HANDLE rd, std::string &dst) {
    char buf[1024];
    for (;;) {
        DWORD avail = 0;
        if (!PeekNamedPipe(rd, nullptr, 0, nullptr, &avail, nullptr) || avail == 0) break;
        const DWORD toRead = avail < sizeof(buf) ? avail : static_cast<DWORD>(sizeof(buf));
        DWORD nread = 0;
        if (!ReadFile(rd, buf, toRead, &nread, nullptr) || nread == 0) break;
        appendCapped(dst, buf, nread);
    }
}
#else
std::string getSelfExePosix(const char *fallback) {
#ifdef __APPLE__
    uint32_t size = 0;
    _NSGetExecutablePath(nullptr, &size);
    if (size > 0) {
        std::string buf(size, '\0');
        if (_NSGetExecutablePath(&buf[0], &size) == 0) {
            return std::string(buf.c_str());
        }
    }
#elif defined(__linux__)
    std::string buf(4096, '\0');
    ssize_t n = readlink("/proc/self/exe", &buf[0], buf.size() - 1);
    if (n > 0) {
        buf.resize(static_cast<size_t>(n));
        return buf;
    }
#endif
    return fallback ? std::string(fallback) : std::string();
}

const char *posixSignalName(int sig) {
    switch (sig) {
        case SIGSEGV: return "SIGSEGV";
        case SIGABRT: return "SIGABRT";
        case SIGBUS:  return "SIGBUS";
        case SIGFPE:  return "SIGFPE";
        case SIGILL:  return "SIGILL";
        case SIGKILL: return "SIGKILL";
        default:      return nullptr;
    }
}
#endif

ChildResult execChildCase(const char *selfExe, size_t idx, const char *dllPath, int timeoutMs) {
    ChildResult res;
    const auto t0 = std::chrono::steady_clock::now();

#ifdef _WIN32
    SECURITY_ATTRIBUTES sa{};
    sa.nLength = sizeof(sa);
    sa.bInheritHandle = TRUE;
    HANDLE rd = nullptr;
    HANDLE wr = nullptr;
    if (!CreatePipe(&rd, &wr, &sa, 0)) {
        res.spawnFailed = true;
        return res;
    }
    if (!SetHandleInformation(rd, HANDLE_FLAG_INHERIT, 0)) {
        CloseHandle(rd);
        CloseHandle(wr);
        res.spawnFailed = true;
        return res;
    }

    const std::wstring exeW = getSelfExeWide();
    if (exeW.empty()) {
        CloseHandle(rd);
        CloseHandle(wr);
        res.spawnFailed = true;
        return res;
    }
    std::wstring cmd = quoteWinArg(exeW) + L" --run-case " + std::to_wstring(idx);
    if (dllPath && *dllPath) {
        const std::wstring dllW = argToWide(dllPath);
        if (dllW.empty()) {
            CloseHandle(rd);
            CloseHandle(wr);
            res.spawnFailed = true;
            return res;
        }
        cmd += L" --dll " + quoteWinArg(dllW);
    }
    std::vector<wchar_t> cmdBuf(cmd.begin(), cmd.end());
    cmdBuf.push_back(L'\0');

    STARTUPINFOW si{};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;
    si.hStdOutput = wr;
    si.hStdError = wr;
    si.hStdInput = GetStdHandle(STD_INPUT_HANDLE);

    PROCESS_INFORMATION pi{};
    const DWORD oldMode = SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX | SEM_NOOPENFILEERRORBOX);
    const BOOL ok = CreateProcessW(exeW.c_str(), cmdBuf.data(), nullptr, nullptr, TRUE,
                                   CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi);
    SetErrorMode(oldMode);
    CloseHandle(wr);

    if (!ok) {
        CloseHandle(rd);
        res.spawnFailed = true;
        return res;
    }

    const auto deadline = t0 + std::chrono::milliseconds(timeoutMs);
    for (;;) {
        drainWinPipe(rd, res.output);
        const DWORD waitRc = WaitForSingleObject(pi.hProcess, 10);
        if (waitRc == WAIT_OBJECT_0) {
            DWORD code = 0;
            if (GetExitCodeProcess(pi.hProcess, &code)) {
                res.exitCode = static_cast<int>(code);
            } else {
                res.spawnFailed = true;
            }
            break;
        }
        if (waitRc == WAIT_FAILED) {
            res.spawnFailed = true;
            break;
        }
        if (std::chrono::steady_clock::now() >= deadline) {
            res.timedOut = true;
            TerminateProcess(pi.hProcess, 124);
            (void)WaitForSingleObject(pi.hProcess, 500);
            res.exitCode = 124;
            break;
        }
    }
    drainWinPipe(rd, res.output);
    CloseHandle(rd);
    CloseHandle(pi.hProcess);
    CloseHandle(pi.hThread);
#else
    int pipefd[2];
    if (pipe(pipefd) != 0) {
        res.spawnFailed = true;
        return res;
    }
    const std::string exePath = getSelfExePosix(selfExe);
    const std::string idxStr = std::to_string(idx);
    pid_t pid = fork();
    if (pid < 0) {
        close(pipefd[0]);
        close(pipefd[1]);
        res.spawnFailed = true;
        return res;
    }
    if (pid == 0) {
        close(pipefd[0]);
        if (dup2(pipefd[1], STDOUT_FILENO) < 0 || dup2(pipefd[1], STDERR_FILENO) < 0) {
            _exit(126);
        }
        if (pipefd[1] != STDOUT_FILENO && pipefd[1] != STDERR_FILENO) {
            close(pipefd[1]);
        }
        char *args[6];
        args[0] = const_cast<char *>(exePath.c_str());
        args[1] = const_cast<char *>("--run-case");
        args[2] = const_cast<char *>(idxStr.c_str());
        if (dllPath && *dllPath) {
            args[3] = const_cast<char *>("--dll");
            args[4] = const_cast<char *>(dllPath);
            args[5] = nullptr;
        } else {
            args[3] = nullptr;
        }
        execvp(exePath.c_str(), args);
        _exit(127);
    }
    close(pipefd[1]);
    int fl = fcntl(pipefd[0], F_GETFL, 0);
    if (fl >= 0) {
        (void)fcntl(pipefd[0], F_SETFL, fl | O_NONBLOCK);
    }

    int status = 0;
    bool pipeOpen = true;
    const auto deadline = t0 + std::chrono::milliseconds(timeoutMs);
    for (;;) {
        if (pipeOpen) {
            char buf[1024];
            for (;;) {
                ssize_t r = read(pipefd[0], buf, sizeof(buf));
                if (r > 0) {
                    appendCapped(res.output, buf, static_cast<size_t>(r));
                } else if (r == 0) {
                    pipeOpen = false;
                    break;
                } else {
                    if (errno == EINTR) continue;
                    break;
                }
            }
        }
        pid_t w = waitpid(pid, &status, WNOHANG);
        if (w == pid) {
            if (pipeOpen) {
                char buf[1024];
                for (;;) {
                    ssize_t r = read(pipefd[0], buf, sizeof(buf));
                    if (r > 0) appendCapped(res.output, buf, static_cast<size_t>(r));
                    else if (r < 0 && errno == EINTR) continue;
                    else break;
                }
            }
            if (WIFEXITED(status)) {
                res.exitCode = WEXITSTATUS(status);
            } else if (WIFSIGNALED(status)) {
                res.exitCode = 128 + WTERMSIG(status);
            }
            break;
        }
        if (w < 0) {
            if (errno == EINTR) continue;
            res.spawnFailed = true;
            break;
        }
        if (std::chrono::steady_clock::now() >= deadline) {
            res.timedOut = true;
            kill(pid, SIGKILL);
            while (waitpid(pid, &status, 0) < 0 && errno == EINTR) {}
            res.exitCode = 124;
            break;
        }
        struct pollfd pfd{};
        pfd.fd = pipefd[0];
        pfd.events = POLLIN;
        (void)poll(&pfd, pipeOpen ? 1 : 0, 10);
    }
    close(pipefd[0]);
#endif

    const auto t1 = std::chrono::steady_clock::now();
    res.elapsedMs = std::chrono::duration<double, std::milli>(t1 - t0).count();
    return res;
}

std::string extractResultLine(const std::string &out) {
    size_t pos = out.find("RESULT=");
    if (pos == std::string::npos) return sanitizeOneLine(out);
    size_t end = out.find('\n', pos);
    return sanitizeOneLine(out.substr(pos, end == std::string::npos ? std::string::npos : end - pos));
}

std::string extractMsg(const std::string &line) {
    size_t pos = line.find("MSG=");
    if (pos == std::string::npos) return "";
    return line.substr(pos + 4);
}

std::string formatExitCode(int code) {
    std::ostringstream oss;
    oss << code;
#ifdef _WIN32
    if (static_cast<uint32_t>(code) >= 0x80000000u) {
        oss << " (0x" << std::hex << std::uppercase << static_cast<uint32_t>(code) << ")";
    }
#else
    if (code > 128 && code < 160) {
        if (const char *sn = posixSignalName(code - 128)) {
            oss << " (" << sn << ")";
        }
    }
#endif
    return oss.str();
}

} // namespace

int main(int argc, char **argv) {
    const char *dllPath = nullptr;
    const char *filter = nullptr;
    int runCaseIdx = -1;
    int timeoutMs = 2500;
    int repeatTrunc = 2;
    bool listOnly = false;
    bool noSubprocess = false;
    bool reportOnly = false;

    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        if (a == "--dll" && i + 1 < argc) {
            dllPath = argv[++i];
        } else if (a == "--filter" && i + 1 < argc) {
            filter = argv[++i];
        } else if (a == "--run-case" && i + 1 < argc) {
            if (!parseNonNegInt(argv[++i], runCaseIdx)) {
                std::cerr << "Invalid --run-case value\n";
                return 2;
            }
        } else if (a == "--timeout-ms" && i + 1 < argc) {
            int parsed = 0;
            if (!parseNonNegInt(argv[++i], parsed) || parsed < 100) {
                std::cerr << "Invalid --timeout-ms value (must be >= 100)\n";
                return 2;
            }
            timeoutMs = parsed;
        } else if (a == "--repeat-trunc" && i + 1 < argc) {
            int parsed = 0;
            if (!parseNonNegInt(argv[++i], parsed) || parsed < 1) {
                std::cerr << "Invalid --repeat-trunc value (must be >= 1)\n";
                return 2;
            }
            repeatTrunc = parsed;
        } else if (a == "--list") {
            listOnly = true;
        } else if (a == "--no-subprocess") {
            noSubprocess = true;
        } else if (a == "--report-only") {
            reportOnly = true;
        }
    }

    const std::vector<ProbeCase> cases = generateCases();

    if (listOnly) {
        for (size_t i = 0; i < cases.size(); ++i) {
            if (filter && cases[i].id.find(filter) == std::string::npos) continue;
            std::cout << i << "\t" << cases[i].id << "\t" << cases[i].payload.size() << "B\n";
        }
        return 0;
    }

    if (runCaseIdx >= 0) {
        if (static_cast<size_t>(runCaseIdx) >= cases.size()) {
            std::cerr << "Invalid --run-case index: " << runCaseIdx << "\n";
            return 2;
        }
        return runSingleCase(cases[static_cast<size_t>(runCaseIdx)], dllPath);
    }

    if (noSubprocess) {
        // Valgrind-friendly in-process execution mode (skips wrap/hang cases cleanly if filtered).
        try {
            laz::Runtime rt(dllPath);
            laz::Application::instance().title("probe_lfm_media_bounds").initialize();
            int anomalies = 0;
            for (size_t i = 0; i < cases.size(); ++i) {
                const auto &c = cases[i];
                if (filter && c.id.find(filter) == std::string::npos) continue;
                auto form = laz::Form::createStandalone();
                if (!form) {
                    ++anomalies;
                    std::cout << "[INIT_ERR] " << c.id << " createStandalone_failed\n";
                    continue;
                }
                const std::string lfm = buildLfmWithPictureData(c.graphicClass, c.payload);
                LAZ_INVOKE0(laz_clear_error);
                const int32_t rc = LAZ_INVOKE(laz_load_lfm_memory, form->raw(), lfm.data(),
                                              static_cast<int32_t>(lfm.size()));
                const std::string msg = sanitizeOneLine(rt.lastErrorMessage());
                const FaultClass fc = classifyErrorMessage(msg);
                if (c.kind == CaseKind::Control) {
                    if (rc != LAZ_OK) {
                        ++anomalies;
                        std::cout << "[CONTROL_FAIL] " << c.id << " msg=" << msg << "\n";
                    } else {
                        std::cout << "[CONTROL_OK] " << c.id << "\n";
                    }
                } else if (fc == FaultClass::MemoryFault) {
                    ++anomalies;
                    std::cout << "[MEM_FAULT] " << c.id << " msg=" << msg << "\n";
                } else if (fc == FaultClass::ArithOrRange) {
                    ++anomalies;
                    std::cout << "[ARITH_FAULT] " << c.id << " msg=" << msg << "\n";
                } else if (fc == FaultClass::OomSafe) {
                    std::cout << "[OOM_REJECTED] " << c.id << " msg=" << msg << "\n";
                } else if (rc == LAZ_OK) {
                    LazHandle img = LAZ_INVOKE(laz_find_component, form->raw(), "ProbeImg");
                    if (img) {
                        LAZ_INVOKE(laz_repaint, img);
                        (void)LAZ_INVOKE(laz_prop_get_obj, img, "Canvas.Pen");
                    }
                    laz::Application::instance().processMessages();
                    const int32_t postErr = rt.lastErrorCode();
                    const std::string postMsg = sanitizeOneLine(rt.lastErrorMessage());
                    if (postErr != LAZ_OK || !postMsg.empty()) {
                        ++anomalies;
                        std::cout << "[POST_ERR] " << c.id << " msg=" << postMsg << "\n";
                    } else {
                        ++anomalies;
                        std::cout << "[UNEXPECTED_OK] " << c.id << "\n";
                    }
                } else {
                    std::cout << "[REJECTED] " << c.id << " msg=" << msg << "\n";
                }
            }
            return (anomalies > 0 && !reportOnly) ? 1 : 0;
        } catch (const std::exception &e) {
            std::cerr << "[INIT_ERR] " << e.what() << "\n";
            return 3;
        } catch (...) {
            std::cerr << "[INIT_ERR] unknown_cpp_exception\n";
            return 3;
        }
    }

    int total = 0;
    int controlOk = 0;
    int controlFail = 0;
    int rejected = 0;
    int oomRejected = 0;
    int crashes = 0;
    int hangs = 0;
    int memFaults = 0;
    int arithFaults = 0;
    int postErrs = 0;
    int uninitSuspect = 0;
    int unexpectedOk = 0;
    int initErrs = 0;

    std::cout << "probe_lfm_media_bounds: ptr_bytes=" << sizeof(void *)
              << " cases=" << cases.size()
              << " timeout_ms=" << timeoutMs << "\n";

    for (size_t i = 0; i < cases.size(); ++i) {
        const auto &c = cases[i];
        if (filter && c.id.find(filter) == std::string::npos) continue;
        ++total;

        ChildResult r = execChildCase(argv[0], i, dllPath, timeoutMs);
        const std::string line = extractResultLine(r.output);
        const std::string msg = extractMsg(line);

        if (r.spawnFailed) {
            ++crashes;
            std::cout << "[SPAWN_FAIL] " << c.id << "\n";
            continue;
        }
        if (r.timedOut) {
            ++hangs;
            std::cout << "[HANG] " << c.id << " (" << c.payload.size() << "B) >" << timeoutMs << "ms\n";
            continue;
        }
        if (line.rfind("RESULT=INIT_ERR", 0) == 0) {
            ++initErrs;
            std::cout << "[INIT_ERR] " << c.id << " " << line << "\n";
            continue;
        }
        if (r.exitCode != 0 || line.find("RESULT=") == std::string::npos) {
            ++crashes;
            std::cout << "[CRASH] " << c.id << " (" << c.payload.size() << "B)"
                      << " exit=" << formatExitCode(r.exitCode)
                      << " out=" << line << "\n";
            continue;
        }

        if (c.kind == CaseKind::Control) {
            if (line.rfind("RESULT=OK", 0) == 0) {
                ++controlOk;
                std::cout << "[CONTROL_OK] " << c.id << " (" << c.payload.size() << "B)\n";
            } else {
                ++controlFail;
                std::cout << "[CONTROL_FAIL] " << c.id << " " << line << "\n";
            }
            continue;
        }

        if (line.rfind("RESULT=POST_ERR", 0) == 0) {
            ++postErrs;
            std::cout << "[POST_ERR] " << c.id << " (" << c.payload.size() << "B) " << line << "\n";
            continue;
        }

        const FaultClass fc = classifyErrorMessage(msg);
        if (fc == FaultClass::MemoryFault) {
            ++memFaults;
            std::cout << "[MEM_FAULT] " << c.id << " (" << c.payload.size() << "B) " << line << "\n";
            continue;
        }
        if (fc == FaultClass::ArithOrRange) {
            ++arithFaults;
            std::cout << "[ARITH_FAULT] " << c.id << " (" << c.payload.size() << "B) " << line << "\n";
            continue;
        }
        if (fc == FaultClass::OomSafe) {
            ++oomRejected;
            std::cout << "[OOM_REJECTED] " << c.id << " (" << c.payload.size() << "B) " << line << "\n";
            continue;
        }

        if (line.rfind("RESULT=OK", 0) == 0) {
            ++unexpectedOk;
            std::cout << "[UNEXPECTED_OK] " << c.id << " (" << c.payload.size() << "B)\n";
            continue;
        }

        // Repeat non-determinism heuristic on truncated cases (addresses masked).
        if (c.kind == CaseKind::Trunc && repeatTrunc > 1) {
            const std::string norm1 = normalizeForDeterminism(msg);
            bool drifted = false;
            bool becameHang = false;
            bool becameCrash = false;
            std::string driftSample;
            for (int rep = 1; rep < repeatTrunc; ++rep) {
                ChildResult r2 = execChildCase(argv[0], i, dllPath, timeoutMs);
                const std::string line2 = extractResultLine(r2.output);
                const std::string msg2 = extractMsg(line2);
                if (r2.timedOut) {
                    becameHang = true;
                    break;
                }
                if (r2.spawnFailed || r2.exitCode != 0 || line2.find("RESULT=") == std::string::npos ||
                    line2.rfind("RESULT=INIT_ERR", 0) == 0 ||
                    classifyErrorMessage(msg2) == FaultClass::MemoryFault) {
                    becameCrash = true;
                    driftSample = "exit=" + formatExitCode(r2.exitCode) + " " + line2;
                    break;
                }
                if (line2.rfind("RESULT=REJECTED", 0) != 0 || normalizeForDeterminism(msg2) != norm1) {
                    drifted = true;
                    driftSample = (line2.rfind("RESULT=REJECTED", 0) != 0) ? line2 : msg2;
                    break;
                }
            }
            if (becameHang) {
                ++hangs;
                std::cout << "[HANG] " << c.id << " (" << c.payload.size() << "B) (repeat) >" << timeoutMs << "ms\n";
                continue;
            }
            if (becameCrash) {
                ++crashes;
                std::cout << "[CRASH] " << c.id << " (" << c.payload.size() << "B) (repeat) " << driftSample << "\n";
                continue;
            }
            if (drifted) {
                ++uninitSuspect;
                std::cout << "[UNINIT_SUSPECT] " << c.id << " (" << c.payload.size() << "B)"
                          << " run1=\"" << msg << "\" run2=\"" << driftSample << "\"\n";
                continue;
            }
        }

        ++rejected;
    }

    const int anomalies = crashes + hangs + memFaults + arithFaults + postErrs + uninitSuspect + unexpectedOk + controlFail + initErrs;
    std::cout << "\nSUMMARY total=" << total
              << " control_ok=" << controlOk
              << " control_fail=" << controlFail
              << " rejected=" << rejected
              << " oom_rejected=" << oomRejected
              << " crash=" << crashes
              << " hang=" << hangs
              << " mem_fault=" << memFaults
              << " arith_fault=" << arithFaults
              << " post_err=" << postErrs
              << " uninit_suspect=" << uninitSuspect
              << " unexpected_ok=" << unexpectedOk
              << " init_err=" << initErrs
              << " anomalies=" << anomalies << "\n";

    return (anomalies > 0 && !reportOnly) ? 1 : 0;
}
