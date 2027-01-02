#pragma once
#include "cut_core.hpp"
#include "safes_core.hpp"

namespace safes {
const Safe* of(int key);
bench::Sheet sheetOf();
breakin::Job cuttingJob(const Safe& s, const bench::Bench& b, float floor);
void marks(const use::Place& at, float originX, float z, const bench::Bench* b);
void groove(int key, const bench::Bench* b);
void opened(int key, bool open, int taken);
}
