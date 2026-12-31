#pragma once
#include "use_clips.hpp"
#include "use_models.hpp"

namespace use::treat {
bool lookFor(const substances::Dose& dose, Look& look);
bool shows(Model model);
bool plain(const std::string& item);
Clip clipFor(const Look& look);
Scene sceneAt(const Look& look, float t);
const char* file(Model model);
std::vector<Finish> finish(Model model);
}
