#include "il2cpp.hpp"
#include "hook_chain.hpp"
#include "MinHook.h"
#include <algorithm>
#include <cstring>
#include <map>
#include <set>
#include <tuple>

#define API(ret, name, ...) static ret (*name)(__VA_ARGS__)
API(void*, il2cpp_domain_get);
API(void**, il2cpp_domain_get_assemblies, void*, size_t*);
API(void*, il2cpp_assembly_get_image, void*);
API(void*, il2cpp_thread_current);
API(void*, il2cpp_thread_attach, void*);
API(Class*, il2cpp_class_from_name, void*, const char*, const char*);
API(Class*, il2cpp_class_get_parent, Class*);
API(Method*, il2cpp_class_get_methods, Class*, void**);
API(Field*, il2cpp_class_get_field_from_name, Class*, const char*);
API(const char*, il2cpp_class_get_name, Class*);
API(void*, il2cpp_class_get_type, Class*);
API(bool, il2cpp_class_is_subclass_of, Class*, Class*, bool);
API(void, il2cpp_runtime_class_init, Class*);
API(size_t, il2cpp_field_get_offset, Field*);
API(void, il2cpp_field_static_get_value, Field*, void*);
API(void, il2cpp_field_static_set_value, Field*, void*);
API(const char*, il2cpp_method_get_name, Method*);
API(uint32_t, il2cpp_method_get_param_count, Method*);
API(void*, il2cpp_method_get_param, Method*, uint32_t);
API(bool, il2cpp_method_is_generic, Method*);
API(Class*, il2cpp_class_from_type, void*);
API(Object*, il2cpp_runtime_invoke, Method*, void*, void**, Object**);
API(Method*, il2cpp_object_get_virtual_method, Object*, Method*);
API(Class*, il2cpp_object_get_class, Object*);
API(void*, il2cpp_object_unbox, Object*);
API(Object*, il2cpp_string_new, const char*);
API(int, il2cpp_string_length, Object*);
API(wchar_t*, il2cpp_string_chars, Object*);
API(Object*, il2cpp_type_get_object, void*);
API(void, il2cpp_format_exception, Object*, char*, int);
API(void*, il2cpp_resolve_icall, const char*);
API(void*, il2cpp_gchandle_new, Object*, bool);
API(Object*, il2cpp_array_new_specific, Class*, size_t);
API(Object*, il2cpp_array_new, Class*, size_t);
API(Object*, il2cpp_object_new, Class*);
API(Class*, il2cpp_class_get_nested_types, Class*, void**);
API(void, il2cpp_gc_wbarrier_set_field, Object*, void**, Object*);
API(void, il2cpp_gchandle_free, void*);
API(void, il2cpp_gc_disable);
API(void, il2cpp_gc_enable);

