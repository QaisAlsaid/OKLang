#ifndef OK_UTILS_H
#define OK_UTILS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "okfwd.h"
#include "okstring.h"

void encode_int(uint8_t* p_bytes, const uint8_t p_bytes_count, const uint64_t p_value);
uint64_t decode_int(const uint8_t* p_bytes, const uint8_t p_bytes_count);

string asprint(allocators* p_alloc, const char* p_fmt, ...);

inline static hash_t fnv1a_hash_str(const ok_string_view p_str, hash_t p_hash) {
  for (uint64_t i = 0; i < ok_string_view_get_length(&p_str); ++i) {
    p_hash ^= (uint8_t)p_str.chars[i] * 1099511628211ULL;
  }
  return p_hash;
}

inline static hash_t default_hash_str(const ok_string_view p_str) {
  return fnv1a_hash_str(p_str, 14695981039346656037ULL);
}

inline static hash_t hash_combine(const hash_t p_first, hash_t p_second) {
  return p_first ^ (p_second + 0x9e3779b9 + (p_first << 6) + (p_first >> 2));
}

static inline uint64_t splitmix64(uint64_t z) {
  z = (z ^ (z >> 30)) * UINT64_C(0xBF58476D1CE4E5B9);
  z = (z ^ (z >> 27)) * UINT64_C(0x94D049BB133111EB);
  return z ^ (z >> 31);
}

#endif // OK_UTILS_H
