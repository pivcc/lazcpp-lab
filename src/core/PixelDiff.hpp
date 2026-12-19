#ifndef LAZCPP_LAB_PIXEL_DIFF_HPP
#define LAZCPP_LAB_PIXEL_DIFF_HPP

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <string>
#include <vector>

namespace lab {
namespace pixel {

struct RgbaImage {
    int width = 0;
    int height = 0;
    std::vector<uint8_t> rgba; // width * height * 4 (R, G, B, A)

    bool valid() const noexcept {
        return width > 0 && height > 0 &&
               rgba.size() == static_cast<size_t>(width) * static_cast<size_t>(height) * 4u;
    }
};

struct RgbMean {
    double r = 0.0;
    double g = 0.0;
    double b = 0.0;
};

struct DiffResult {
    bool ok = false;
    int width = 0;
    int height = 0;
    int diffPixels = 0;
    int totalPixels = 0;
    int maxChannelDelta = 0;
    double diffRatio = 1.0;
    std::string error;
};

namespace detail {

inline uint32_t readBe32(const uint8_t *p) noexcept {
    return (static_cast<uint32_t>(p[0]) << 24) |
           (static_cast<uint32_t>(p[1]) << 16) |
           (static_cast<uint32_t>(p[2]) << 8) |
           static_cast<uint32_t>(p[3]);
}

inline void writeBe32(std::vector<uint8_t> &out, uint32_t v) {
    out.push_back(static_cast<uint8_t>((v >> 24) & 0xFFu));
    out.push_back(static_cast<uint8_t>((v >> 16) & 0xFFu));
    out.push_back(static_cast<uint8_t>((v >> 8) & 0xFFu));
    out.push_back(static_cast<uint8_t>(v & 0xFFu));
}

inline uint32_t crc32(const uint8_t *data, size_t len) noexcept {
    static const std::array<uint32_t, 256> table = []() {
        std::array<uint32_t, 256> t{};
        for (uint32_t i = 0; i < 256; ++i) {
            uint32_t c = i;
            for (int k = 0; k < 8; ++k) {
                c = (c & 1u) ? (0xEDB88320u ^ (c >> 1)) : (c >> 1);
            }
            t[i] = c;
        }
        return t;
    }();
    uint32_t c = 0xFFFFFFFFu;
    for (size_t i = 0; i < len; ++i) {
        c = table[(c ^ data[i]) & 0xFFu] ^ (c >> 8);
    }
    return c ^ 0xFFFFFFFFu;
}

inline uint32_t adler32(const uint8_t *data, size_t len) noexcept {
    uint32_t a = 1, b = 0;
    for (size_t i = 0; i < len; ++i) {
        a = (a + data[i]) % 65521u;
        b = (b + a) % 65521u;
    }
    return (b << 16) | a;
}

// Minimal self-contained RFC 1951 DEFLATE decompressor (stored + fixed + dynamic Huffman)
struct BitReader {
    const uint8_t *data;
    size_t size;
    size_t pos = 0;
    uint32_t bitBuf = 0;
    int bitCnt = 0;

    bool ensure(int n) {
        while (bitCnt < n) {
            if (pos >= size) return false;
            bitBuf |= static_cast<uint32_t>(data[pos++]) << bitCnt;
            bitCnt += 8;
        }
        return true;
    }

    bool readBits(int n, uint32_t &out) {
        if (n == 0) { out = 0; return true; }
        if (!ensure(n)) return false;
        out = bitBuf & ((1u << n) - 1u);
        bitBuf >>= n;
        bitCnt -= n;
        return true;
    }

    void alignByte() {
        int drop = bitCnt & 7;
        bitBuf >>= drop;
        bitCnt -= drop;
    }

