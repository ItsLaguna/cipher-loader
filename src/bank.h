#pragma once
#include <stdint.h>
#include <string>
#include <vector>
uint32_t bank_name(const std::string &s); // the number that the sound engine has for a name
// files: packages with sounds. events: the number of each, and which one it gets here. plain: without the busses of the other game. say: what was found. found: a bit for each event that is complete
std::vector<uint8_t> bank_make(const std::vector<std::pair<std::string, std::vector<uint8_t>>> &files, const std::vector<std::pair<uint32_t, uint32_t>> &events, uint32_t bank, bool plain, std::string *say, uint32_t *found);
bool bank_load(uint8_t *base, const std::vector<uint8_t> &b, uint32_t id); int bank_state(); // 1 on its way, 2 there, 3 not taken