namespace il {
bool init() {
    HMODULE ga = GetModuleHandleW(L"GameAssembly.dll");
    if (!ga) return false;
    bool ok = true;
#define LOAD(name)                                    \
    name = (decltype(name))GetProcAddress(ga, #name); \
    if (!name) { logf("missing export %s", #name); ok = false; }
    LOAD(il2cpp_domain_get) LOAD(il2cpp_domain_get_assemblies) LOAD(il2cpp_assembly_get_image)
    LOAD(il2cpp_thread_current) LOAD(il2cpp_thread_attach) LOAD(il2cpp_class_from_name)
    LOAD(il2cpp_class_get_parent) LOAD(il2cpp_class_get_methods) LOAD(il2cpp_class_get_field_from_name)
    LOAD(il2cpp_class_get_name) LOAD(il2cpp_class_get_type) LOAD(il2cpp_class_is_subclass_of)
    LOAD(il2cpp_runtime_class_init) LOAD(il2cpp_field_get_offset) LOAD(il2cpp_field_static_get_value)
    LOAD(il2cpp_field_static_set_value) LOAD(il2cpp_method_get_name) LOAD(il2cpp_method_get_param_count)
    LOAD(il2cpp_method_get_param) LOAD(il2cpp_method_is_generic) LOAD(il2cpp_class_from_type)
    LOAD(il2cpp_runtime_invoke) LOAD(il2cpp_object_get_virtual_method) LOAD(il2cpp_object_get_class)
    LOAD(il2cpp_object_unbox) LOAD(il2cpp_string_new) LOAD(il2cpp_string_length) LOAD(il2cpp_string_chars)
    LOAD(il2cpp_array_new_specific) LOAD(il2cpp_array_new) LOAD(il2cpp_object_new) LOAD(il2cpp_class_get_nested_types) LOAD(il2cpp_gc_wbarrier_set_field)
    LOAD(il2cpp_gc_disable) LOAD(il2cpp_gc_enable) LOAD(il2cpp_gchandle_new) LOAD(il2cpp_gchandle_free) LOAD(il2cpp_resolve_icall) LOAD(il2cpp_type_get_object) LOAD(il2cpp_format_exception)
    return ok;
}

void attach() {
    if (!il2cpp_thread_current()) il2cpp_thread_attach(il2cpp_domain_get());
}

Class* cls(const char* ns, const char* name) {
    static std::map<std::pair<std::string, std::string>, Class*> cache;
    auto key = std::make_pair(std::string(ns), std::string(name));
    auto it = cache.find(key);
    if (it != cache.end()) return it->second;
    size_t n = 0;
    void** as = il2cpp_domain_get_assemblies(il2cpp_domain_get(), &n);
    Class* found = nullptr;
    for (size_t i = 0; i < n && !found; i++)
        found = il2cpp_class_from_name(il2cpp_assembly_get_image(as[i]), ns, name);
    if (found) il2cpp_runtime_class_init(found);
    else logf("class not found: %s.%s", ns, name);
    return cache[key] = found;
}

Class* classOf(Object* o) { return o ? il2cpp_object_get_class(o) : nullptr; }
bool isA(Object* o, Class* c) { return o && c && il2cpp_class_is_subclass_of(classOf(o), c, false); }

Method* method(Class* c, const char* name, int argc, const char* firstParam) {
    if (!c) return nullptr;
    static std::map<std::tuple<Class*, std::string, int, std::string>, Method*> cache;
    auto key = std::make_tuple(c, std::string(name), argc, std::string(firstParam ? firstParam : ""));
    auto hit = cache.find(key);
    if (hit != cache.end()) return hit->second;
    Method* found = nullptr;
    for (Class* k = c; k && !found; k = il2cpp_class_get_parent(k)) {
        void* iter = nullptr;
        while (Method* m = il2cpp_class_get_methods(k, &iter)) {
            if (il2cpp_method_get_param_count(m) != (uint32_t)argc) continue;
            if (strcmp(il2cpp_method_get_name(m), name) || il2cpp_method_is_generic(m)) continue;
            if (firstParam) {
                bool same = true;
                const char* want = firstParam;
                for (int i = 0; i < argc && *want && same; i++) {
                    size_t length = strcspn(want, ",");
                    Class* p = il2cpp_class_from_type(il2cpp_method_get_param(m, i));
                    const char* name = p ? il2cpp_class_get_name(p) : "";
                    same = strlen(name) == length && !strncmp(name, want, length);
                    want += length + (want[length] == ',');
                }
                if (!same) continue;
            }
            found = m;
            break;
        }
    }
    if (!found) logf("method not found: %s.%s/%d", il2cpp_class_get_name(c), name, argc);
    return cache[key] = found;
}

Method* resolve(Object* o, Method* m) {
    if (!o || !m) return m;
    Method* v = il2cpp_object_get_virtual_method(o, m);
    return v ? v : m;
}

static Object* invoke(Method* m, void* self, void** args, bool* ok) {
    if (ok) *ok = false;
    if (!m || !code(m)) return nullptr;
    Object* ex = nullptr;
    Object* r = il2cpp_runtime_invoke(m, self, args, &ex);
    if (ex) {
        static std::set<Method*> reported;
        if (reported.insert(m).second) {
            char msg[512] = {};
            il2cpp_format_exception(ex, msg, sizeof msg - 1);
            logf("exception in %s: %s", il2cpp_method_get_name(m), msg);
        }
        return nullptr;
    }
    if (ok) *ok = true;
    return r;
}

Object* call(Object* self, const char* name, Args args, const char* firstParam, bool* ok) {
    if (ok) *ok = false;
    if (!self) return nullptr;
    Method* m = method(classOf(self), name, (int)args.size(), firstParam);
    return m ? invoke(resolve(self, m), self, args.data(), ok) : nullptr;
}

Object* callStatic(Class* c, const char* name, Args args, const char* firstParam, bool* ok) {
    return invoke(method(c, name, (int)args.size(), firstParam), nullptr, args.data(), ok);
}

void* engine(const char* name) {
    void* fn = il2cpp_resolve_icall(name);
    if (!fn) logf("engine call not found: %s", name);
    return fn;
}

void* unbox(Object* o) { return il2cpp_object_unbox(o); }

int offset(Class* c, const char* field) {
    if (!c) return 0;
    static std::map<std::pair<Class*, std::string>, int> cache;
    auto key = std::make_pair(c, std::string(field));
    auto it = cache.find(key);
    if (it != cache.end()) return it->second;
    int off = 0;
    for (Class* k = c; k && !off; k = il2cpp_class_get_parent(k))
        if (Field* f = il2cpp_class_get_field_from_name(k, field)) off = (int)il2cpp_field_get_offset(f);
    if (!off) logf("field not found: %s.%s", il2cpp_class_get_name(c), field);
    return cache[key] = off;
}

bool getStatic(Class* c, const char* field, void* out) {
    Field* f = c ? il2cpp_class_get_field_from_name(c, field) : nullptr;
    if (f) il2cpp_field_static_get_value(f, out);
    return f != nullptr;
}

bool setStatic(Class* c, const char* field, void* value) {
    Field* f = c ? il2cpp_class_get_field_from_name(c, field) : nullptr;
    if (f) il2cpp_field_static_set_value(f, value);
    return f != nullptr;
}

Object* str(const std::string& s) { return il2cpp_string_new(s.c_str()); }

std::string text(Object* s) {
    int n = s ? il2cpp_string_length(s) : 0;
    if (n <= 0) return {};
    wchar_t* w = il2cpp_string_chars(s);
    int bytes = WideCharToMultiByte(CP_UTF8, 0, w, n, nullptr, 0, nullptr, nullptr);
    std::string out(bytes, 0);
    WideCharToMultiByte(CP_UTF8, 0, w, n, out.data(), bytes, nullptr, nullptr);
    return out;
}

Object* typeOf(Class* c) { return c ? il2cpp_type_get_object(il2cpp_class_get_type(c)) : nullptr; }
void* code(Method* m) { return m ? *(void**)m : nullptr; }
void* nativePtr(Object* o) { return o ? get<void*>(o, "m_CachedPtr", nullptr) : nullptr; }

Uncollected::Uncollected() { il2cpp_gc_disable(); }
Uncollected::~Uncollected() { il2cpp_gc_enable(); }
void* pin(Object* o) { return il2cpp_gchandle_new(o, false); }
void unpin(void* handle) { il2cpp_gchandle_free(handle); }

Object* singleton(Class* c) {
    Object* o = c ? callStatic(c, "get_Instance") : nullptr;
    return alive(o) ? o : nullptr;
}

Object* create(Class* c) {
    if (!c) return nullptr;
    il2cpp_runtime_class_init(c);
    return il2cpp_object_new(c);
}

Object* newArray(Class* element, size_t count) { return element ? il2cpp_array_new(element, count) : nullptr; }

Class* nested(Class* outer, const char* name) {
    void* iter = nullptr;
    while (Class* k = outer ? il2cpp_class_get_nested_types(outer, &iter) : nullptr)
        if (!strcmp(il2cpp_class_get_name(k), name)) return k;
    return nullptr;
}

bool setRef(Object* owner, const char* field, Object* value) {
    int off = owner ? offset(classOf(owner), field) : 0;
    if (off <= 0) return false;
    il2cpp_gc_wbarrier_set_field(owner, (void**)((char*)owner + off), value);
    return true;
}

void put(Object* array, size_t index, Object* value) { il2cpp_gc_wbarrier_set_field(array, (void**)((char*)array + 0x20) + index, value); }

void stored(Object* array, size_t bytes) {
    for (size_t at = 0; at + 8 <= bytes; at += 8) {
        void** slot = (void**)((char*)array + 0x20 + at);
        il2cpp_gc_wbarrier_set_field(array, slot, (Object*)*slot);
    }
}

bool detour(void* target, void* replacement, void** original) {
    static bool started = MH_Initialize() == MH_OK;
    static HookChain& chain = *new HookChain;
    if (!started || !target) return false;
    MH_STATUS made = MH_CreateHook(target, replacement, original);
    if (made == MH_ERROR_ALREADY_CREATED) return chain.join(target, replacement, original);
    if (made != MH_OK || MH_EnableHook(target) != MH_OK) return false;
    chain.first(target, original);
    return true;
}

bool growArray(Object* owner, const char* field, size_t count, size_t elementSize) {
    int off = owner ? offset(classOf(owner), field) : 0;
    if (off <= 0) return false;
    Object** slot = (Object**)((char*)owner + off);
    Object* old = *slot;
    if (!old) return false;
    size_t had = *(size_t*)((char*)old + 0x18);
    if (had >= count) return true;
    Object* fresh = il2cpp_array_new_specific(classOf(old), count);
    if (!fresh) return false;
    memcpy((char*)fresh + 0x20, (char*)old + 0x20, had * elementSize);
    stored(fresh, had * elementSize);
    il2cpp_gc_wbarrier_set_field(owner, (void**)slot, fresh);
    return true;
}

std::vector<Object*> array(Object* a) {
    if (!a) return {};
    size_t n = *(size_t*)((char*)a + 0x18);
    Object** data = (Object**)((char*)a + 0x20);
    return {data, data + n};
}

std::vector<Object*> under(Object* root, Class* type) {
    if (!alive(root) || !type) return {};
    Object* object = !strcmp(il2cpp_class_get_name(classOf(root)), "GameObject") ? root : call(root, "get_gameObject");
    bool yes = true, no = false;
    return array(call(object, "GetComponentsInternal", {typeOf(type), &yes, &yes, &yes, &no, nullptr}));
}

std::vector<Object*> list(Object* l) {
    if (!l) return {};
    auto out = array(get<Object*>(l, "_items", nullptr));
    size_t size = (size_t)get<int>(l, "_size", 0);
    if (out.size() > size) out.resize(size);
    return out;
}

static bool writable(void* p, size_t n, DWORD& old) { return VirtualProtect(p, n, PAGE_READWRITE, &old); }

void* swapMethod(Method* m, void* replacement) {
    if (!m) return nullptr;
    void** slot = (void**)m;
    void* original = slot[0];
    DWORD old;
    if (!original || !writable(slot, 16, old)) return nullptr;
    slot[0] = replacement;
    if (slot[1] == original) slot[1] = replacement;
    VirtualProtect(slot, 16, old, &old);
    return original;
}

void* swapVirtual(Object* o, Method* base, void* replacement) {
    Method* m = resolve(o, base);
    void* original = code(m);
    if (!original) return nullptr;
    char* start = (char*)classOf(o);
    MEMORY_BASIC_INFORMATION mbi;
    if (!VirtualQuery(start, &mbi, sizeof mbi)) return nullptr;
    char* end = std::min(start + 0x2000, (char*)mbi.BaseAddress + mbi.RegionSize);
    for (void** p = (void**)(start + 0x80); (char*)(p + 2) <= end; p++) {
        if (p[1] != (void*)m || p[0] != original) continue;
        DWORD old;
        if (!writable(p, 8, old)) return nullptr;
        *p = replacement;
        VirtualProtect(p, 8, old, &old);
        return original;
    }
    return nullptr;
}
}
