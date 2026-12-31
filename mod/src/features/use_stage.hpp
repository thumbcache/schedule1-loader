#pragma once
#include "use_clips.hpp"

struct Object;
namespace drugs { struct Model; }

namespace use::stage {
bool prepare();
bool hooked();
bool begin(const Look& look, const drugs::Model* skin);
void show(const Scene& scene, V mouth);
void sound(Sound sound);
void end(bool armsTaken);
void hide(Object* held);
void eye(Object* playerCamera);
float tangent();
void leave();
}
