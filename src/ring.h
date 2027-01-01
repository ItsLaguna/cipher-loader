#pragma once
#include <stdint.h>
#include <stddef.h>
bool ring_find(const uint8_t *package, size_t n), ring_start(uint8_t *base); // true: this package has the shader
void ring_at(uint64_t key, const float *place, float radius), ring_off(uint64_t key);
