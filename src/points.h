#pragma once
#include "fpk.h"
#include <string>
#include <vector>
// Adds the attachment points that the main model in pack lacks and the one in donor has. Returns a pack
// with the changed file, or nothing. what: which ones, or why not.
std::vector<uint8_t> points_fix(Blob pack, Blob donor, std::string *what);
