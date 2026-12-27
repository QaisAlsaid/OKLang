#include <stdio.h>

#include "okarray.h"
#include "okobject.h"
#include "okutils.h"
#include "okvalue.h"

void value_debug_print(value p_value) {
  if (IS_VALUE_NUMBER(p_value)) {
    printf("%g", VALUE_AS_NUMBER(p_value));
  } else if (IS_VALUE_BOOL(p_value)) {
    printf("%s", VALUE_AS_BOOL(p_value) ? "true" : "false");
  } else if (IS_VALUE_USER(p_value)) {
    printf("%p", VALUE_AS_USER_PTR(p_value));
  } else if (IS_VALUE_OBJECT(p_value)) {
    object_debug_print(VALUE_AS_OBJECT(p_value));
  } else {
    printf("null");
  }
}

ARRAY_DEFINE(value_array, value, ARRAY_DEFAULT_TYPE_DEINIT)

typedef union pun {
  double d;
  uint64_t b;
} pun;

inline static uint64_t normalize_num_bits(value p_value) {
  pun n = {VALUE_AS_NUMBER(p_value)};
  if (n.d == 0.0) {
    n.d = 0.0;
  }
  return n.d;
}

static hash_t value_hash(value p_value) {
  uint64_t raw = 0;
  if (IS_VALUE_NUMBER(p_value)) {
    raw = normalize_num_bits(p_value);
  } else if (IS_VALUE_INT(p_value)) {
    raw = (pun){(double)VALUE_AS_INT(p_value)}.b;
  } else if (IS_VALUE_STRING(p_value)) {
    // TODO: intern and cache hash, or just splitmix the pointers
    raw = default_hash_str(ok_create_string_view_from_string(VALUE_AS_STRING(p_value)->string));
    raw ^= TAG_OBJECT_MASK;
  } else {
    raw = p_value;
  }
  return splitmix64(raw);
}

static bool values_equal(value p_lhs, value p_rhs) {
  if (IS_VALUE_NUMBER(p_lhs)) {
    if (IS_VALUE_NUMBER(p_rhs)) {
      return normalize_num_bits(p_lhs) == normalize_num_bits(p_rhs);
    } else if (IS_VALUE_INT(p_rhs)) {
      return normalize_num_bits(p_lhs) == (pun){(double)VALUE_AS_INT(p_rhs)}.b;
    } else {
      return false;
    }
  } else if (IS_VALUE_INT(p_lhs)) {
    if (IS_VALUE_NUMBER(p_rhs)) {
      return (pun){(double)VALUE_AS_INT(p_lhs)}.b == normalize_num_bits(p_rhs);
    } else if (IS_VALUE_INT(p_rhs)) {
      return (pun){VALUE_AS_INT(p_lhs)}.b == (pun){VALUE_AS_INT(p_rhs)}.b;
    } else {
      return false;
    }
  } else if (IS_VALUE_STRING(p_lhs) && IS_VALUE_STRING(p_rhs)) {
    // TODO: intern and pointer compare
    const string lhs = VALUE_AS_STRING(p_lhs)->string;
    const string rhs = VALUE_AS_STRING(p_rhs)->string;
    return string_get_length(&lhs) == string_get_length(&rhs) && strcmp(lhs.chars, rhs.chars) == 0;
  }
  return p_lhs == p_rhs;
}

#define VM_IS_KEY_EMPTY(key, userdata) (IS_VALUE_STRICTLY_EMPTY_MARKER(key))
#define VM_KEY_SET_EMPTY(key, userdata) (*key = EMPTY_MARKER_AS_VALUE())
#define VM_PROBE_HASH(probe, userdata) (value_hash(probe))
#define VM_PROBE_MATCHES(probe, key, userdata) values_equal(probe, key)
#define VM_KEY_CLONE(probe, userdata) (probe)
#define VM_DEINIT(_, userdata)

MAP_DEFINE(value_map,
           value,
           value,
           value,
           hash_t,
           VM_IS_KEY_EMPTY,
           VM_KEY_SET_EMPTY,
           VM_KEY_CLONE,
           VM_DEINIT,
           VM_DEINIT,
           VM_PROBE_HASH,
           VM_PROBE_MATCHES)
