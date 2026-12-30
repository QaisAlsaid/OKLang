#include "okstd.h"
#include "ok/ok.h"
#include "okobject.h"
#include "okobject_store.h"
#include <float.h>
#include <math.h>

#define SV(x) ok_create_string_view(x, OK_STRING_VIEW_CALCULATE_LENGTH, true)

ok_value builtin_num_nan(ok* p_ok, uint8_t p_argc, const ok_value* p_argv) {
  (void)p_ok;
  (void)p_argc;
  (void)p_argv;
  ASSERT(ok_value_is_type(p_argv[0]));
  return ok_value_num(NAN);
}

ok_value builtin_num_inf(ok* p_ok, uint8_t p_argc, const ok_value* p_argv) {
  (void)p_ok;
  (void)p_argc;
  (void)p_argv;
  ASSERT(ok_value_is_type(p_argv[0]));
  return ok_value_num(INFINITY);
}

ok_value builtin_num_is_nan(ok* p_ok, uint8_t p_argc, const ok_value* p_argv) {
  (void)p_ok;
  (void)p_argc;
  ASSERT(ok_value_is_num(p_argv[0]));
  return ok_value_bool(isnan(ok_value_as_num(p_argv[0])));
}

ok_value builtin_num_is_inf(ok* p_ok, uint8_t p_argc, const ok_value* p_argv) {
  (void)p_ok;
  (void)p_argc;
  ASSERT(ok_value_is_num(p_argv[0]));
  return ok_value_bool(isinf(ok_value_as_num(p_argv[0])));
}

ok_value builtin_arr_len(ok* p_ok, uint8_t p_argc, const ok_value* p_argv) {
  (void)p_ok;
  (void)p_argc;
  ASSERT(IS_VALUE_ARR(p_argv[0]));
  object_array* arr = VALUE_AS_ARR(p_argv[0]);
  return ok_value_num((double)arr->array.count);
}

ok_value builtin_arr_push(ok* p_ok, uint8_t p_argc, const ok_value* p_argv) {
  (void)p_ok;
  (void)p_argc;
  ASSERT(IS_VALUE_ARR(p_argv[0]));
  object_array* arr = VALUE_AS_ARR(p_argv[0]);
  if (!value_array_append(&arr->array, p_argv[1])) {
    ok_native_error(p_ok, SV("out of memory: failed to push to array."));
    return ok_value_nil();
  }
  return ok_value_nil();
}

ok_value builtin_arr_pop(ok* p_ok, uint8_t p_argc, const ok_value* p_argv) {
  (void)p_ok;
  (void)p_argc;
  ASSERT(IS_VALUE_ARR(p_argv[0]));
  object_array* arr = VALUE_AS_ARR(p_argv[0]);
  ok_value ret = ok_value_nil();
  if (arr->array.count > 0) {
    ret = arr->array.data[arr->array.count - 1];
  }
  if (!value_array_pop(&arr->array)) {
    ok_native_error(p_ok, SV("out of bounds: can't pop from empty array."));
    return ok_value_nil();
  }
  return ret;
}

ok_value builtin_map_len(ok* p_ok, uint8_t p_argc, const ok_value* p_argv) {
  (void)p_ok;
  (void)p_argc;
  ASSERT(IS_VALUE_MAP(p_argv[0]));
  object_map* map = VALUE_AS_MAP(p_argv[0]);
  return ok_value_num((double)map->map.count);
}

ok_value builtin_map_has(ok* p_ok, uint8_t p_argc, const ok_value* p_argv) {
  (void)p_ok;
  (void)p_argc;
  ASSERT(IS_VALUE_MAP(p_argv[0]));
  object_map* map = VALUE_AS_MAP(p_argv[0]);
  return ok_value_bool(value_map_get(&map->map, p_argv[1]) != NULL);
}

ok_value builtin_map_remove(ok* p_ok, uint8_t p_argc, const ok_value* p_argv) {
  (void)p_ok;
  (void)p_argc;
  ASSERT(IS_VALUE_MAP(p_argv[0]));
  object_map* map = VALUE_AS_MAP(p_argv[0]);
  return ok_value_bool(value_map_remove(&map->map, p_argv[1]));
}

static ok_value builtin_str_len(ok* p_ok, uint8_t p_argc, const ok_value* p_argv) {
  (void)p_ok;
  (void)p_argc;
  ASSERT(ok_value_is_str(p_argv[0]));
  const ok_cstring_view str = ok_value_as_str(p_argv[0]);
  return ok_value_num((double)ok_cstring_view_get_length(&str));
}

static ok_value builtin_type_of(ok* p_ok, uint8_t p_argc, const ok_value* p_argv) {
  (void)p_argc;
  ASSERT(ok_value_is_type(p_argv[0]));
  return ok_value_type_of(p_ok, p_argv[1]);
}

