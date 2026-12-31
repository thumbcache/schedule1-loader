#pragma once
struct Frame;

namespace attach::boxed {
void tick(const ::Frame& f);
void draw();
void leave();
}
