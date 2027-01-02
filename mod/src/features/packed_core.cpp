#include "packed_core.hpp"
#include <cstring>

namespace packed {
struct Header { char magic[4]; uint32_t version, kind, size, blocks; };
struct Block { uint32_t size, packed; };
struct Mesh { char magic[4]; uint32_t version, vertices, indices, parts, flags; };
static constexpr uint32_t blockSize = 4u << 20, whole = 1u << 31;

static bool inflate(const uint8_t* in, size_t inSize, uint8_t* out, size_t outSize) {
    const uint8_t* end = in + inSize;
    size_t at = 0;
    auto length = [&](size_t n) {
        if (n != 15) return n;
        for (uint8_t b = 255; b == 255 && in < end; n += b) b = *in++;
        return n;
    };
    while (in < end) {
        uint8_t token = *in++;
        size_t plain = length(token >> 4);
        if (plain > size_t(end - in) || plain > outSize - at) return false;
        memcpy(out + at, in, plain);
        in += plain, at += plain;
        if (in == end) return at == outSize;
        if (end - in < 2) return false;
        size_t back = in[0] | in[1] << 8;
        in += 2;
        size_t same = length(token & 15) + 4;
        if (!back || back > at || same > outSize - at) return false;
        if (back >= same) memcpy(out + at, out + at - back, same), at += same;
        else for (; same; same--, at++) out[at] = out[at - back];
    }
    return false;
}

static void gather(const uint8_t* in, uint8_t* out, size_t count, size_t width) {
    for (size_t k = 0; k < width; k++)
        for (size_t i = 0; i < count; i++) out[i * width + k] = in[k * count + i];
}

static std::vector<char> restore(const std::vector<char>& in) {
    Mesh h;
    if (in.size() < sizeof h) return {};
    memcpy(&h, in.data(), sizeof h);
    if (h.parts > 64 || h.flags > 7) return {};
    size_t n = h.vertices, at = sizeof h + size_t(h.parts) * 8;
    size_t total = at + n * (12 + (h.flags & 1 ? 12 : 0) + (h.flags & 2 ? 8 : 0) + (h.flags & 4 ? 4 : 0)) + size_t(h.indices) * 4;
    if (in.size() != total) return {};
    std::vector<char> out(total);
    memcpy(out.data(), in.data(), at);
    auto move = [&](size_t count, size_t width) {
        gather((const uint8_t*)in.data() + at, (uint8_t*)out.data() + at, count, width);
        at += count * width;
    };
    move(n, 12);
    if (h.flags & 1) move(n, 12);
    if (h.flags & 2) move(n, 8);
    if (h.flags & 4) move(n, 4);
    char* index = out.data() + at;
    move(h.indices, 4);
    uint32_t last = 0;
    for (uint32_t i = 0, z; i < h.indices; i++) {
        memcpy(&z, index + size_t(i) * 4, 4);
        last += (z >> 1) ^ (0u - (z & 1));
        memcpy(index + size_t(i) * 4, &last, 4);
    }
    return out;
}

bool is(const std::vector<char>& data) { return data.size() >= sizeof(Header) && !memcmp(data.data(), "LPAK", 4); }

std::vector<char> open(std::vector<char> data, uint32_t limit) {
    if (!is(data)) return data;
    Header h;
    memcpy(&h, data.data(), sizeof h);
    if (h.version != 1 || h.kind > 1 || !h.size || h.size > limit || h.blocks != (h.size - 1) / blockSize + 1) return {};
    size_t at = sizeof h + size_t(h.blocks) * sizeof(Block), made = 0;
    if (data.size() < at) return {};
    std::vector<char> out(h.size);
    for (uint32_t i = 0; i < h.blocks; i++) {
        Block b;
        memcpy(&b, data.data() + sizeof h + size_t(i) * sizeof b, sizeof b);
        size_t size = b.packed & ~whole;
        if (b.size > h.size - made || size > data.size() - at) return {};
        auto from = (const uint8_t*)data.data() + at;
        auto to = (uint8_t*)out.data() + made;
        if (b.packed & whole) {
            if (size != b.size) return {};
            memcpy(to, from, size);
        } else if (!inflate(from, size, to, b.size)) return {};
        at += size, made += b.size;
    }
    if (made != h.size || at != data.size()) return {};
    return h.kind ? restore(out) : out;
}
}
