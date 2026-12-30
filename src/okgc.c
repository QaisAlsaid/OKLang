#include <stdio.h>

#define OK_GC_EXPOSE
#include "okgc.h"

#include "okcompiler.h"
#include "okglobals_store.h"
#include "okobject_store.h"
#include "okvalue.h"
#include "okvm.h"

#if defined(OK_PARANOID)
#define OK_LOG_GC
#endif

// 1mb
#define GC_INITIAL_THRESHOLD (1024 * 1024)
#define GC_GROWTH_FACTOR 2

ARRAY_DEFINE(grays, object*, ARRAY_DEFAULT_TYPE_DEINIT)
ARRAY_DEFINE(roots_free_list, uint32_t, ARRAY_DEFAULT_TYPE_DEINIT)

void gc_init(gc* p_gc, object_store* p_heap, allocators* p_alloc) {
  p_gc->compiler = NULL;
  p_gc->globals_store = NULL;
  p_gc->object_store = p_heap;
  p_gc->vm = NULL;
  p_gc->alloc = p_alloc;
  p_gc->raw_alloc_wrapper = create_raw_allocators_wrapper(p_alloc->raw_allocators);
  p_gc->allocated_bytes = 0;
  p_gc->next = GC_INITIAL_THRESHOLD;
  grays_init(&p_gc->grays, &p_gc->raw_alloc_wrapper, NULL);
  roots_free_list_init(&p_gc->free_list, p_alloc, NULL);
  value_array_init(&p_gc->roots, p_alloc, NULL);
  for (uint32_t i = 0; i < GC_GUARD_MAX; ++i) {
    p_gc->guarded[i] = NULL_AS_VALUE();
  }
  p_gc->guarded_count = 0;
  p_gc->is_paused = false;
  p_gc->is_tracing = false;
}

void gc_deinit(gc* p_gc) {
  grays_deinit(&p_gc->grays);
  roots_free_list_deinit(&p_gc->free_list);
  value_array_deinit(&p_gc->roots);
  for (uint32_t i = 0; i < GC_GUARD_MAX; ++i) {
    p_gc->guarded[i] = NULL_AS_VALUE();
  }
  p_gc->compiler = NULL;
  p_gc->globals_store = NULL;
  p_gc->object_store = NULL;
  p_gc->vm = NULL;
  p_gc->allocated_bytes = 0;
  p_gc->next = GC_INITIAL_THRESHOLD;
  p_gc->guarded_count = 0;
  p_gc->is_paused = true;
  p_gc->is_tracing = false;
}

bool gc_guard_up(gc* p_gc, value p_value) {
  if (p_gc->guarded_count == GC_GUARD_MAX) {
    return false;
  }
  p_gc->guarded[p_gc->guarded_count++] = p_value;
  return true;
}

bool gc_guard_down(gc* p_gc) {
  if (p_gc->guarded_count <= 0) {
    return false;
  }
  p_gc->guarded[p_gc->guarded_count--] = NULL_AS_VALUE();
  return true;
}

void gc_pause(gc* p_gc) {
  p_gc->is_paused = true;
}

void gc_resume(gc* p_gc) {
  p_gc->is_paused = false;
}

uint32_t gc_root(gc* p_gc, value p_value) {
  if (IS_VALUE_STRICTLY_NIL(p_value)) {
    return GC_ROOT_HANDLE_INVALID;
  }
  if (p_gc->free_list.count > 0) {
    uint32_t handle = p_gc->free_list.data[p_gc->free_list.count - 1];
    roots_free_list_pop(&p_gc->free_list);
    p_gc->roots.data[handle] = p_value;
    return handle;
  }
  if (!gc_guard_up(p_gc, p_value)) {
    return GC_ROOT_HANDLE_INVALID;
  }
  if (!value_array_append(&p_gc->roots, p_value)) {
    return GC_ROOT_HANDLE_INVALID;
  }
  VERIFY(gc_guard_down(p_gc));
  return p_gc->roots.count - 1;
}

bool gc_unroot(gc* p_gc, uint32_t p_handle) {
  if (p_handle > p_gc->roots.count) {
    return false; // out of range or invalid
  }
  value* slot = &p_gc->roots.data[p_handle];
  if (IS_VALUE_STRICTLY_NIL(*slot)) {
    return false; // double unroot
  }
  *slot = NULL_AS_VALUE();
  return true;
}

void gc_watch_vm(gc* p_gc, vm* p_vm) {
  p_gc->vm = p_vm;
}

void gc_watch_compiler(gc* p_gc, compiler* p_compiler) {
  p_gc->compiler = p_compiler;
}

void gc_watch_globals(gc* p_gc, globals_store* p_globals) {
  p_gc->globals_store = p_globals;
}

static bool collect(gc* p_gc);
static bool trace(gc* p_gc);

bool gc_collect(gc* p_gc, size_t p_predict, size_t p_old) {
  p_gc->allocated_bytes += p_predict - p_old;

  if (p_gc->is_paused) {
    return true;
  }

  bool result = true;

#ifdef OK_AGGRESSIVE_GC
  result = collect(p_gc);
#endif // OK_AGGRESSIVE_GC

  if (p_gc->allocated_bytes > p_gc->next) {
    result = collect(p_gc);
  }

  return result;
}