    bool readAlignedBytes(uint8_t *dst, size_t n) {
        alignByte();
        while (n > 0 && bitCnt >= 8) {
            *dst++ = static_cast<uint8_t>(bitBuf & 0xFFu);
            bitBuf >>= 8;
            bitCnt -= 8;
            --n;
        }
        if (pos + n > size) return false;
        for (size_t i = 0; i < n; ++i) dst[i] = data[pos++];
        return true;
    }
};

struct HuffTable {
    static constexpr int kMaxBits = 15;
    std::array<int, kMaxBits + 1> count{};
    std::vector<int> symbols;

    bool build(const uint8_t *lengths, int numSyms) {
        count.fill(0);
        for (int i = 0; i < numSyms; ++i) {
            if (lengths[i] > kMaxBits) return false;
            ++count[lengths[i]];
        }
        if (count[0] == numSyms) {
            symbols.clear();
            return true;
        }
        int left = 1;
        for (int len = 1; len <= kMaxBits; ++len) {
            left <<= 1;
            left -= count[len];
            if (left < 0) return false;
        }
        std::array<int, kMaxBits + 1> offs{};
        for (int len = 1; len < kMaxBits; ++len) {
            offs[len + 1] = offs[len] + count[len];
        }
        symbols.assign(static_cast<size_t>(numSyms), 0);
        for (int sym = 0; sym < numSyms; ++sym) {
            if (lengths[sym] != 0) {
                symbols[static_cast<size_t>(offs[lengths[sym]]++)] = sym;
            }
        }
        return true;
    }

