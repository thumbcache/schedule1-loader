#pragma once
struct Object;

namespace use::voice {
void warm();
void cough(Object* listener);
void sigh(Object* listener);
void leave();
}
