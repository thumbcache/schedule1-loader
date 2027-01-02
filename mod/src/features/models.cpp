#include "models.hpp"
#include "il2cpp.hpp"
#include "packed_core.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>

namespace models {
struct Header { char magic[4]; uint32_t version, vertices, indices, parts, flags; };
struct Part { uint32_t start, count; };
struct Entry { il::Held object; int parts = 0; };
static constexpr uint32_t maxVertices = 1u << 20, maxIndices = 6u << 20, maxParts = 64, maxBytes = 64u << 20;
static constexpr uint32_t hasNormals = 1, hasUv = 2, hasColors = 4;

static std::map<std::string, Entry> cache;

static Object* cached(const std::string& key, bool& known) {
    auto it = cache.find(key);
    known = it != cache.end() && (!it->second.object.object || il::alive(it->second.object.object));
    return known ? it->second.object.object : nullptr;
}

static Object* store(const std::string& key, Object* made, int parts = 1) {
    Entry& e = cache[key];
    if (made) keep(made);
    e.object.set(made);
    e.parts = parts;
    return made;
}

static std::vector<char> readFile(const std::string& file) {
    std::error_code error;
    std::filesystem::path relative((const char8_t*)file.c_str());
    bool safe = !file.empty() && relative.is_relative() && !relative.has_root_name();
    for (auto& piece : relative) safe &= piece != L"..";
    auto path = std::filesystem::path(gameDir()) / L"leet-assets" / relative;
    auto size = safe ? std::filesystem::file_size(path, error) : 0;
    if (!safe || error || !size || size > maxBytes) {
        logf("models: %s is missing or has a bad size", file.c_str());
        return {};
    }
    std::vector<char> data(size);
    std::ifstream in(path, std::ios::binary);
    if (!in.read(data.data(), (std::streamsize)size)) data.clear();
    return packed::open(std::move(data), maxBytes);
}

static Object* arrayOf(Class* element, size_t count, const void* data, size_t bytes) {
    Object* a = il::newArray(element, count);
    if (a) memcpy((char*)a + 0x20, data, bytes);
    return a;
}

static Class* engineClass(const char* name) { return il::cls("UnityEngine", name); }

static bool finite(const float* values, size_t count) {
    for (size_t i = 0; i < count; i++)
        if (!std::isfinite(values[i]) || std::fabs(values[i]) > 1e5f) return false;
    return true;
}

struct Source {
    Header head;
    std::vector<Part> parts;
    const char *positions, *normals = nullptr, *uvs = nullptr, *colors = nullptr, *indices;
};

static bool parse(const std::vector<char>& data, Source& s) {
    if (data.size() < sizeof(Header)) return false;
    memcpy(&s.head, data.data(), sizeof(Header));
    const Header& h = s.head;
    if (memcmp(h.magic, "LMSH", 4) || h.version != 1 || h.flags > 7) return false;
    if (!h.vertices || h.vertices > maxVertices || !h.indices || h.indices > maxIndices || h.indices % 3 || !h.parts || h.parts > maxParts) return false;
    size_t each = 12 + (h.flags & hasNormals ? 12 : 0) + (h.flags & hasUv ? 8 : 0) + (h.flags & hasColors ? 4 : 0);
    if (data.size() != sizeof(Header) + h.parts * sizeof(Part) + h.vertices * each + size_t(h.indices) * 4) return false;
    const char* at = data.data() + sizeof(Header);
    s.parts.resize(h.parts);
    memcpy(s.parts.data(), at, h.parts * sizeof(Part));
    at += h.parts * sizeof(Part);
    auto take = [&](size_t bytes) { const char* from = at; at += bytes * h.vertices; return from; };
    s.positions = take(12);
    if (h.flags & hasNormals) s.normals = take(12);
    if (h.flags & hasUv) s.uvs = take(8);
    if (h.flags & hasColors) s.colors = take(4);
    s.indices = at;
    for (auto& p : s.parts)
        if (p.count % 3 || p.start > h.indices || p.count > h.indices - p.start) return false;
    for (uint32_t i = 0, v; i < h.indices; i++) {
        memcpy(&v, s.indices + i * 4, 4);
        if (v >= h.vertices) return false;
    }
    return finite((const float*)s.positions, h.vertices * 3) && (!s.normals || finite((const float*)s.normals, h.vertices * 3)) && (!s.uvs || finite((const float*)s.uvs, h.vertices * 2));
}

static bool setArray(Object* mesh, const char* setter, Class* element, size_t count, const void* data, size_t bytes) {
    bool ok = false;
    Object* a = arrayOf(element, count, data, bytes);
    if (a) il::call(mesh, setter, {a}, nullptr, &ok);
    return ok;
}

static Object* buildMesh(const std::string& file, const Source& s) {
    Object* mesh = il::create(engineClass("Mesh"));
    bool ok = false;
    il::call(mesh, ".ctor", {}, nullptr, &ok);
    if (!ok) return nullptr;
    il::call(mesh, "set_name", {il::str(file)});
    size_t n = s.head.vertices;
    int wide = 1, parts = (int)s.head.parts;
    if (n > 65535) il::call(mesh, "set_indexFormat", {&wide});
    if (!setArray(mesh, "set_vertices", engineClass("Vector3"), n, s.positions, n * 12)) return nullptr;
    if (s.normals) setArray(mesh, "set_normals", engineClass("Vector3"), n, s.normals, n * 12);
    if (s.uvs) setArray(mesh, "set_uv", engineClass("Vector2"), n, s.uvs, n * 8);
    if (s.colors) setArray(mesh, "set_colors32", engineClass("Color32"), n, s.colors, n * 4);
    il::call(mesh, "set_subMeshCount", {&parts});
    for (int i = 0; i < parts; i++) {
        const Part& p = s.parts[i];
        Object* a = arrayOf(il::cls("System", "Int32"), p.count, s.indices + size_t(p.start) * 4, size_t(p.count) * 4);
        bool bounds = false;
        il::call(mesh, "SetTriangles", {a, &i, &bounds}, "Int32[],Int32,Boolean", &ok);
        if (!a || !ok) return nullptr;
    }
    if (!s.normals) il::call(mesh, "RecalculateNormals");
    if (s.uvs) il::call(mesh, "RecalculateTangents");
    il::call(mesh, "RecalculateBounds");
    return mesh;
}

Object* mesh(const std::string& file) {
    std::string key = "mesh " + file;
    bool known;
    if (Object* o = cached(key, known); known) return o;
    auto data = readFile(file);
    Source s;
    if (data.empty() || !parse(data, s)) {
        if (!data.empty()) logf("models: %s is not a valid mesh", file.c_str());
        return store(key, nullptr);
    }
    Object* made = buildMesh(file, s);
    logf("models: mesh %s %s, %u vertices, %u triangles, %u parts", file.c_str(), made ? "ok" : "failed", s.head.vertices, s.head.indices / 3, s.head.parts);
    return store(key, made, (int)s.head.parts);
}

int submeshes(const std::string& file) {
    auto it = cache.find("mesh " + file);
    return it == cache.end() ? 1 : it->second.parts;
}

struct Packed { char magic[4]; uint32_t version, width, height, format, mips; };
static constexpr uint32_t formatBc7 = 25;

static bool parsePacked(const std::vector<char>& bytes, Packed& p) {
    if (bytes.size() < sizeof p) return false;
    memcpy(&p, bytes.data(), sizeof p);
    if (memcmp(p.magic, "LTEX", 4) || p.version != 1 || p.format != formatBc7 || !p.width || !p.height || p.width > 8192 || p.height > 8192 || !p.mips || p.mips > 14) return false;
    size_t total = sizeof p;
    uint32_t w = p.width, h = p.height;
    for (uint32_t i = 0; i < p.mips; i++, w = std::max(w / 2, 1u), h = std::max(h / 2, 1u)) total += size_t((w + 3) / 4) * ((h + 3) / 4) * 16;
    return bytes.size() == total && w == 1 && h == 1;
}

static bool exists(const std::string& file) {
    std::error_code error;
    return std::filesystem::exists(std::filesystem::path(gameDir()) / L"leet-assets" / (const char8_t*)file.c_str(), error);
}

static Object* packedImage(const std::string& file, bool data) {
    auto bytes = readFile(file);
    Packed p;
    if (!parsePacked(bytes, p)) {
        if (!bytes.empty()) logf("models: %s is not a valid texture", file.c_str());
        return nullptr;
    }
    Object* made = il::create(engineClass("Texture2D"));
    int width = (int)p.width, height = (int)p.height, format = (int)p.format;
    bool mips = true, update = false, sealed = true, ok = false;
    il::call(made, ".ctor", {&width, &height, &format, &mips, &data}, "Int32,Int32,TextureFormat,Boolean,Boolean", &ok);
    size_t size = bytes.size() - sizeof p;
    Object* raw = ok ? arrayOf(il::cls("System", "Byte"), size, bytes.data() + sizeof p, size) : nullptr;
    ok = false;
    if (raw) il::call(made, "LoadRawTextureData", {raw}, "Byte[]", &ok);
    if (ok) il::call(made, "Apply", {&update, &sealed}, "Boolean,Boolean", &ok);
    return ok ? made : nullptr;
}

static Object* finishImage(Object* made, const std::string& file) {
    int smooth = 2, aniso = 8;
    if (made) {
        il::call(made, "set_name", {il::str(file)});
        il::call(made, "set_filterMode", {&smooth});
        il::call(made, "set_anisoLevel", {&aniso});
    }
    logf("models: texture %s %s", file.c_str(), made ? "ok" : "failed");
    return made;
}

static Object* image(const std::string& file, bool data) {
    std::string key = (data ? "data " : "color ") + file;
    bool known;
    if (Object* o = cached(key, known); known) return o;
    std::string packed = std::filesystem::path(file).replace_extension(".ltex").string();
    if (exists(packed)) return store(key, finishImage(packedImage(packed, data), packed));
    auto bytes = readFile(file);
    if (bytes.empty()) return store(key, nullptr);
    Object* made = il::create(engineClass("Texture2D"));
    int size = 4, rgba = 4;
    bool mips = true, sealed = true, ok = false;
    il::call(made, ".ctor", {&size, &size, &rgba, &mips, &data}, "Int32,Int32,TextureFormat,Boolean,Boolean", &ok);
    Object* raw = ok ? arrayOf(il::cls("System", "Byte"), bytes.size(), bytes.data(), bytes.size()) : nullptr;
    ok = raw && il::value(il::callStatic(engineClass("ImageConversion"), "LoadImage", {made, raw, &sealed}), false);
    return store(key, finishImage(ok ? made : nullptr, file));
}

Object* texture(const std::string& file) { return image(file, false); }
Object* dataTexture(const std::string& file) { return file.empty() ? nullptr : image(file, true); }

static void setMap(Object* material, const char* name, Object* value) { il::call(material, "SetTexture", {il::str(name), value}, "String,Texture"); }
static void setNumber(Object* material, const char* name, float value) { il::call(material, "SetFloat", {il::str(name), &value}, "String,Single"); }
static void setKeyword(Object* material, const char* name, bool on) { il::call(material, on ? "EnableKeyword" : "DisableKeyword", {il::str(name)}); }

static Object* copyOf(Object* donor) {
    if (!il::isA(donor, engineClass("Material")) || !il::alive(donor)) return nullptr;
    Object* made = il::create(engineClass("Material"));
    bool ok = false;
    il::call(made, ".ctor", {donor}, "Material", &ok);
    if (!ok) return nullptr;
    for (const char* map : {"_BumpMap", "_MetallicGlossMap", "_OcclusionMap", "_ParallaxMap", "_EmissionMap", "_DetailAlbedoMap", "_DetailNormalMap"})
        if (il::value(il::call(made, "HasProperty", {il::str(map)}, "String"), false)) setMap(made, map, nullptr);
    for (const char* word : {"_NORMALMAP", "_METALLICSPECGLOSSMAP", "_OCCLUSIONMAP", "_PARALLAXMAP", "_EMISSION", "_DETAIL_MULX2", "_DETAIL_SCALED"}) setKeyword(made, word, false);
    return made;
}

static void setColor(Object* material, float r, float g, float b) {
    float color[4] = {r, g, b, 1};
    il::call(material, "SetColor", {il::str("_BaseColor"), color}, "String,Color");
}

Object* material(Object* donor, const std::string& textureFile, float r, float g, float b, float metallic, float smoothness) {
    char tail[96];
    snprintf(tail, sizeof tail, " %.3f %.3f %.3f %.3f %.3f %p", r, g, b, metallic, smoothness, il::nativePtr(donor));
    std::string key = "material " + textureFile + tail;
    bool known;
    if (Object* o = cached(key, known); known) return o;
    Object* made = copyOf(donor);
    if (!made) return nullptr;
    store(key, made);
    Object* base = textureFile.empty() ? nullptr : texture(textureFile);
    setMap(made, "_BaseMap", base);
    setColor(made, r, g, b);
    setNumber(made, "_Metallic", metallic);
    setNumber(made, "_Smoothness", smoothness);
    return made;
}

Object* detailed(Object* donor, const std::string& baseFile, const std::string& normalFile, const std::string& maskFile, float r, float g, float b) {
    char tail[64];
    snprintf(tail, sizeof tail, " %.3f %.3f %.3f %p", r, g, b, il::nativePtr(donor));
    std::string key = "detailed " + baseFile + "|" + normalFile + "|" + maskFile + tail;
    bool known;
    if (Object* o = cached(key, known); known) return o;
    Object* made = copyOf(donor);
    if (!made) return nullptr;
    store(key, made);
    Object* normal = dataTexture(normalFile);
    Object* mask = dataTexture(maskFile);
    setMap(made, "_BaseMap", texture(baseFile));
    setColor(made, r, g, b);
    setNumber(made, "_Metallic", 0.4f);
    setNumber(made, "_Smoothness", mask ? 1.f : 0.45f);
    setNumber(made, "_SmoothnessTextureChannel", 0);
    if (normal) {
        setMap(made, "_BumpMap", normal);
        setNumber(made, "_BumpScale", 1);
        setKeyword(made, "_NORMALMAP", true);
    }
    if (mask) {
        setMap(made, "_MetallicGlossMap", mask);
        setKeyword(made, "_METALLICSPECGLOSSMAP", true);
    }
    return made;
}

Object* sprite(const std::string& file) {
    std::string key = "sprite " + file;
    bool known;
    if (Object* o = cached(key, known); known) return o;
    Object* source = texture(file);
    if (!source) return store(key, nullptr);
    struct { float x, y, w, h; } rect{0, 0, (float)il::value(il::call(source, "get_width"), 0), (float)il::value(il::call(source, "get_height"), 0)};
    struct { float x, y; } pivot{0.5f, 0.5f};
    int clamp = 1;
    il::call(source, "set_wrapMode", {&clamp});
    Object* made = il::callStatic(engineClass("Sprite"), "Create", {source, &rect, &pivot}, "Texture2D,Rect,Vector2");
    return store(key, il::alive(made) ? made : nullptr);
}

void keep(Object* o) {
    static std::map<void*, il::Held> kept;
    if (!il::alive(o)) return;
    il::Held& held = kept[il::nativePtr(o)];
    if (held.object == o) return;
    held.set(o);
    if (!il::isA(o, engineClass("GameObject"))) {
        int flags = 32;
        il::call(o, "set_hideFlags", {&flags});
        return;
    }
    Object* transform = il::call(o, "get_transform");
    if (transform && !il::alive(il::call(transform, "get_parent"))) il::callStatic(engineClass("Object"), "DontDestroyOnLoad", {o});
}

Object* attach(Object* parent, const std::string& name, Object* mesh, const std::vector<Object*>& materials, int layer) {
    if ((parent && !il::alive(parent)) || !il::alive(mesh) || materials.empty()) return nullptr;
    Object* made = il::create(engineClass("GameObject"));
    bool ok = false, world = false;
    il::call(made, ".ctor", {il::str(name)}, "String", &ok);
    if (!ok) return nullptr;
    il::call(made, "set_layer", {&layer});
    if (parent) il::call(il::call(made, "get_transform"), "SetParent", {parent, &world}, "Transform,Boolean");
    Object* filter = il::call(made, "AddComponent", {il::typeOf(engineClass("MeshFilter"))}, "Type");
    Object* renderer = il::call(made, "AddComponent", {il::typeOf(engineClass("MeshRenderer"))}, "Type");
    Object* list = arrayOf(engineClass("Material"), materials.size(), materials.data(), materials.size() * sizeof(Object*));
    if (list) il::stored(list, materials.size() * sizeof(Object*));
    if (!il::alive(filter) || !il::alive(renderer) || !list) {
        il::callStatic(engineClass("Object"), "Destroy", {made}, "Object");
        return nullptr;
    }
    il::call(filter, "set_sharedMesh", {mesh});
    il::call(renderer, "set_sharedMaterials", {list});
    return made;
}
}
