#include "okdiag.h"
#include <stdio.h>
#include <stdlib.h>

#define OK_GC_EXPOSE
#include "okgc.h"

#include "ok/ok.h"
#include "okcompiler.h"
#include "okgc.h"
#include "okobject.h"
#include "okobject_store.h"
#include "okparser.h"
#include "okspecs.h"
#include "okstd.h"
#include "okvalue.h"
#include "okvm.h"

struct ok {
  object_store objects_store;
  globals_store globals_store;
  compiler compiler;
  vm vm;
  gc gc;
  ok_source source;
  allocators alloc;
  ok_allocators raw_alloc;
  diag diag;
};

ok* ok_create(ok_specs p_specs) {
  patch_specs(&p_specs);
  ok* okay = p_specs.allocators.allocate(sizeof(ok));
  if (okay == NULL) {
    return NULL;
  }
  okay->raw_alloc = p_specs.allocators;
  okay->alloc = create_allocators(&okay->raw_alloc);
  diag_init(&okay->diag, (diag_specs){.alloc = &okay->alloc, .sink = p_specs.sink, .ok = okay});

  object_store_init(&okay->objects_store, &okay->alloc);

  gc_init(&okay->gc, &okay->objects_store, &okay->alloc);
  okay->alloc.gc = &okay->gc;

  globals_store_init(&okay->globals_store, &okay->alloc);
  gc_watch_globals(&okay->gc, &okay->globals_store);
  compiler_specs compiler_specs = {.alloc = &okay->alloc,
                                   .diag = &okay->diag,
                                   .objects_store = &okay->objects_store,
                                   .globals_store = &okay->globals_store};
  compiler_init(&okay->compiler, compiler_specs);
  gc_watch_compiler(&okay->gc, &okay->compiler);
  vm_specs vm_specs = {.alloc = &okay->alloc,
                       .diag = &okay->diag,
                       .globals_store = &okay->globals_store,
                       .objects_store = &okay->objects_store,
                       .ok = okay};
  vm_init(&okay->vm, vm_specs);
  gc_watch_vm(&okay->gc, &okay->vm);
  if (!std_init(okay, &okay->alloc, &okay->objects_store)) {
    ok_free(okay);
    return NULL;
  }
  return okay;
}

ok_result ok_run(ok* p_ok, ok_source p_source) {
  p_ok->source = p_source;
  parser parser;
  parser_specs specs = {.alloc = &p_ok->alloc, .diag = &p_ok->diag, .source = &p_ok->source};
  parser_init(&parser, specs);
  parse_result parse_result = parser_parse(&parser);
  if (parse_result.status != PARSE_OK) {
    parse_result_deinit(&parse_result);
    return OK_PARSE_ERROR;
  }

#if defined(OK_TRACE_AST)
  gc_pause(&p_ok->gc);
  printf("--- ast ---\n");
  ast_dispatch_print((ast_node*)parse_result.root);
  printf("--- ast ---");
  fflush(stdout);
  gc_resume(&p_ok->gc);
#endif // defined(OK_TRACE_AST)

  compile_specs compile_specs;
  compile_specs.root = parse_result.root;
  compile_specs.source = &p_ok->source;
  compile_result compile_result = compiler_compile(&p_ok->compiler, compile_specs);
  parse_result_deinit(&parse_result);
  if (compile_result.status != COMPILE_OK) {
    return OK_COMPILE_ERROR;
  }
  interpret_specs interpret_specs;
  interpret_specs.function = compile_result.function;
  interpret_result interpret_result = vm_interpret(&p_ok->vm, interpret_specs);
  if (interpret_result.status != RUNTIME_OK) {
    interpret_result_deinit(&interpret_result);
    return OK_RUNTIME_ERROR;
  }

  return OK;
}

void ok_free(ok* p_ok) {
  vm_deinit(&p_ok->vm);
  compiler_deinit(&p_ok->compiler);
  globals_store_deinit(&p_ok->globals_store);
  object_store_deinit(&p_ok->objects_store);
  gc_deinit(&p_ok->gc);
  diag_deinit(&p_ok->diag);
  p_ok->alloc.release(&p_ok->alloc, p_ok);
}

bool ok_values_equal(value p_lhs, value p_rhs) {
  return values_equal(p_lhs, p_rhs);
}

ok_value ok_value_nil(void) {
  return NULL_AS_VALUE();
}

bool ok_value_is_nil(ok_value p_value) {
  return IS_VALUE_STRICTLY_NIL(p_value);
}

ok_value ok_value_bool(bool p_value) {
  return BOOL_AS_VALUE(p_value);
}

