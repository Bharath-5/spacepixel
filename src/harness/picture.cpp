#include "harness/picture.h"
#include <algorithm>

FailurePictures drawFailure(const Pictures& p) {
    FailurePictures o; size_t n = p.actual.size(); if (!n) return o;
    uint32_t lo = ~0u, hi = 0; bool opaque = true; size_t used = 0;
    for (size_t i = 0; i < n; i++) if (p.state[i] != Pictures::Unchecked) { used++; lo = std::min(lo, p.expected[i]); hi = std::max(hi, p.expected[i]); opaque &= p.expected[i] >> 24 == 255; }
    o.compared = used > 0; bool colours = p.colours || !used || opaque;
    for (auto* i : {&o.expected, &o.actual, &o.difference}) { i->w = p.w; i->h = p.h; i->rgb.reserve(n * 3); }
    auto put = [](Image& i, int r, int g, int b) { i.rgb.push_back((uint8_t)r); i.rgb.push_back((uint8_t)g); i.rgb.push_back((uint8_t)b); };
    // Data has no colours, so it is drawn in greys: from dark for the least expected value to light for the greatest, black and white beyond them.
    auto draw = [&](Image& i, uint32_t v) {
        if (colours) return put(i, (int)(v & 255), (int)(v >> 8 & 255), (int)(v >> 16 & 255));
        int g = v < lo ? 0 : v > hi ? 255 : hi == lo ? 128 : 40 + (int)(175. * (v - lo) / (hi - lo)); put(i, g, g, g);
    };
    // Where a test checks only a few points, each is drawn 3x3 pixels large, or nobody would find it.
    std::vector<uint32_t> from(n); for (size_t i = 0; i < n; i++) from[i] = (uint32_t)i;
    if (used * 20 < n) for (auto s : {Pictures::Right, Pictures::Wrong}) for (size_t i = 0; i < n; i++) if (p.state[i] == s)
        for (int dy = -1; dy <= 1; dy++) for (int dx = -1; dx <= 1; dx++) {
            int x = (int)(i % p.w) + dx, y = (int)(i / p.w) + dy; if (x < 0 || y < 0 || x >= (int)p.w || y >= (int)p.h) continue;
            size_t k = (size_t)y * p.w + (size_t)x; if (p.state[k] == Pictures::Unchecked) from[k] = (uint32_t)i;
        }
    for (size_t at = 0; at < n; at++) {
        size_t i = from[at]; int grey = (at % p.w + at / p.w) & 1 ? 44 : 32; draw(o.actual, p.actual[at]);
        switch (p.state[i]) {
        case Pictures::Unchecked: put(o.expected, grey, grey, grey); put(o.difference, grey, grey, grey); break;
        case Pictures::Right: draw(o.expected, p.expected[i]); put(o.difference, 30, 120, 60); break;
        default: draw(o.expected, p.expected[i]); put(o.difference, 255, 60, 50);
        }
    }
    return o;
}
std::string png(const Image& m) {
    static const auto table = [] { std::vector<uint32_t> t(256); for (uint32_t i = 0; i < 256; i++) { uint32_t c = i; for (int k = 0; k < 8; k++) c = c & 1 ? 0xEDB88320u ^ c >> 1 : c >> 1; t[i] = c; } return t; }();
    auto be = [](uint32_t v) { return std::string{(char)(v >> 24), (char)(v >> 16), (char)(v >> 8), (char)v}; };
    std::string out("\x89PNG\r\n\x1a\n", 8);
    auto chunk = [&](const std::string& type, const std::string& d) { std::string x = type + d; uint32_t c = ~0u; for (unsigned char b : x) c = table[(c ^ b) & 255] ^ c >> 8; out += be((uint32_t)d.size()) + x + be(~c); };
    std::string raw; for (uint32_t y = 0; y < m.h; y++) { raw += '\0'; raw.append((const char*)m.rgb.data() + (size_t)y * m.w * 3, (size_t)m.w * 3); }
    std::string z("\x78\x01", 2); uint32_t a = 1, b = 0; for (unsigned char c : raw) { a = (a + c) % 65521; b = (b + a) % 65521; }
    for (size_t i = 0; i < raw.size(); i += 65535) { size_t n = std::min<size_t>(65535, raw.size() - i); z += (char)(i + n == raw.size()); z += (char)n; z += (char)(n >> 8); z += (char)~n; z += (char)(~n >> 8); z.append(raw, i, n); }
    z += be(b << 16 | a);
    chunk("IHDR", be(m.w) + be(m.h) + std::string("\x08\x02\0\0\0", 5)); chunk("IDAT", z); chunk("IEND", ""); return out;
}
std::string base64(const std::string& s) {
    static const char k[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/"; std::string o; o.reserve(s.size() * 4 / 3 + 4);
    for (size_t i = 0; i < s.size(); i += 3) {
        size_t n = std::min<size_t>(3, s.size() - i); uint32_t v = 0; for (size_t j = 0; j < 3; j++) v = v << 8 | (j < n ? (unsigned char)s[i + j] : 0);
        o += k[v >> 18 & 63]; o += k[v >> 12 & 63]; o += n > 1 ? k[v >> 6 & 63] : '='; o += n > 2 ? k[v & 63] : '=';
    }
    return o;
}
