#pragma once
#include "common.hpp"
#include <cstdint>
#include <type_traits>
#include <vector>

struct Class;
struct Method;
struct Field;
struct Object;

namespace il {
using Args = std::vector<void*>;
bool init();
void attach();
Class* cls(const char* ns, const char* name);
Class* classOf(Object* o);
bool isA(Object* o, Class* c);
Method* method(Class* c, const char* name, int argc, const char* firstParam = nullptr);
Method* resolve(Object* o, Method* m);
Object* call(Object* self, const char* name, Args args = {}, const char* firstParam = nullptr, bool* ok = nullptr);
Object* callStatic(Class* c, const char* name, Args args = {}, const char* firstParam = nullptr, bool* ok = nullptr);
void* unbox(Object* o);
void* engine(const char* name);
int offset(Class* c, const char* field);
bool getStatic(Class* c, const char* field, void* out);
bool setStatic(Class* c, const char* field, void* value);
Object* str(const std::string& s);
std::string text(Object* s);
Object* typeOf(Class* c);
void* code(Method* m);
void* nativePtr(Object* o);
inline bool alive(Object* o) { return nativePtr(o) != nullptr; }
Object* singleton(Class* c);
void* pin(Object* o);
void unpin(void* handle);
struct Uncollected {
    Uncollected();
    ~Uncollected();
    Uncollected(const Uncollected&) = delete;
};
struct Held {
    Object* object = nullptr;
    void* handle = nullptr;
    void set(Object* next) {
        if (next == object) return;
        if (handle) unpin(handle);
        object = next;
        handle = next ? pin(next) : nullptr;
    }
};
std::vector<Object*> list(Object* l);
std::vector<Object*> array(Object* a);
std::vector<Object*> under(Object* root, Class* type);
Object* create(Class* c);
Object* newArray(Class* element, size_t count);
Class* nested(Class* outer, const char* name);
bool setRef(Object* owner, const char* field, Object* value);
void stored(Object* array, size_t bytes);
void put(Object* array, size_t index, Object* value);
bool detour(void* target, void* replacement, void** original);
bool growArray(Object* owner, const char* field, size_t count, size_t elementSize);
void* swapMethod(Method* m, void* replacement);
void* swapVirtual(Object* o, Method* base, void* replacement);

template <class T> bool read(Object* o, const char* field, T& out) {
    int off = o ? offset(classOf(o), field) : 0;
    if (off <= 0) return false;
    out = *(T*)((char*)o + off);
    return true;
}
template <class T> T get(Object* o, const char* field, T fallback) {
    read(o, field, fallback);
    return fallback;
}
template <class T> bool write(Object* o, const char* field, T value) {
    if constexpr (std::is_same_v<T, Object*>) return setRef(o, field, value);
    int off = o ? offset(classOf(o), field) : 0;
    if (off <= 0) return false;
    *(T*)((char*)o + off) = value;
    return true;
}
template <class T> T value(Object* boxed, T fallback) {
    return boxed ? *(T*)unbox(boxed) : fallback;
}
}
