#include <stdio.h>
#include <stdlib.h>

#include "okobject.h"
#include "okobject_store.h"

#define MM_IS_KEY_EMPTY(key, userdata) ((key) == NULL)
#define MM_KEY_SET_EMPTY(key, userdata) (*(key) = NULL)
// TODO: when interning either use the cached hash or pointer identity
#define MM_PROBE_HASH(probe, userdata) (default_hash_str(ok_create_string_view_from_string((probe)->string)))
#define MM_PROBE_MATCHES(probe, key, userdata)                                                                         \
  (string_get_length(&((probe)->string)) == string_get_length(&((key)->string)) &&                                     \
   memcmp((key)->string.chars, (probe)->string.chars, string_get_length(&(probe)->string)) == 0)
#define MM_KEY_CLONE(probe, userdata) (probe)
#define MM_DEINIT(value, userdata)

MAP_DEFINE(member_map,
           object_string*,
           member,
           object_string*,
           hash_t,
           MM_IS_KEY_EMPTY,
           MM_KEY_SET_EMPTY,
           MM_KEY_CLONE,
           MM_DEINIT,
           MM_DEINIT,
           MM_PROBE_HASH,
           MM_PROBE_MATCHES)

ARRAY_DEFINE(native_property_array, native_property, ARRAY_DEFAULT_TYPE_DEINIT)

static void object_init(object* p_object, uint32_t p_type) {
  p_object->info = p_type & 0x00ffffff;
  p_object->next = NULL;
}

static void object_deinit(object* p_object) {
  (void)p_object;
}

uint32_t object_get_type(object* p_object) {
  return p_object->info & 0x00ffffff;
}

typedef enum {
  OBJECT_FLAG_MARKED = 0,
} object_flags;

bool object_is_marked(object* p_object) {
  return (p_object->info & (UINT32_C(1) << (24 + OBJECT_FLAG_MARKED))) != 0;
}

void object_set_marked(object* p_object, bool p_marked) {
  const uint32_t mask = UINT32_C(1) << (24 + OBJECT_FLAG_MARKED);
  p_object->info = p_marked ? p_object->info | mask : p_object->info & ~mask;
}

static bool object_string_init(object_string* p_object_string, const ok_string_view p_string, object_specs* p_specs) {
  object_init(&p_object_string->object, OBJ_STRING);
  p_object_string->string = create_string_from_string_view(p_string, p_specs->alloc);
  return p_object_string->string.chars != NULL && p_string.info != STRING_ERROR;
}

static void object_string_deinit(object_string* p_object_string, object_specs* p_specs) {
  string_deinit(&p_object_string->string, p_specs->alloc);
  object_deinit(&p_object_string->object);
}

object_string* create_object_string(const ok_string_view p_string, object_specs* p_specs) {
  object_string* object_str = (object_string*)p_specs->alloc->allocate(p_specs->alloc, sizeof(object_string));
  if (object_str == NULL) {
    return NULL;
  }
  if (!object_string_init(object_str, p_string, p_specs)) {
    p_specs->alloc->release(p_specs->alloc, object_str);
    return NULL;
  }
  object_store_append(p_specs->store, (object*)object_str);
  return object_str;
}

static void object_function_init(object_function* p_object_function,
                                 object_string* p_name,
                                 ok_string_view p_source_path,
                                 uint16_t p_arity,
                                 object_specs* p_specs) {
  object_init(&p_object_function->object, OBJ_FUNCTION);
  p_object_function->name = p_name;
  p_object_function->arity = p_arity;
  p_object_function->registers = 0;
  upvalue_descriptor_array_init(&p_object_function->upvalues, p_specs->alloc, NULL);
  chunk_init(&p_object_function->chunk, p_specs->alloc, p_source_path);
}

static void object_function_deinit(object_function* p_object_function, object_specs* p_specs) {
  (void)p_specs;
  chunk_deinit(&p_object_function->chunk);
  upvalue_descriptor_array_deinit(&p_object_function->upvalues);
  p_object_function->arity = 0;
  p_object_function->name = NULL;
  object_deinit(&p_object_function->object);
}

object_function*
create_object_function(object_string* p_name, ok_string_view p_source_path, uint16_t p_arity, object_specs* p_specs) {
  object_function* object_fu = (object_function*)p_specs->alloc->allocate(p_specs->alloc, sizeof(object_function));
  if (object_fu == NULL) {
    return NULL;
  }
  object_function_init(object_fu, p_name, p_source_path, p_arity, p_specs);
  object_store_append(p_specs->store, (object*)object_fu);
  return object_fu;
}

