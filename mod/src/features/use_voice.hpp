#pragma once
struct Object;

namespace use::voice {
void warm();
void cough(Object* listener);
void sigh(Object* listener);
void hiccup(Object* listener);
void retch(Object* listener);
void slowBreath(Object* listener, float loud);
void leave();
}
