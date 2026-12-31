#pragma once
struct Object;

namespace rules {
float fines();
}

namespace fines {
bool running();
bool running(Object* player);
Object* chaser();
}
