#pragma once
#include "fpk.h"
#include <string>
#include <vector>
// Adds the attachment points that the main model in pack lacks and the one in donor has. Returns a pack
// with the changed file, or nothing. what: which ones, or why not.
std::vector<uint8_t> points_fix(Blob pack, Blob donor, std::string *what);
std::vector<uint8_t> pack_of(const std::vector<std::pair<std::string, Blob>> &files, bool fpkd); // voice.cpp
std::vector<uint8_t> with_hat(Blob body, Blob hat, Blob points, const float *at); // extra.cpp: a model with a hat on its head. at: where it goes, seen from the head, instead of points