ARRAY_DEFINE(upvalue_array, object_upvalue*, ARRAY_DEFAULT_TYPE_DEINIT)
ARRAY_DEFINE(upvalue_descriptor_array, upvalue_descriptor, ARRAY_DEFAULT_TYPE_DEINIT)

static bool object_closure_init(object_closure* p_closure, object_function* p_function, object_specs* p_specs) {
  object_init(&p_closure->object, OBJ_CLOSURE);
  p_closure->function = p_function;
  upvalue_array_init(&p_closure->upvalues, p_specs->alloc, NULL);
  return upvalue_array_grow(&p_closure->upvalues, p_function->upvalues.count);
}

static void object_closure_deinit(object_closure* p_closure, object_specs* p_specs) {
  (void)p_specs;
  upvalue_array_deinit(&p_closure->upvalues);
  p_closure->function = NULL;
  object_deinit(&p_closure->object);
}

object_closure* create_object_closure(object_function* p_function, object_specs* p_specs) {
  object_closure* closure = (object_closure*)p_specs->alloc->allocate(p_specs->alloc, sizeof(object_closure));
  if (closure == NULL) {
    return NULL;
  }
  if (!object_closure_init(closure, p_function, p_specs)) {
    p_specs->alloc->release(p_specs->alloc, closure);
    return NULL;
  }
  object_store_append(p_specs->store, (object*)closure);
  return closure;
}

static void object_upvalue_init(object_upvalue* p_object_upvalue, uint32_t p_location, object_specs* p_specs) {
  (void)p_specs;
  object_init(&p_object_upvalue->object, OBJ_UPVALUE);
  p_object_upvalue->info = p_location & 0x00ffffff;
  p_object_upvalue->next = NULL;
  p_object_upvalue->closed = NULL_AS_VALUE();
}

static void object_upvalue_deinit(object_upvalue* p_object_upvalue, object_specs* p_specs) {
  (void)p_specs;
  p_object_upvalue->closed = NULL_AS_VALUE();
  p_object_upvalue->next = NULL;
  p_object_upvalue->info = 0;
  object_deinit(&p_object_upvalue->object);
}

void object_upvalue_set_location(object_upvalue* p_upvalue, uint32_t p_location) {
  p_upvalue->info = (p_upvalue->info & 0xff000000) | (p_location & 0x00ffffff);
}

void object_upvalue_set_closed(object_upvalue* p_upvalue) {
  p_upvalue->info |= UINT32_C(1) << 24;
}

uint32_t object_upvalue_get_location(object_upvalue* p_upvalue) {
  return p_upvalue->info & 0x00ffffff;
}

bool object_upvalue_is_closed(object_upvalue* p_upvalue) {
  return (p_upvalue->info & (UINT32_C(1) << 24)) != 0;
}

value* object_upvalue_get_value(object_upvalue* p_upvalue, value* p_frame_window) {
  if (object_upvalue_is_closed(p_upvalue)) {
    return &p_upvalue->closed;
  }
  return &p_frame_window[object_upvalue_get_location(p_upvalue)];
}

object_upvalue* create_object_upvalue(uint32_t p_location, object_specs* p_specs) {
  object_upvalue* object_up = (object_upvalue*)p_specs->alloc->allocate(p_specs->alloc, sizeof(object_upvalue));
  if (object_up == NULL) {
    return NULL;
  }
  object_upvalue_init(object_up, p_location, p_specs);
  object_store_append(p_specs->store, (object*)object_up);
  return object_up;
}

void object_native_instance_init(object_native_instance* p_native_instance,
                                 object_type* p_type,
                                 void* p_userdata,
                                 ok_native_destructor p_destructor,
                                 ok_native_tracer p_tracer,
                                 object_specs* p_specs) {
  (void)p_specs;
  object_init(&p_native_instance->object, OBJ_NATIVE_INSTANCE);
  p_native_instance->type = p_type;
  p_native_instance->userdata = p_userdata;
  p_native_instance->destructor = p_destructor;
  p_native_instance->tracer = p_tracer;
}

void object_native_instance_deinit(object_native_instance* p_native_instance, object_specs* p_specs) {
  (void)p_specs;
  if (p_native_instance->destructor) {
    p_native_instance->destructor(p_native_instance->userdata);
  }
  p_native_instance->userdata = NULL;
  p_native_instance->type = NULL;
  object_deinit(&p_native_instance->object);
}
object_native_instance* create_object_native_instance_allocated(size_t p_size,
                                                                object_type* p_type,
                                                                ok_native_destructor p_destructor,
                                                                ok_native_tracer p_tracer,
                                                                object_specs* p_specs) {
  object_native_instance* native_instance =
      (object_native_instance*)p_specs->alloc->allocate(p_specs->alloc, sizeof(object_native_instance) + p_size);
  if (native_instance == NULL) {
    return NULL;
  }
  void* userdata = (p_size > 0) ? (void*)(native_instance + 1) : NULL;
  object_native_instance_init(native_instance, p_type, userdata, p_destructor, p_tracer, p_specs);
  object_store_append(p_specs->store, (object*)native_instance);
  return native_instance;
}