static bool mark_object(gc* p_gc, object* p_object) {
  if (p_object == NULL || object_is_marked(p_object)) {
    return true;
  }
  object_set_marked(p_object, true);
#ifdef OK_LOG_GC
  printf("marked object: %p ", (void*)p_object);
  object_debug_print(p_object);
  puts("\n");
#endif
  return grays_append(&p_gc->grays, p_object);
}

static bool mark_value(gc* p_gc, value p_value) {
  if (IS_VALUE_STRICTLY_OBJECT(p_value) && !mark_object(p_gc, VALUE_AS_OBJECT(p_value))) {
    return false;
  }
  return true;
}

bool gc_mark_value(gc* p_gc, value p_value) {
  if (!p_gc->is_tracing) {
    return false;
  }
  return mark_value(p_gc, p_value);
}

static bool mark_roots(gc* p_gc) {
  for (uint32_t i = 0; i < p_gc->roots.count; ++i) {
    value v = p_gc->roots.data[i];
    if (IS_VALUE_STRICTLY_NIL(v)) {
      continue;
    }
    if (!mark_value(p_gc, v)) {
      return false;
    }
  }
  return true;
}

static bool mark_vm(gc* p_gc) {
  vm* vm = p_gc->vm;
  execution_state* exe = vm->current_execution_state;
  for (uint32_t i = 0; i < exe->registers.top; ++i) {
    if (!mark_value(p_gc, exe->registers.array.data[i])) {
      return false;
    }
  }
  for (uint32_t i = 0; i < exe->call_stack.count; ++i) {
    if (!mark_object(p_gc, (object*)exe->call_stack.data[i].closure)) {
      return false;
    }
  }
  for (object_upvalue* up = exe->open_upvalues; up != NULL; up = up->next) {
    if (!mark_object(p_gc, (object*)up)) {
      return false;
    }
  }
  return true;
}

static bool mark_compiler(gc* p_gc) {
  compiler* compiler = p_gc->compiler;
  for (uint32_t i = 0; i < compiler->contexts.count; i++) {
    if (!mark_object(p_gc, (object*)compiler->contexts.data[i].function.function)) {
      return false;
    }
  }
  return true;
}

static bool mark_globals_store(gc* p_gc) {
  for (uint32_t i = 0; i < p_gc->globals_store->global_values.count; ++i) {
    if (!mark_value(p_gc, p_gc->globals_store->global_values.data[i])) {
      return false;
    }
  }
  return true;
}

static bool mark_types(gc* p_gc) {
  for (uint32_t i = 0; i < __PRIMITIVE__COUNT__; ++i) {
    if (!mark_object(p_gc, (object*)p_gc->object_store->primitives_types[i])) {
      return false;
    }
  }
  for (uint32_t i = 0; i < __OBJ__COUNT__; ++i) {
    if (!mark_object(p_gc, (object*)p_gc->object_store->builtin_types[i])) {
      return false;
    }
  }
  return true;
}

static bool mark(gc* p_gc) {
  if (!mark_roots(p_gc)) {
    return false;
  }
  if (!mark_types(p_gc)) {
    return false;
  }
  if (p_gc->vm != NULL && !mark_vm(p_gc)) {
    return false;
  }
  if (p_gc->compiler != NULL && !mark_compiler(p_gc)) {
    return false;
  }
  if (p_gc->globals_store != NULL && !mark_globals_store(p_gc)) {
    return false;
  }
  for (uint8_t i = 0; i < p_gc->guarded_count; ++i) {
    if (!mark_value(p_gc, p_gc->guarded[i])) {
      return false;
    }
  }
  return true;
}

static bool mark_value_array(gc* p_gc, value_array* p_array) {
  for (uint32_t i = 0; i < p_array->count; ++i) {
    if (!mark_value(p_gc, p_array->data[i])) {
      return false;
    }
  }
  return true;
}

static bool mark_value_map(gc* p_gc, value_map* p_map) {
  // TODO: iterator
  for (uint32_t i = 0, c = 0; i < p_map->capacity && c < p_map->count; ++i) {
    const value key = p_map->keys[i];
    if (IS_VALUE_EMPTY_MARKER(key)) {
      continue;
    }
    if (!mark_value(p_gc, key) || !mark_value(p_gc, p_map->values[i])) {
      return false;
    }
    c++;
  }
  return true;
}

static bool mark_members_map(gc* p_gc, member_map* p_map) {
  for (uint32_t i = 0, c = 0; i < p_map->capacity && c < p_map->count; ++i) {
    object_string* key = p_map->keys[i];
    if (key == NULL) {
      continue;
    }
    if (!mark_object(p_gc, (object*)key)) {
      return false;
    }
    c++;
  }
  return true;
}

static bool mark_identifiers(gc* p_gc, identifiers* p_identifiers) {
  for (uint32_t i = 0; i < p_identifiers->count; ++i) {
    if (!mark_object(p_gc, (object*)p_identifiers->data[i])) {
      return false;
    }
  }
  return true;
}