    bool decode(BitReader &br, int &outSym) const {
        int code = 0, first = 0, index = 0;
        for (int len = 1; len <= kMaxBits; ++len) {
            uint32_t bit = 0;
            if (!br.readBits(1, bit)) return false;
            code |= static_cast<int>(bit);
            int c = count[len];
            if (code - c < first) {
                size_t idx = static_cast<size_t>(index + (code - first));
                if (idx >= symbols.size()) return false;
                outSym = symbols[idx];
                return true;
            }
            index += c;
            first = (first + c) << 1;
            code <<= 1;
        }
        return false;
    }
};

inline bool inflateZlib(const uint8_t *src, size_t srcLen, std::vector<uint8_t> &out, std::string &err) {
    if (srcLen < 6) { err = "zlib stream too short"; return false; }
    uint8_t cmf = src[0], flg = src[1];
    if ((cmf & 0x0Fu) != 8u || (((static_cast<uint32_t>(cmf) << 8) + flg) % 31u) != 0) {
        err = "invalid zlib header";
        return false;
    }
    size_t hdrLen = (flg & 0x20u) ? 6u : 2u;
    if (srcLen <= hdrLen + 4u) { err = "truncated zlib stream"; return false; }

    BitReader br{src + hdrLen, srcLen - hdrLen - 4u};
    out.clear();

    static const int kLenBase[29] = {
        3,4,5,6,7,8,9,10,11,13,15,17,19,23,27,31,35,43,51,59,67,83,99,115,131,163,195,227,258
    };
    static const int kLenExtra[29] = {
        0,0,0,0,0,0,0,0,1,1,1,1,2,2,2,2,3,3,3,3,4,4,4,4,5,5,5,5,0
    };
    static const int kDistBase[30] = {
        1,2,3,4,5,7,9,13,17,25,33,49,65,97,129,193,257,385,513,769,
        1025,1537,2049,3073,4097,6145,8193,12289,16385,24577
    };
    static const int kDistExtra[30] = {
        0,0,0,0,1,1,2,2,3,3,4,4,5,5,6,6,7,7,8,8,9,9,10,10,11,11,12,12,13,13
    };
    static const int kOrder[19] = {
        16,17,18,0,8,7,9,6,10,5,11,4,12,3,13,2,14,1,15
    };

    HuffTable fixedLit, fixedDist;
    {
        uint8_t lens[288];
        for (int i = 0; i <= 143; ++i) lens[i] = 8;
        for (int i = 144; i <= 255; ++i) lens[i] = 9;
        for (int i = 256; i <= 279; ++i) lens[i] = 7;
        for (int i = 280; i <= 287; ++i) lens[i] = 8;
        fixedLit.build(lens, 288);
        uint8_t dlens[32];
        for (int i = 0; i < 32; ++i) dlens[i] = 5;
        fixedDist.build(dlens, 32);
    }

    uint32_t bfinal = 0;
    do {
        uint32_t btype = 0;
        if (!br.readBits(1, bfinal) || !br.readBits(2, btype)) {
            err = "unexpected EOF in deflate block header";
            return false;
        }
        if (btype == 0) {
            uint8_t hdr[4] = {};
            if (!br.readAlignedBytes(hdr, 4)) { err = "truncated stored block"; return false; }
            uint16_t len = static_cast<uint16_t>(hdr[0] | (hdr[1] << 8));
            uint16_t nlen = static_cast<uint16_t>(hdr[2] | (hdr[3] << 8));
            if (static_cast<uint16_t>(~len) != nlen) { err = "corrupt stored block length"; return false; }
            size_t oldSz = out.size();
            out.resize(oldSz + len);
            if (!br.readAlignedBytes(out.data() + oldSz, len)) { err = "truncated stored payload"; return false; }
        } else if (btype == 1 || btype == 2) {
            HuffTable dynLit, dynDist;
            const HuffTable *litTab = &fixedLit;
            const HuffTable *distTab = &fixedDist;
            if (btype == 2) {
                uint32_t hlit = 0, hdist = 0, hclen = 0;
                if (!br.readBits(5, hlit) || !br.readBits(5, hdist) || !br.readBits(4, hclen)) {
                    err = "truncated dynamic huffman header";
                    return false;
                }
                int nLit = static_cast<int>(hlit) + 257;
                int nDist = static_cast<int>(hdist) + 1;
                int nCode = static_cast<int>(hclen) + 4;
                if (nLit > 286 || nDist > 32) { err = "invalid dynamic huffman counts"; return false; }
                uint8_t codeLens[19] = {};
                for (int i = 0; i < nCode; ++i) {
                    uint32_t v = 0;
                    if (!br.readBits(3, v)) { err = "truncated code length table"; return false; }
                    codeLens[kOrder[i]] = static_cast<uint8_t>(v);
                }
                HuffTable codeTab;
                if (!codeTab.build(codeLens, 19)) { err = "invalid code length huffman tree"; return false; }
                std::vector<uint8_t> allLens(static_cast<size_t>(nLit + nDist), 0);
                int idx = 0;
                while (idx < nLit + nDist) {
                    int sym = 0;
                    if (!codeTab.decode(br, sym)) { err = "invalid code length symbol"; return false; }
                    if (sym < 16) {
                        allLens[static_cast<size_t>(idx++)] = static_cast<uint8_t>(sym);
                    } else {
                        uint8_t val = 0;
                        int rep = 0;
                        uint32_t extra = 0;
                        if (sym == 16) {
                            if (idx == 0 || !br.readBits(2, extra)) { err = "bad repeat 16"; return false; }
                            val = allLens[static_cast<size_t>(idx - 1)];
                            rep = 3 + static_cast<int>(extra);
                        } else if (sym == 17) {
                            if (!br.readBits(3, extra)) { err = "bad repeat 17"; return false; }
                            rep = 3 + static_cast<int>(extra);
                        } else if (sym == 18) {
                            if (!br.readBits(7, extra)) { err = "bad repeat 18"; return false; }
                            rep = 11 + static_cast<int>(extra);
                        } else {
                            err = "bad code length symbol";
                            return false;
                        }
                        if (idx + rep > nLit + nDist) { err = "huffman lengths overflow"; return false; }
                        for (int r = 0; r < rep; ++r) allLens[static_cast<size_t>(idx++)] = val;
                    }
                }
                if (!dynLit.build(allLens.data(), nLit) || !dynDist.build(allLens.data() + nLit, nDist)) {
                    err = "failed building dynamic huffman trees";
                    return false;
                }
                litTab = &dynLit;
                distTab = &dynDist;
            }

            while (true) {
                int sym = 0;
                if (!litTab->decode(br, sym)) { err = "invalid literal/length symbol"; return false; }
                if (sym < 256) {
                    out.push_back(static_cast<uint8_t>(sym));
                } else if (sym == 256) {
                    break;
                } else {
                    int li = sym - 257;
                    if (li < 0 || li >= 29) { err = "invalid length code"; return false; }
                    uint32_t lex = 0;
                    if (!br.readBits(kLenExtra[li], lex)) { err = "truncated length extra bits"; return false; }
                    int length = kLenBase[li] + static_cast<int>(lex);

                    int dsym = 0;
                    if (!distTab->decode(br, dsym) || dsym < 0 || dsym >= 30) {
                        err = "invalid distance code";
                        return false;
                    }
                    uint32_t dex = 0;
                    if (!br.readBits(kDistExtra[dsym], dex)) { err = "truncated distance extra bits"; return false; }
                    size_t dist = static_cast<size_t>(kDistBase[dsym] + static_cast<int>(dex));
                    if (dist == 0 || dist > out.size()) { err = "invalid LZ77 back-reference"; return false; }
                    for (int k = 0; k < length; ++k) {
                        uint8_t b = out[out.size() - dist];
                        out.push_back(b);
                    }
                }
            }
        } else {
            err = "invalid deflate block type 3";
            return false;
        }
    } while (!bfinal);
    uint32_t expectedAdler = readBe32(src + srcLen - 4u);
    uint32_t actualAdler = adler32(out.data(), out.size());
    if (actualAdler != expectedAdler) {
        err = "zlib Adler32 checksum mismatch";
        return false;
    }
    return true;
}

inline uint8_t paethPredictor(int a, int b, int c) noexcept {
    int p = a + b - c;
    int pa = std::abs(p - a);
    int pb = std::abs(p - b);
    int pc = std::abs(p - c);
    if (pa <= pb && pa <= pc) return static_cast<uint8_t>(a);
    if (pb <= pc) return static_cast<uint8_t>(b);
    return static_cast<uint8_t>(c);
}

} // namespace detail

inline bool decodePngFile(const std::string &path, RgbaImage &outImg, std::string &err) {
    outImg = RgbaImage{};
    std::ifstream f(path, std::ios::binary);
    if (!f) { err = "cannot open PNG: " + path; return false; }
    std::vector<uint8_t> bytes((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    static const uint8_t kSig[8] = {137, 80, 78, 71, 13, 10, 26, 10};
    if (bytes.size() < 33 || !std::equal(std::begin(kSig), std::end(kSig), bytes.begin())) {
        err = "invalid PNG signature: " + path;
        return false;
    }

    int w = 0, h = 0, bitDepth = 0, colorType = 0, interlace = 0;
    bool gotIhdr = false;
    std::vector<uint8_t> idat;
    std::vector<uint8_t> plte;
    std::vector<uint8_t> trns;

    size_t pos = 8;
    while (pos + 12 <= bytes.size()) {
        uint32_t len = detail::readBe32(bytes.data() + pos);
        const uint8_t *tag = bytes.data() + pos + 4;
        if (len > bytes.size() - pos - 12u) { err = "truncated PNG chunk"; return false; }
        const uint8_t *cdata = bytes.data() + pos + 8;

        if (tag[0] == 'I' && tag[1] == 'H' && tag[2] == 'D' && tag[3] == 'R') {
            if (len < 13) { err = "invalid IHDR length"; return false; }
            w = static_cast<int>(detail::readBe32(cdata));
            h = static_cast<int>(detail::readBe32(cdata + 4));
            bitDepth = cdata[8];
            colorType = cdata[9];
            interlace = cdata[12];
            gotIhdr = true;
        } else if (tag[0] == 'P' && tag[1] == 'L' && tag[2] == 'T' && tag[3] == 'E') {
            plte.insert(plte.end(), cdata, cdata + len);
        } else if (tag[0] == 't' && tag[1] == 'R' && tag[2] == 'N' && tag[3] == 'S') {
            trns.insert(trns.end(), cdata, cdata + len);
        } else if (tag[0] == 'I' && tag[1] == 'D' && tag[2] == 'A' && tag[3] == 'T') {
            idat.insert(idat.end(), cdata, cdata + len);
        } else if (tag[0] == 'I' && tag[1] == 'E' && tag[2] == 'N' && tag[3] == 'D') {
            break;
        }
        pos += 12u + len;
    }

    if (!gotIhdr || w <= 0 || h <= 0 || interlace != 0) {
        err = "unsupported PNG header or interlaced PNG";
        return false;
    }
    const bool subByteOk = (colorType == 0 || colorType == 3) &&
                           (bitDepth == 1 || bitDepth == 2 || bitDepth == 4 || bitDepth == 8);
    if (!subByteOk && bitDepth != 8) {
        err = "unsupported PNG bitDepth=" + std::to_string(bitDepth) +
              " colorType=" + std::to_string(colorType);
        return false;
    }
    int channels = 0;
    if (colorType == 0) channels = 1;
    else if (colorType == 2) channels = 3;
    else if (colorType == 3) channels = 1;
    else if (colorType == 4) channels = 2;
    else if (colorType == 6) channels = 4;
    else { err = "unsupported PNG color type=" + std::to_string(colorType); return false; }

    std::vector<uint8_t> raw;
    if (!detail::inflateZlib(idat.data(), idat.size(), raw, err)) return false;

    const size_t bitsPerPixel = static_cast<size_t>(channels) * static_cast<size_t>(bitDepth);
    const size_t filterBpp = std::max<size_t>(1u, (bitsPerPixel + 7u) / 8u);
    const size_t stride = (static_cast<size_t>(w) * bitsPerPixel + 7u) / 8u;
    if (raw.size() < static_cast<size_t>(h) * (stride + 1u)) {
        err = "decompressed PNG scanlines too short";
        return false;
    }

    std::vector<uint8_t> prev(stride, 0), cur(stride, 0);
    outImg.width = w;
    outImg.height = h;
    outImg.rgba.resize(static_cast<size_t>(w) * static_cast<size_t>(h) * 4u);

    auto readPackedSample = [&](int x) -> uint8_t {
        if (bitDepth == 8) return cur[static_cast<size_t>(x)];
        size_t bitPos = static_cast<size_t>(x) * static_cast<size_t>(bitDepth);
        uint8_t byte = cur[bitPos / 8u];
        int shift = 8 - bitDepth - static_cast<int>(bitPos % 8u);
        uint8_t mask = static_cast<uint8_t>((1u << bitDepth) - 1u);
        return static_cast<uint8_t>((byte >> shift) & mask);
    };

    for (int y = 0; y < h; ++y) {
        const uint8_t *row = raw.data() + static_cast<size_t>(y) * (stride + 1u);
        uint8_t ftype = row[0];
        const uint8_t *src = row + 1;
        for (size_t i = 0; i < stride; ++i) {
            uint8_t a = (i >= filterBpp) ? cur[i - filterBpp] : 0;
            uint8_t b = prev[i];
            uint8_t c = (i >= filterBpp) ? prev[i - filterBpp] : 0;
            switch (ftype) {
                case 0: cur[i] = src[i]; break;
                case 1: cur[i] = static_cast<uint8_t>(src[i] + a); break;
                case 2: cur[i] = static_cast<uint8_t>(src[i] + b); break;
                case 3: cur[i] = static_cast<uint8_t>(src[i] + ((static_cast<int>(a) + static_cast<int>(b)) >> 1)); break;
                case 4: cur[i] = static_cast<uint8_t>(src[i] + detail::paethPredictor(a, b, c)); break;
                default: err = "invalid PNG row filter"; return false;
            }
        }
        uint8_t *dst = outImg.rgba.data() + static_cast<size_t>(y) * static_cast<size_t>(w) * 4u;
        for (int x = 0; x < w; ++x) {
            size_t di = static_cast<size_t>(x) * 4u;
            if (colorType == 6) {
                size_t si = static_cast<size_t>(x) * 4u;
                dst[di] = cur[si]; dst[di + 1] = cur[si + 1]; dst[di + 2] = cur[si + 2]; dst[di + 3] = cur[si + 3];
            } else if (colorType == 2) {
                size_t si = static_cast<size_t>(x) * 3u;
                dst[di] = cur[si]; dst[di + 1] = cur[si + 1]; dst[di + 2] = cur[si + 2]; dst[di + 3] = 255;
            } else if (colorType == 0) {
                uint8_t s = readPackedSample(x);
                uint8_t v = (bitDepth == 8) ? s : static_cast<uint8_t>((s * 255u) / ((1u << bitDepth) - 1u));
                dst[di] = dst[di + 1] = dst[di + 2] = v; dst[di + 3] = 255;
            } else if (colorType == 4) {
                size_t si = static_cast<size_t>(x) * 2u;
                dst[di] = dst[di + 1] = dst[di + 2] = cur[si]; dst[di + 3] = cur[si + 1];
            } else if (colorType == 3) {
                uint8_t idx = readPackedSample(x);
                size_t pi = static_cast<size_t>(idx) * 3u;
                if (pi + 2 < plte.size()) {
                    dst[di] = plte[pi]; dst[di + 1] = plte[pi + 1]; dst[di + 2] = plte[pi + 2];
                    dst[di + 3] = (idx < trns.size()) ? trns[idx] : 255;
                } else {
                    dst[di] = dst[di + 1] = dst[di + 2] = 0; dst[di + 3] = 255;
                }
            }
        }
        prev.swap(cur);
    }
    return true;
}

inline bool encodePngFile(const std::string &path, const RgbaImage &img) {
    if (!img.valid()) return false;
    std::vector<uint8_t> raw;
    raw.reserve(static_cast<size_t>(img.height) * (1u + static_cast<size_t>(img.width) * 4u));
    for (int y = 0; y < img.height; ++y) {
        raw.push_back(0); // filter None
        const uint8_t *row = img.rgba.data() + static_cast<size_t>(y) * static_cast<size_t>(img.width) * 4u;
        raw.insert(raw.end(), row, row + static_cast<size_t>(img.width) * 4u);
    }

    // Wrap raw scanlines in valid zlib stored blocks (zero external dependencies)
    std::vector<uint8_t> zbuf;
    zbuf.push_back(0x78);
    zbuf.push_back(0x01);
    size_t pos = 0;
    while (pos < raw.size()) {
        size_t chunk = std::min<size_t>(65535u, raw.size() - pos);
        bool last = (pos + chunk == raw.size());
        zbuf.push_back(last ? 0x01u : 0x00u);
        uint16_t len = static_cast<uint16_t>(chunk);
        uint16_t nlen = static_cast<uint16_t>(~len);
        zbuf.push_back(static_cast<uint8_t>(len & 0xFFu));
        zbuf.push_back(static_cast<uint8_t>((len >> 8) & 0xFFu));
        zbuf.push_back(static_cast<uint8_t>(nlen & 0xFFu));
        zbuf.push_back(static_cast<uint8_t>((nlen >> 8) & 0xFFu));
        zbuf.insert(zbuf.end(), raw.begin() + static_cast<std::ptrdiff_t>(pos),
                    raw.begin() + static_cast<std::ptrdiff_t>(pos + chunk));
        pos += chunk;
    }
    detail::writeBe32(zbuf, detail::adler32(raw.data(), raw.size()));

    std::vector<uint8_t> png = {137, 80, 78, 71, 13, 10, 26, 10};
    auto appendChunk = [&](const char tag[4], const std::vector<uint8_t> &payload) {
        detail::writeBe32(png, static_cast<uint32_t>(payload.size()));
        size_t tagStart = png.size();
        png.insert(png.end(), tag, tag + 4);
        png.insert(png.end(), payload.begin(), payload.end());
        uint32_t c = detail::crc32(png.data() + tagStart, 4u + payload.size());
        detail::writeBe32(png, c);
    };

    std::vector<uint8_t> ihdr;
    detail::writeBe32(ihdr, static_cast<uint32_t>(img.width));
    detail::writeBe32(ihdr, static_cast<uint32_t>(img.height));
    ihdr.push_back(8); // bit depth
    ihdr.push_back(6); // RGBA
    ihdr.push_back(0);
    ihdr.push_back(0);
    ihdr.push_back(0);
    appendChunk("IHDR", ihdr);
    appendChunk("IDAT", zbuf);
    appendChunk("IEND", {});

    std::ofstream f(path, std::ios::binary | std::ios::trunc);
    if (!f) return false;
    f.write(reinterpret_cast<const char *>(png.data()), static_cast<std::streamsize>(png.size()));
    return f.good();
}

inline DiffResult compareImages(const RgbaImage &a, const RgbaImage &b,
                                const std::string &diffOutPath = "",
                                int channelTol = 6,
                                int insetPx = 2) {
    DiffResult res;
    if (!a.valid() || !b.valid()) {
        res.error = "invalid image input";
        return res;
    }
    if (a.width != b.width || a.height != b.height) {
        res.error = "dimension mismatch: " + std::to_string(a.width) + "x" + std::to_string(a.height) +
                    " vs " + std::to_string(b.width) + "x" + std::to_string(b.height);
        return res;
    }
    res.width = a.width;
    res.height = a.height;

    int x0 = std::min(insetPx, a.width / 4);
    int y0 = std::min(insetPx, a.height / 4);
    int x1 = a.width - x0;
    int y1 = a.height - y0;

    RgbaImage diffImg;
    if (!diffOutPath.empty()) {
        diffImg.width = a.width;
        diffImg.height = a.height;
        diffImg.rgba.resize(a.rgba.size(), 0);
    }

    for (int y = 0; y < a.height; ++y) {
        for (int x = 0; x < a.width; ++x) {
            size_t idx = (static_cast<size_t>(y) * static_cast<size_t>(a.width) + static_cast<size_t>(x)) * 4u;
            int dr = std::abs(static_cast<int>(a.rgba[idx]) - static_cast<int>(b.rgba[idx]));
            int dg = std::abs(static_cast<int>(a.rgba[idx + 1]) - static_cast<int>(b.rgba[idx + 1]));
            int db = std::abs(static_cast<int>(a.rgba[idx + 2]) - static_cast<int>(b.rgba[idx + 2]));
            int dmax = std::max({dr, dg, db});
            bool inside = (x >= x0 && x < x1 && y >= y0 && y < y1);
            if (inside) {
                ++res.totalPixels;
                if (dmax > res.maxChannelDelta) res.maxChannelDelta = dmax;
                if (dmax > channelTol) ++res.diffPixels;
            }
            if (!diffOutPath.empty()) {
                if (inside && dmax > channelTol) {
                    diffImg.rgba[idx] = 255;
                    diffImg.rgba[idx + 1] = 32;
                    diffImg.rgba[idx + 2] = 64;
                    diffImg.rgba[idx + 3] = 255;
                } else {
                    diffImg.rgba[idx] = static_cast<uint8_t>(a.rgba[idx] / 3);
                    diffImg.rgba[idx + 1] = static_cast<uint8_t>(a.rgba[idx + 1] / 3);
                    diffImg.rgba[idx + 2] = static_cast<uint8_t>(a.rgba[idx + 2] / 3);
                    diffImg.rgba[idx + 3] = 255;
                }
            }
        }
    }
    res.diffRatio = (res.totalPixels > 0)
        ? (static_cast<double>(res.diffPixels) / static_cast<double>(res.totalPixels))
        : 0.0;
    res.ok = true;
    if (!diffOutPath.empty() && res.diffPixels > 0) {
        encodePngFile(diffOutPath, diffImg);
    }
    return res;
}

inline double meanLuminance(const RgbaImage &img, int insetPx = 8) {
    if (!img.valid()) return 0.0;
    int x0 = std::min(insetPx, img.width / 4);
    int y0 = std::min(insetPx, img.height / 4);
    int x1 = img.width - x0;
    int y1 = img.height - y0;
    double sum = 0.0;
    int64_t cnt = 0;
    for (int y = y0; y < y1; ++y) {
        for (int x = x0; x < x1; ++x) {
            size_t idx = (static_cast<size_t>(y) * static_cast<size_t>(img.width) + static_cast<size_t>(x)) * 4u;
            sum += 0.299 * img.rgba[idx] + 0.587 * img.rgba[idx + 1] + 0.114 * img.rgba[idx + 2];
            ++cnt;
        }
    }
    return cnt > 0 ? (sum / static_cast<double>(cnt)) : 0.0;
}

inline RgbMean sampleRegionRgb(const RgbaImage &img, int rx, int ry, int rw, int rh) {
    RgbMean m;
    if (!img.valid() || rw <= 0 || rh <= 0) return m;
    int x0 = std::max(0, rx);
    int y0 = std::max(0, ry);
    int x1 = std::min(img.width, rx + rw);
    int y1 = std::min(img.height, ry + rh);
    int64_t cnt = 0;
    for (int y = y0; y < y1; ++y) {
        for (int x = x0; x < x1; ++x) {
            size_t idx = (static_cast<size_t>(y) * static_cast<size_t>(img.width) + static_cast<size_t>(x)) * 4u;
            m.r += img.rgba[idx];
            m.g += img.rgba[idx + 1];
            m.b += img.rgba[idx + 2];
            ++cnt;
        }
    }
    if (cnt > 0) {
        m.r /= static_cast<double>(cnt);
        m.g /= static_cast<double>(cnt);
        m.b /= static_cast<double>(cnt);
    }
    return m;
}

// Validates that a captured screenshot matches the expected logical window aspect/scale
// (guards against macOS headless full-screen fallback and computes HiDPI scale factors).
inline bool computeCaptureScale(const RgbaImage &img, int expectedW, int expectedH,
                                double &outSx, double &outSy) noexcept {
    if (!img.valid() || expectedW <= 0 || expectedH <= 0) return false;
    double sx = static_cast<double>(img.width) / static_cast<double>(expectedW);
    double sy = static_cast<double>(img.height) / static_cast<double>(expectedH);
    if (sx < 0.75 || sy < 0.75 || sx > 4.25 || sy > 4.25) return false;
    if (std::fabs(sx - sy) > 0.18) return false;
    outSx = sx;
    outSy = sy;
    return true;
}

inline RgbMean sampleScaledRegionRgb(const RgbaImage &img, double sx, double sy,
                                     int rx, int ry, int rw, int rh) {
    return sampleRegionRgb(img,
                           static_cast<int>(std::lround(rx * sx)),
                           static_cast<int>(std::lround(ry * sy)),
                           std::max(1, static_cast<int>(std::lround(rw * sx))),
                           std::max(1, static_cast<int>(std::lround(rh * sy))));
}

} // namespace pixel
} // namespace lab

#endif // LAZCPP_LAB_PIXEL_DIFF_HPP