object_native_instance* create_object_native_instance_wrapped(void* p_userdata,
                                                              object_type* p_type,
                                                              ok_native_destructor p_destructor,
                                                              ok_native_tracer p_tracer,
                                                              object_specs* p_specs) {
  object_native_instance* native_instance =
      (object_native_instance*)p_specs->alloc->allocate(p_specs->alloc, sizeof(object_native_instance));
  if (native_instance == NULL) {
    return NULL;
  }
  object_native_instance_init(native_instance, p_type, p_userdata, p_destructor, p_tracer, p_specs);
  object_store_append(p_specs->store, (object*)native_instance);
  return native_instance;
}

void object_native_function_init(object_native_function* p_native_function,
                                 object_string* p_name,
                                 uint16_t p_arity,
                                 ok_native_fn p_cb,
                                 object_specs* p_specs) {
  (void)p_specs;
  object_init(&p_native_function->object, OBJ_NATIVE_FUNCTION);
  p_native_function->name = p_name;
  p_native_function->arity = p_arity;
  p_native_function->function = p_cb;
}

void object_native_function_deinit(object_native_function* p_native_function, object_specs* p_specs) {
  (void)p_specs;
  p_native_function->arity = 0;
  p_native_function->function = NULL;
  p_native_function->name = NULL;
  object_deinit(&p_native_function->object);
}

object_native_function*
create_object_native_function(object_string* p_name, uint16_t p_arity, ok_native_fn p_cb, object_specs* p_specs) {
  object_native_function* native_function =
      (object_native_function*)p_specs->alloc->allocate(p_specs->alloc, sizeof(object_native_function));
  if (native_function == NULL) {
    return NULL;
  }
  object_native_function_init(native_function, p_name, p_arity, p_cb, p_specs);
  object_store_append(p_specs->store, (object*)native_function);
  return native_function;
}

bool object_array_init(object_array* p_array, const value* p_values, const uint32_t p_count, object_specs* p_specs) {
  object_init(&p_array->object, OBJ_ARRAY);
  value_array_init(&p_array->array, p_specs->alloc, NULL);
  if (!value_array_append_n(&p_array->array, p_values, p_count)) {
    return false;
  }
  return true;
}

void object_array_deinit(object_array* p_array, object_specs* p_specs) {
  (void)p_specs;
  value_array_deinit(&p_array->array);
  object_deinit(&p_array->object);
}

object_array* create_object_array(const value* p_values, const uint32_t p_count, object_specs* p_specs) {
  object_array* arr = p_specs->alloc->allocate(p_specs->alloc, sizeof(object_array));
  if (arr == NULL) {
    return NULL;
  }
  if (!object_array_init(arr, p_values, p_count, p_specs)) {
    p_specs->alloc->release(p_specs->alloc, arr);
    return NULL;
  }
  object_store_append(p_specs->store, (object*)arr);
  return arr;
}

bool object_map_init(object_map* p_map, const value* p_entries, const uint32_t p_entries_count, object_specs* p_specs) {
  object_init(&p_map->object, OBJ_MAP);
  value_map_init(&p_map->map, p_specs->alloc, NULL);
  // if (!value_map_ensure(&p_map->map, p_entries_count * 2)) {
  //   return false;
  // }

  for (uint32_t i = 0; i < p_entries_count; ++i) {
    const value key = p_entries[i * 2];
    const value value = p_entries[i * 2 + 1];
    if (!value_map_set(&p_map->map, key, value)) {
      value_map_deinit(&p_map->map);
      return false;
    }
  }
  return true;
}

void object_map_deinit(object_map* p_map, object_specs* p_specs) {
  (void)p_specs;
  value_map_deinit(&p_map->map);
  object_deinit(&p_map->object);
}

object_map* create_object_map(const value* p_entries, const uint32_t p_entries_count, object_specs* p_specs) {
  object_map* map = p_specs->alloc->allocate(p_specs->alloc, sizeof(object_map));
  if (map == NULL) {
    return NULL;
  }
  if (!object_map_init(map, p_entries, p_entries_count, p_specs)) {
    p_specs->alloc->release(p_specs->alloc, map);
    return NULL;
  }
  object_store_append(p_specs->store, (object*)map);
  return map;
}