bool ok_value_as_bool(ok_value p_value) {
  return VALUE_AS_BOOL(p_value);
}

bool ok_value_is_bool(ok_value p_value) {
  return IS_VALUE_STRICTLY_BOOL(p_value);
}

ok_value ok_value_num(double p_value) {
  return NUMBER_AS_VALUE(p_value);
}

bool ok_value_is_num(ok_value p_value) {
  return IS_VALUE_NUM(p_value);
}

double ok_value_as_num(ok_value p_value) {
  return VALUE_AS_NUMBER(p_value);
}

ok_value ok_value_ptr_uint(uint64_t p_value) {
  return USER_AS_VALUE(p_value);
}

ok_value ok_value_ptr(void* p_value) {
  return USER_PTR_AS_VALUE(p_value);
}

bool ok_value_is_ptr(ok_value p_value) {
  return IS_VALUE_STRICTLY_PTR(p_value);
}

uint64_t ok_value_as_ptr_uint(ok_value p_value) {
  return VALUE_AS_USER(p_value);
}

void* ok_value_as_ptr(ok_value p_value) {
  return VALUE_AS_USER_PTR(p_value);
}

ok_value ok_value_str(ok* p_ok, ok_string_view p_string) {
  object_specs specs = {&p_ok->alloc, &p_ok->objects_store};
  object_string* str = create_object_string(p_string, &specs);
  if (str == NULL) {
    return NULL_AS_VALUE();
  }
  return OBJECT_AS_VALUE(str);
}

bool ok_value_is_str(ok_value p_value) {
  return IS_VALUE_STR(p_value);
}

ok_cstring_view ok_value_as_str(ok_value p_value) {
  return ok_create_cstring_view_from_string(VALUE_AS_STR(p_value)->string);
}

ok_value ok_value_type(ok* p_ok, ok_string_view p_name) {
  object_specs s = {.alloc = &p_ok->alloc, .store = &p_ok->objects_store};
  ok_value str = ok_value_str(p_ok, p_name);
  if (IS_VALUE_STRICTLY_NIL(str) || !gc_guard_up(&p_ok->gc, str)) {
    return NULL_AS_VALUE();
  }
  object_type* type = create_object_type(VALUE_AS_STR(str), TYPE_FLAG_NATIVE, &s);
  gc_guard_down(&p_ok->gc);
  if (type == NULL) {
    return NULL_AS_VALUE();
  }
  return OBJECT_AS_VALUE(type);
}

bool ok_value_is_type(ok_value p_value) {
  return IS_VALUE_TYPE(p_value);
}

bool ok_value_is_native_type(ok_value p_value) {
  return IS_VALUE_TYPE(p_value) && (VALUE_AS_TYPE(p_value)->flags & TYPE_FLAG_NATIVE) != 0;
}

ok_value ok_value_type_of(ok* p_ok, ok_value p_value) {
  return OBJECT_AS_VALUE(object_store_get_type(&p_ok->objects_store, p_value));
}

bool ok_value_is_instance_of(ok* p_ok, ok_value p_value, ok_value p_type) {
  if (!IS_VALUE_TYPE(p_type)) {
    return false;
  }
  return object_store_get_type(&p_ok->objects_store, p_value) == VALUE_AS_TYPE(p_type);
}

bool ok_type_set_ctor(ok* p_ok, ok_value p_type, uint8_t p_arity, ok_native_fn p_cb) {
  if (!gc_guard_up(&p_ok->gc, p_type)) {
    return false;
  }
  object_type* type = VALUE_AS_TYPE(p_type);
  const value ctor =
      ok_value_native_fn(p_ok, ok_create_string_view("init", OK_STRING_VIEW_CALCULATE_LENGTH, true), p_arity, p_cb);
  const bool result = object_type_set_ctor(type, ctor);
  VERIFY(gc_guard_down(&p_ok->gc));
  return result;
}

