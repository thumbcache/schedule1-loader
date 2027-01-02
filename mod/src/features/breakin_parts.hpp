#pragma once
#include "breakin_core.hpp"

namespace breakin {
Q flatFoot(float yaw = 0, float pitch = 0);
void stand(Figure& f, float wide, float apart, float lead);
void hang(Figure& f, int i, float forward = 0.08f);
void kneel(Figure& f, float low, float back);
void squat(Figure& f, float low, float back);
Figure reachedIn(Figure f, float deepest = 0.05f, float sink = 0.4f);
Figure natural(Figure f, float most, V elbows = {0.55f, -0.6f, -0.35f});
float rollAt(const moves::Body& b, int i, Q hand);
Figure rolledTo(Figure f, const float (&roll)[2], const float (&bend)[2]);
float jitter(float t, float seed);
V palmFor(float thick);
V pocketAt(const Figure& f, int i);
moves::Limb wield(int kind, V tip, Q turned, V bend);
Figure theft(const Job& job, float seconds);
Figure farming(const Job& job, float seconds);
Figure booting(const Job& job, float seconds);
Figure coining(const Job& job, float seconds);
}