bool object_type_init(object_type* p_type, object_string* p_name, type_flags p_flags, object_specs* p_specs) {
  object_init(&p_type->object, OBJ_TYPE);
  p_type->name = p_name;
  p_type->properties_count = 0;
  p_type->flags = p_flags & ~TYPE_FLAG_FROZEN;
  member_map_init(&p_type->members, p_specs->alloc, NULL);
  value_array_init(&p_type->methods, p_specs->alloc, NULL);
  native_property_array_init(&p_type->native_properties, p_specs->alloc, NULL);
  if (!value_array_append(&p_type->methods, NULL_AS_VALUE())) {
    return false;
  }
  return true;
}

void object_type_deinit(object_type* p_type, object_specs* p_specs) {
  (void)p_specs;
  native_property_array_deinit(&p_type->native_properties);
  value_array_deinit(&p_type->methods);
  member_map_deinit(&p_type->members);
  p_type->flags = TYPE_FLAG_INCOMPLETE;
  p_type->properties_count = 0;
  p_type->name = NULL;
  object_deinit(&p_type->object);
}

#define MEMBERES_MAX UINT16_MAX

bool object_type_set_ctor(object_type* p_type, value p_ctor) {
  if (!IS_VALUE_STRICTLY_NIL(p_type->methods.data[0])) {
    return false;
  }
  p_type->methods.data[0] = p_ctor;
  return true;
}

bool object_type_attach_fn(object_type* p_type, object_string* p_name, value p_method, member_flags p_flags) {
  if (object_type_is_frozen(p_type) || p_type->members.count > MEMBERES_MAX - 1) {
    return false;
  }
  if (member_map_get(&p_type->members, p_name) != NULL || !value_array_append(&p_type->methods, p_method)) {
    return false;
  }
  member m = {p_type->methods.count - 1, {MEMBER_KIND_FN}, {p_flags}};
  if (!member_map_set(&p_type->members, p_name, m)) {
    value_array_pop(&p_type->methods);
    return false;
  }
  return true;
}

bool object_type_attach_native_property(object_type* p_type,
                                        object_string* p_name,
                                        native_property p_property,
                                        member_flags p_flags) {
  if (object_type_is_frozen(p_type) || (p_type->flags & TYPE_FLAG_NATIVE) == 0 ||
      p_type->members.count > MEMBERES_MAX - 1 || p_property.getter == NULL) {
    return false;
  }
  if (member_map_get(&p_type->members, p_name) != NULL ||
      !native_property_array_append(&p_type->native_properties, p_property)) {
    return false;
  }
  member m = {p_type->native_properties.count - 1, {MEMBER_KIND_NATIVE_PROPERTY}, {p_flags}};
  if (!member_map_set(&p_type->members, p_name, m)) {
    native_property_array_pop(&p_type->native_properties);
    return false;
  }
  return true;
}

bool object_type_attach_property(object_type* p_type, object_string* p_name, uint16_t* p_index, member_flags p_flags) {
  if (object_type_is_frozen(p_type) || (p_type->flags & TYPE_FLAG_NATIVE) != 0 ||
      p_type->members.count > MEMBERES_MAX - 1) {
    return false;
  }
  if (member_map_get(&p_type->members, p_name) != NULL) {
    return false;
  }
  member m = {p_type->properties_count + 1, {MEMBER_KIND_PROPERTY}, {p_flags}};
  if (!member_map_set(&p_type->members, p_name, m)) {
    return false;
  }
  if (p_index != NULL) {
    *p_index = p_type->properties_count;
  }
  p_type->properties_count++;
  return true;
}

bool object_type_is_frozen(object_type* p_type) {
  return (p_type->flags & TYPE_FLAG_FROZEN) != 0;
}

void object_type_freeze(object_type* p_type) {
  p_type->flags |= TYPE_FLAG_FROZEN & ~TYPE_FLAG_INCOMPLETE;
}

object_type* create_object_type(object_string* p_name, type_flags p_flags, object_specs* p_specs) {
  object_type* type = (object_type*)p_specs->alloc->allocate(p_specs->alloc, sizeof(object_type));
  if (type == NULL) {
    return NULL;
  }
  if (!object_type_init(type, p_name, p_flags, p_specs)) {
    p_specs->alloc->release(p_specs->alloc, type);
    return NULL;
  }
  object_store_append(p_specs->store, (object*)type);
  return type;
}