static inline bool type_attach_fn(
    ok* p_ok, ok_value p_type, ok_string_view p_name, uint8_t p_arity, ok_native_fn p_cb, member_flags p_flags) {
  if (!gc_guard_up(&p_ok->gc, p_type)) {
    return false;
  }
  ok_value str = ok_value_str(p_ok, p_name);
  if (IS_VALUE_STRICTLY_NIL(str) || !gc_guard_up(&p_ok->gc, str)) {
    VERIFY(gc_guard_down(&p_ok->gc));
    return false;
  }
  object_specs specs = {&p_ok->alloc, &p_ok->objects_store};
  object_native_function* fn = create_object_native_function(VALUE_AS_STR(str), p_arity, p_cb, &specs);
  if (fn == NULL) {
    VERIFY(gc_guard_down(&p_ok->gc));
    VERIFY(gc_guard_down(&p_ok->gc));
    return false;
  }
  value cb = OBJECT_AS_VALUE(fn);
  if (!gc_guard_up(&p_ok->gc, cb)) {
    VERIFY(gc_guard_down(&p_ok->gc));
    VERIFY(gc_guard_down(&p_ok->gc));
    return false;
  }

  object_type* type = VALUE_AS_TYPE(p_type);
  const bool result = object_type_attach_fn(type, VALUE_AS_STR(str), cb, p_flags);
  VERIFY(gc_guard_down(&p_ok->gc));
  VERIFY(gc_guard_down(&p_ok->gc));
  VERIFY(gc_guard_down(&p_ok->gc));
  return result;
}

bool ok_type_attach_fn(ok* p_ok, ok_value p_type, ok_string_view p_name, uint8_t p_arity, ok_native_fn p_cb) {
  return type_attach_fn(p_ok, p_type, p_name, p_arity, p_cb, MEMBER_FLAG_NONE);
}

bool ok_type_attach_static_fn(ok* p_ok, ok_value p_type, ok_string_view p_name, uint8_t p_arity, ok_native_fn p_cb) {
  return type_attach_fn(p_ok, p_type, p_name, p_arity, p_cb, MEMBER_FLAG_STATIC);
}

static inline bool type_attach_property(ok* p_ok,
                                        ok_value p_type,
                                        ok_string_view p_name,
                                        ok_native_fn p_getter,
                                        ok_native_fn p_setter,
                                        member_flags p_flags) {
  if (!gc_guard_up(&p_ok->gc, p_type)) {
    return false;
  }
  ok_value str = ok_value_str(p_ok, p_name);
  if (IS_VALUE_STRICTLY_NIL(str) || !gc_guard_up(&p_ok->gc, str)) {
    gc_guard_down(&p_ok->gc);
    return false;
  }
  object_type* type = VALUE_AS_TYPE(p_type);
  const bool result =
      object_type_attach_native_property(type, VALUE_AS_STR(str), (native_property){p_getter, p_setter}, p_flags);
  VERIFY(gc_guard_down(&p_ok->gc));
  VERIFY(gc_guard_down(&p_ok->gc));
  return result;
}

bool ok_type_attach_property(
    ok* p_ok, ok_value p_type, ok_string_view p_name, ok_native_fn p_getter, ok_native_fn p_setter) {
  return type_attach_property(p_ok, p_type, p_name, p_getter, p_setter, MEMBER_FLAG_NONE);
}

bool ok_type_attach_static_property(
    ok* p_ok, ok_value p_type, ok_string_view p_name, ok_native_fn p_getter, ok_native_fn p_setter) {
  return type_attach_property(p_ok, p_type, p_name, p_getter, p_setter, MEMBER_FLAG_STATIC);
}

bool ok_type_freeze(ok_value p_type) {
  if (object_type_is_frozen(VALUE_AS_TYPE(p_type))) {
    return false;
  }
  object_type_freeze(VALUE_AS_TYPE(p_type));
  return true;
}

bool ok_value_is_native_instance(ok_value p_value) {
  return IS_VALUE_NATIVE_INSTANCE(p_value);
}

void* ok_value_as_native_instance(ok_value p_value) {
  return VALUE_AS_NATIVE_INSTANCE(p_value)->userdata;
}

ok_value ok_value_native_instance_allocated(
    ok* p_ok, ok_value p_type, size_t p_size, ok_native_destructor p_dtor, ok_native_tracer p_tracer) {
  if (!gc_guard_up(&p_ok->gc, p_type)) {
    return false;
  }
  object_specs s = {&p_ok->alloc, &p_ok->objects_store};
  object_native_instance* instance =
      create_object_native_instance_allocated(p_size, VALUE_AS_TYPE(p_type), p_dtor, p_tracer, &s);

  VERIFY(gc_guard_down(&p_ok->gc));
  return instance == NULL ? NULL_AS_VALUE() : OBJECT_AS_VALUE(instance);
}

ok_value ok_value_native_instance_wrapped(
    ok* p_ok, ok_value p_type, void* p_userdata, ok_native_destructor p_dtor, ok_native_tracer p_tracer) {
  if (!gc_guard_up(&p_ok->gc, p_type)) {
    return false;
  }
  object_specs s = {&p_ok->alloc, &p_ok->objects_store};
  object_native_instance* instance =
      create_object_native_instance_wrapped(p_userdata, VALUE_AS_TYPE(p_type), p_dtor, p_tracer, &s);

  VERIFY(gc_guard_down(&p_ok->gc));
  return instance == NULL ? NULL_AS_VALUE() : OBJECT_AS_VALUE(instance);
}

