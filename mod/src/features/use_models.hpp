#pragma once
#include "use_clips.hpp"
#include <vector>

namespace use {
struct Finish { V color; float metal = 0, gloss = 0.3f, alpha = 1, light = 0; std::string image = ""; };
const char* fileOf(Model model);
std::string meshOf(Model model, const Look& look);
std::vector<Finish> finishOf(Model model, const Look& look);
Finish liquidFinish(const Look& look);
struct Fit { float size = 1; Q facing; V at; };
bool wear(Look& look, const std::string& mesh, V colour);
V within(V stretch, Q facing);
Fit fitOf(const std::string& mesh);
}