bool object_armed_fn_init(object_armed_fn* p_armed, value p_receiver, value p_method, object_specs* p_specs) {
  (void)p_specs;
  object_init(&p_armed->object, OBJ_ARMED_FN);
  p_armed->receiver = p_receiver;
  p_armed->method = p_method;
  return true;
}

void object_armed_fn_deinit(object_armed_fn* p_armed, object_specs* p_specs) {
  (void)p_specs;
  p_armed->receiver = NULL_AS_VALUE();
  p_armed->method = NULL_AS_VALUE();
  object_deinit(&p_armed->object);
}

object_armed_fn* create_object_armed_fn(value p_receiver, value p_method, object_specs* p_specs) {
  object_armed_fn* armed = (object_armed_fn*)p_specs->alloc->allocate(p_specs->alloc, sizeof(object_armed_fn));
  if (armed == NULL) {
    return NULL;
  }
  if (!object_armed_fn_init(armed, p_receiver, p_method, p_specs)) {
    p_specs->alloc->release(p_specs->alloc, armed);
  }
  object_store_append(p_specs->store, (object*)armed);
  return armed;
}

void object_dispatch_deinit(object* p_object, object_specs* p_specs) {
  switch (object_get_type(p_object)) {
  case OBJ_STRING:
    object_string_deinit((object_string*)p_object, p_specs);
    break;
  case OBJ_FUNCTION:
    object_function_deinit((object_function*)p_object, p_specs);
    break;
  case OBJ_CLOSURE:
    object_closure_deinit((object_closure*)p_object, p_specs);
    break;
  case OBJ_UPVALUE:
    object_upvalue_deinit((object_upvalue*)p_object, p_specs);
    break;
  case OBJ_NATIVE_INSTANCE:
    object_native_instance_deinit((object_native_instance*)p_object, p_specs);
    break;
  case OBJ_NATIVE_FUNCTION:
    object_native_function_deinit((object_native_function*)p_object, p_specs);
    break;
  case OBJ_ARRAY:
    object_array_deinit((object_array*)p_object, p_specs);
    break;
  case OBJ_MAP:
    object_map_deinit((object_map*)p_object, p_specs);
    break;
  case OBJ_ARMED_FN:
    object_armed_fn_deinit((object_armed_fn*)p_object, p_specs);
    break;
  case OBJ_TYPE:
    object_type_deinit((object_type*)p_object, p_specs);
    break;
  }
}

void objects_list_deinit(object* p_head, object_specs* p_specs) {
  while (p_head != NULL) {
    object* temp = p_head->next; // copy now since object_deinit nullifies the next pointer.
    object_dispatch_deinit(p_head, p_specs);
    p_specs->alloc->release(p_specs->alloc, p_head);
    p_head = temp;
  }
}

void object_debug_print(object* p_object) {
  switch (object_get_type(p_object)) {
  case OBJ_STRING: {
    printf("%s", ((object_string*)p_object)->string.chars);
    break;
  }
  case OBJ_FUNCTION: {
    object_function* fu = (object_function*)p_object;
    printf("<fu %s a: %d>", fu->name->string.chars, fu->arity);
    break;
  }
  case OBJ_CLOSURE: {
    object_closure* closure = (object_closure*)p_object;
    printf("<closure %s a: %d u: %zu>",
           closure->function->name->string.chars,
           closure->function->arity,
           closure->function->upvalues.count);
    break;
  }
  case OBJ_UPVALUE: {
    printf("<upvalue %p>", (void*)p_object);
    break;
  }
  case OBJ_NATIVE_INSTANCE: {
    printf("<native instance %p>", ((object_native_instance*)p_object)->userdata);
    break;
  }
  case OBJ_NATIVE_FUNCTION: {
    object_native_function* fu = (object_native_function*)p_object;
    printf("<native function %s a: %d %p>", fu->name->string.chars, fu->arity, (void*)(uintptr_t)fu->function);
    break;
  }
  case OBJ_ARRAY: {
    object_array* arr = (object_array*)p_object;
    printf("<array %p l: %zu>", (void*)p_object, arr->array.count);
    break;
  }
  case OBJ_MAP: {
    object_map* map = (object_map*)p_object;
    printf("<map %p l: %zu>", (void*)p_object, map->map.count);
    break;
  }
  case OBJ_ARMED_FN: {
    object_armed_fn* armed = (object_armed_fn*)p_object;
    printf("<armed method %p r: ", (void*)p_object);
    value_debug_print(armed->receiver);
    printf(" m: ");
    value_debug_print(armed->method);
    break;
  }
  case OBJ_TYPE: {
    object_type* type = (object_type*)p_object;
    printf("<type %p %s>", (void*)p_object, type->name->string.chars);
    break;
  }
  }
}