bool ok_value_is_object(ok_value p_value) {
  return IS_VALUE_STRICTLY_OBJECT(p_value);
}

bool ok_value_is_fn(ok_value p_value) {
  return IS_VALUE_FN(p_value);
}

bool ok_value_is_native_fn(ok_value p_value) {
  return IS_VALUE_NATIVE_FUNCTION(p_value);
}

ok_native_fn ok_value_as_native_fn(ok_value p_value) {
  return VALUE_AS_NATIVE_FUNCTION(p_value)->function;
}

ok_value ok_value_native_fn(ok* p_ok, ok_string_view p_name, uint8_t p_arity, ok_native_fn p_cb) {
  object_specs s = {.alloc = &p_ok->alloc, .store = &p_ok->objects_store};
  value str = ok_value_str(p_ok, p_name);
  if (!ok_value_is_str(str) || !gc_guard_up(&p_ok->gc, str)) {
    return ok_value_nil();
  }
  object_native_function* native = create_object_native_function(VALUE_AS_STR(str), p_arity, p_cb, &s);
  VERIFY(gc_guard_down(&p_ok->gc));
  if (native == NULL) {
    return false;
  }
  return OBJECT_AS_VALUE(native);
}

bool ok_call(ok* p_ok, ok_value p_callee, uint8_t p_argc, const ok_value* p_argv, ok_value* p_result) {
  execution_state* exe = p_ok->vm.current_execution_state;
  register_file* reg = &exe->registers;
  const uint32_t base = reg->top;

  // stage the call window at the top of the register file: [base] = callee, [base+1..] = args.
  // the vm can grow the file later when the callee frame needs more registers.
  if ((uint32_t)(base + p_argc + 1) > reg->array.capacity) {
    if (!register_array_grow(&reg->array, base + p_argc + 1)) {
      *p_result = NULL_AS_VALUE();
      return false;
    }
  }
  reg->array.data[base] = p_callee;
  memcpy(&reg->array.data[base + 1], p_argv, p_argc * sizeof(*p_argv));
  reg->top = base + p_argc + 1;

  interpret_result result = vm_call(&p_ok->vm, p_callee, p_argc);
  if (result.status != RUNTIME_OK) {
    // runtime_error already reset the execution state.
    *p_result = NULL_AS_VALUE();
    return false;
  }
  *p_result = reg->array.data[base];
  return true;
}

bool ok_native_error(ok* p_ok, ok_string_view p_message) {
  return vm_native_error(&p_ok->vm, p_message);
}

bool ok_global_define(ok* p_ok, ok_string_view p_name, ok_value p_value, bool p_is_mutable) {
  gc_guard_up(&p_ok->gc, p_value);
  global_id id = globals_store_add(&p_ok->globals_store, p_name, p_is_mutable ? GLOBAL_FLAG_MUTABLE : GLOBAL_FLAG_NONE);
  if (!IS_GLOBAL_VALID(id)) {
    gc_guard_down(&p_ok->gc);
    return false;
  }
  p_ok->globals_store.global_values.data[id.index] = p_value;
  gc_guard_down(&p_ok->gc);
  return true;
}

bool ok_global_get(ok* p_ok, ok_string_view p_name, ok_value* p_value) {
  global_id id = globals_store_get(&p_ok->globals_store, p_name);
  if (!IS_GLOBAL_VALID(id)) {
    *p_value = NULL_AS_VALUE();
    return false;
  }
  *p_value = p_ok->globals_store.global_values.data[id.index];
  return true;
}

void ok_gc_pause(ok* p_ok) {
  gc_pause(&p_ok->gc);
}

void ok_gc_resume(ok* p_ok) {
  gc_resume(&p_ok->gc);
}

bool ok_gc_mark_value(ok* p_ok, ok_value p_value) {
  return gc_mark_value(&p_ok->gc, p_value);
}

ok_ref ok_gc_root(ok* p_ok, ok_value p_value) {
  return gc_root(&p_ok->gc, p_value);
}

bool ok_is_ref_valid(ok_ref p_ref) {
  return p_ref != GC_ROOT_HANDLE_INVALID;
}

bool ok_gc_unroot(ok* p_ok, ok_ref p_ref) {
  return gc_unroot(&p_ok->gc, p_ref);
}