static bool sweep(gc* p_gc) {
  if (p_gc->object_store == NULL) {
    return false;
  }
  object* prev = NULL;
  object* curr = p_gc->object_store->objects;
  while (curr != NULL) {
    if (object_is_marked(curr)) {
      object_set_marked(curr, false);
      prev = curr;
      curr = curr->next;
    } else {
      object* unreached = curr;
      curr = curr->next;
      if (prev != NULL) {
        prev->next = curr;
      } else {
        p_gc->object_store->objects = curr;
      }
#ifdef OK_LOG_GC
      printf("sweeping object: %p: ", (void*)unreached);
      object_debug_print(unreached);
      puts("\n");
#endif // OK_LOG_GC
      object_specs specs = {p_gc->alloc, p_gc->object_store};
      object_dispatch_deinit(unreached, &specs);
      p_gc->alloc->release(p_gc->alloc, unreached);
    }
  }
  return true;
}

static bool collect(gc* p_gc) {
#ifdef OK_LOG_GC
  size_t previous = p_gc->allocated_bytes;
  printf("--- gc ---\n");
#endif // OK_LOG_GC

  bool res = mark(p_gc);
  res = res && trace(p_gc);
  res = res && sweep(p_gc);
  p_gc->next = p_gc->allocated_bytes * GC_GROWTH_FACTOR;

  if (p_gc->next < GC_INITIAL_THRESHOLD) {
    p_gc->next = GC_INITIAL_THRESHOLD;
  }
#ifdef OK_LOG_GC
  size_t reclaimed = previous - p_gc->allocated_bytes;
  if (reclaimed > 0) {
    printf("          reclaimed %zu bytes (from %zu to %zu) next at %zu\n",
           reclaimed,
           previous,
           p_gc->allocated_bytes,
           p_gc->next);
  }
  printf("--- gc ---\n");
#endif // OK_LOG_GC
  return res;
}

static bool trace_object(gc* p_gc, object* p_object) {
#ifdef OK_LOG_GC
  printf("tracing object: %p ", (void*)p_object);
  object_debug_print(p_object);
  puts("\n");
#endif // OK_LOG_GC
  switch (object_get_type(p_object)) {
  case OBJ_STRING: {
    break;
  }
  case OBJ_FUNCTION: {
    object_function* fu = (object_function*)p_object;
    if (!mark_object(p_gc, (object*)fu->name) || !mark_value_array(p_gc, &fu->chunk.constants) ||
        !mark_identifiers(p_gc, &fu->chunk.identifiers)) {
      return false;
    }
    break;
  }
  case OBJ_CLOSURE: {
    object_closure* closure = (object_closure*)p_object;
    if (!mark_object(p_gc, (object*)closure->function)) {
      return false;
    }
    for (uint32_t i = 0; i < closure->upvalues.count; ++i) {
      if (!mark_object(p_gc, (object*)closure->upvalues.data[i])) {
        return false;
      }
    }
    break;
  }
  case OBJ_UPVALUE: {
    if (!mark_value(p_gc, ((object_upvalue*)p_object)->closed)) {
      return false;
    }
    break;
  }
  case OBJ_NATIVE_FUNCTION: {
    object_native_function* fn = (object_native_function*)p_object;
    if (!mark_object(p_gc, (object*)fn->name)) {
      return false;
    }
    break;
  }
  case OBJ_NATIVE_INSTANCE: {
    object_native_instance* native = (object_native_instance*)p_object;
    if (!mark_object(p_gc, (object*)native->type)) {
      return false;
    }
    if (native->tracer) {
      if (!native->tracer(p_gc->vm->ok, native->userdata)) {
        return false;
      }
    }
    break;
  }
  case OBJ_ARRAY: {
    object_array* arr = (object_array*)p_object;
    if (!mark_value_array(p_gc, &arr->array)) {
      return false;
    }
    break;
  }
  case OBJ_MAP: {
    object_map* map = (object_map*)p_object;
    if (!mark_value_map(p_gc, &map->map)) {
      return false;
    }
    break;
  }
  case OBJ_ARMED_METHOD: {
    object_armed_method* armed = (object_armed_method*)p_object;
    if (!mark_value(p_gc, armed->receiver) || !mark_value(p_gc, armed->method)) {
      return false;
    }
    break;
  }
  case OBJ_TYPE: {
    object_type* type = (object_type*)p_object;
    if (!mark_members_map(p_gc, &type->members) || !mark_object(p_gc, (object*)type->name) ||
        !mark_value_array(p_gc, &type->methods)) {
      return false;
    }
    break;
  }
  }
  return true;
}

static bool trace(gc* p_gc) {
  bool res = true;
  p_gc->is_tracing = true;
  while (p_gc->grays.count > 0) {
    uint32_t index = p_gc->grays.count - 1;
    object* obj = p_gc->grays.data[index];
    res &= trace_object(p_gc, obj);
    res &= grays_remove(&p_gc->grays, index, index + 1);
  }
  p_gc->is_tracing = false;
  return res;
}
