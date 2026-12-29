#ifndef OK_OBJECT_STORE_H
#define OK_OBJECT_STORE_H

#include <stdbool.h>

#include "okobject.h"
#include "okvalue.h"

struct object_store {
  object* objects;
  allocators* alloc;
  object_type* primitives_types[__PRIMITIVE__COUNT__];
  object_type* builtin_types[__OBJ__COUNT__];
};

void object_store_init(object_store* p_store, allocators* p_alloc);
void object_store_deinit(object_store* p_store);
void object_store_append(object_store* p_store, object* p_object);

object_type* object_store_get_type(object_store* p_store, const value p_value);
void object_store_set_primitive(object_store* p_store, const primitive_types p_primitive, object_type* p_type);
void object_store_set_builtin(object_store* p_store, const object_type_enum p_object_type, object_type* p_type);

#endif // OK_OBJECT_STORE_H
