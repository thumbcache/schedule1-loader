#pragma once
#include "boot_jobs.hpp"
#include "cardoors.hpp"
#include "module.hpp"

namespace cardoor::boots {
enum Part { Trunk, Glove, Parts };
struct Load { boot::Load what = boot::Load::Junk; int seed = 0; bool none = false; };
void prepare(Object* vehicle);
bool ready(Object* vehicle, Part part);
bool open(Object* vehicle, Part part, float share, const Load& load);
float shown(Object* vehicle, Part part);
bool bare(Object* vehicle, Part part);
void shut(Object* vehicle, Part part);
breakin::Job liftJob(Object* vehicle, Part part, float ground);
breakin::Job fetchJob(Object* vehicle, Part part, float ground);
void carry(Object* vehicle, Part part, const breakin::Job& job, float share);
void toEye(Object* vehicle, Part part, float share);
void tick(const Frame& f);
void leave();
}
