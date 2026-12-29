#include "okobject_store.h"
#include "okobject.h"

void object_store_init(object_store* p_store, allocators* p_alloc) {
  p_store->objects = NULL;
  p_store->alloc = p_alloc;
  memset(p_store->builtin_types, 0, sizeof(p_store->builtin_types));
  memset(p_store->primitives_types, 0, sizeof(p_store->primitives_types));
}

void object_store_deinit(object_store* p_store) {
  object_specs s = {p_store->alloc, p_store};
  objects_list_deinit(p_store->objects, &s);
}

void object_store_append(object_store* p_store, struct object* p_object) {
  p_object->next = p_store->objects;
  p_store->objects = p_object;
}

object_type* object_store_get_type(object_store* p_store, value p_value) {
  if (IS_VALUE_NUMBER(p_value)) {
    return p_store->primitives_types[PRIMITIVE_NUM];
  }
  switch (VALUE_TAG(p_value)) {
  case TAG_INT_MASK: {
    return p_store->primitives_types[PRIMITIVE_INT];
  }
  case TAG_NULL_MASK: {
    return p_store->primitives_types[PRIMITIVE_NULL];
  }
  case TAG_TRUE_MASK: {
    return p_store->primitives_types[PRIMITIVE_BOOL];
  }
  case TAG_FALSE_MASK: {
    return p_store->primitives_types[PRIMITIVE_BOOL];
  }
  case TAG_USER_MASK: {
    return p_store->primitives_types[PRIMITIVE_USER];
  }
  case TAG_OBJECT_MASK: {
    object* obj = VALUE_AS_OBJECT(p_value);
    const uint32_t type = object_get_type(obj);
    if (type == OBJ_NATIVE_VALUE) {
      object_type* t = ((object_native_value*)obj)->type;
      if (t != NULL) {
        return t;
      }
      return p_store->builtin_types[OBJ_NATIVE_VALUE];
    }
    // TODO: structs
    ASSERT(type < __OBJ__COUNT__);
    return p_store->builtin_types[type];
  }
  }
  return NULL;
}

void object_store_set_primitive(object_store* p_store, const primitive_types p_primitive, object_type* p_type) {
  ASSERT(p_primitive >= 0 && p_primitive < __PRIMITIVE__COUNT__);
  p_store->primitives_types[p_primitive] = p_type;
}

void object_store_set_builtin(object_store* p_store, const object_type_enum p_object_type, object_type* p_type) {
  ASSERT(p_object_type >= 0 && p_object_type < __OBJ__COUNT__);
  p_store->builtin_types[p_object_type] = p_type;
}