static ok_value builtin_type_name(ok* p_ok, uint8_t p_argc, const ok_value* p_argv) {
  (void)p_argc;
  ASSERT(ok_value_is_type(p_argv[0]));
  if (!ok_value_is_type(p_argv[1])) {
    ok_native_error(p_ok, SV("expected 'type' as argument."));
    return ok_value_nil();
  }
  return OBJECT_AS_VALUE(VALUE_AS_TYPE(p_argv[1])->name);
}

bool std_init(ok* p_ok, allocators* p_alloc, object_store* p_store) {
  (void)p_alloc;
  bool status = true;

  {
    ok_value nil = ok_value_type(p_ok, SV("nil"));
    status &= ok_type_freeze(nil);
    object_store_set_primitive(p_store, PRIMITIVE_NIL, VALUE_AS_TYPE(nil));
    status &= ok_global_define(p_ok, SV("nil"), nil, false);
  }

  {
    ok_value boolean = ok_value_type(p_ok, SV("bool"));
    status &= ok_type_freeze(boolean);
    object_store_set_primitive(p_store, PRIMITIVE_BOOL, VALUE_AS_TYPE(boolean));
    status &= ok_global_define(p_ok, SV("bool"), boolean, false);
  }

  {
    ok_value num = ok_value_type(p_ok, SV("num"));
    status &= ok_type_attach_static_property(p_ok, num, SV("nan"), builtin_num_nan, NULL);
    status &= ok_type_attach_static_property(p_ok, num, SV("inf"), builtin_num_inf, NULL);
    status &= ok_type_attach_fn(p_ok, num, SV("is_nan"), 1, builtin_num_is_nan);
    status &= ok_type_attach_fn(p_ok, num, SV("is_inf"), 1, builtin_num_is_inf);
    status &= ok_type_freeze(num);
    object_store_set_primitive(p_store, PRIMITIVE_NUM, VALUE_AS_TYPE(num));
    status &= ok_global_define(p_ok, SV("num"), num, false);
  }

  {
    ok_value ptr = ok_value_type(p_ok, SV("ptr"));
    status &= ok_type_freeze(ptr);
    object_store_set_primitive(p_store, PRIMITIVE_USER, VALUE_AS_TYPE(ptr));
    status &= ok_global_define(p_ok, SV("ptr"), ptr, false);
  }

  {
    ok_value arr = ok_value_type(p_ok, SV("arr"));
    status &= ok_type_attach_property(p_ok, arr, SV("len"), builtin_arr_len, NULL);
    status &= ok_type_attach_fn(p_ok, arr, SV("push"), 2, builtin_arr_push);
    status &= ok_type_attach_fn(p_ok, arr, SV("pop"), 1, builtin_arr_pop);
    status &= ok_type_freeze(arr);
    object_store_set_builtin(p_store, OBJ_ARRAY, VALUE_AS_TYPE(arr));
    status &= ok_global_define(p_ok, SV("arr"), arr, false);
  }

  {
    ok_value map = ok_value_type(p_ok, SV("map"));
    status &= ok_type_attach_property(p_ok, map, SV("len"), builtin_map_len, NULL);
    status &= ok_type_attach_fn(p_ok, map, SV("has"), 2, builtin_map_has);
    status &= ok_type_attach_fn(p_ok, map, SV("remove"), 2, builtin_map_remove);
    status &= ok_type_freeze(map);
    object_store_set_builtin(p_store, OBJ_MAP, VALUE_AS_TYPE(map));
    status &= ok_global_define(p_ok, SV("map"), map, false);
  }

  {
    ok_value str = ok_value_type(p_ok, SV("str"));
    status &= ok_type_attach_property(p_ok, str, SV("len"), builtin_str_len, NULL);
    status &= ok_type_freeze(str);
    object_store_set_builtin(p_store, OBJ_STRING, VALUE_AS_TYPE(str));
    status &= ok_global_define(p_ok, SV("str"), str, false);
  }

  {
    ok_value fn = ok_value_type(p_ok, SV("fn"));
    status &= ok_type_freeze(fn);
    object_store_set_builtin(p_store, OBJ_CLOSURE, VALUE_AS_TYPE(fn));
    object_store_set_builtin(p_store, OBJ_NATIVE_FUNCTION, VALUE_AS_TYPE(fn));
    object_store_set_builtin(p_store, OBJ_ARMED_METHOD, VALUE_AS_TYPE(fn));
    status &= ok_global_define(p_ok, SV("fn"), fn, false);
  }

  {
    ok_value type = ok_value_type(p_ok, SV("type"));
    status &= ok_type_attach_static_fn(p_ok, type, SV("of"), 2, builtin_type_of);
    status &= ok_type_attach_static_fn(p_ok, type, SV("name"), 2, builtin_type_name);
    status &= ok_type_freeze(type);
    object_store_set_builtin(p_store, OBJ_TYPE, VALUE_AS_TYPE(type));
    status &= ok_global_define(p_ok, SV("type"), type, false);
  }

  {
    ok_value native = ok_value_type(p_ok, SV("native"));
    status &= ok_type_freeze(native);
    object_store_set_builtin(p_store, OBJ_NATIVE_INSTANCE, VALUE_AS_TYPE(native));
  }
  return status;
}
