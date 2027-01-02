#pragma once
struct Object;
namespace exhaust {
void soot(Object* vehicle, float much);
void haze(Object* vehicle, float much);
void rubber(Object* vehicle, int wheel, float x, float y, float z, float much);
void flame(Object* vehicle, float hard);
void dust(float x, float y, float z, float wx, float wy, float wz, float much);
void breathe(float much, int kind);
void smoulder(float x, float y, float z, float much);
}
