#include <ok/ok.h>

#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <new>
#include <vector>

#define SV(lit) ok_create_string_view((lit), OK_STRING_VIEW_CALCULATE_LENGTH, true)

struct scoped_root {
  ok* vm;
  ok_ref ref;
  scoped_root(ok* p_vm, ok_value val) : vm(p_vm), ref(ok_gc_root(p_vm, val)) {
    assert(ok_is_ref_valid(ref));
  }
  ~scoped_root() {
    assert(ok_gc_unroot(vm, ref));
  }
  scoped_root(const scoped_root&) = delete;
  scoped_root& operator=(const scoped_root&) = delete;
};

static int g_destructor_calls = 0;
static int g_vector_destructor_calls = 0;
static int g_alloc_instance_dtor_calls = 0;

static uint64_t g_user_value_lower_limit = 0;
static uint64_t g_user_value_upper_limit = OK_USER_VALUE_MAX;
static void* g_user_ptr = &g_user_value_lower_limit;

static ok_value g_vec_type = {};
static ok_value g_opaque_type = {};
static ok_value g_counter_type = {};

struct immortal_ref {
  ok_value value;
  ok_ref ref;
};

static std::vector<immortal_ref> g_immortalized_refs{};

struct boxed_counter {
  int value;
};

static ok_value native_add(ok* p_ok, uint8_t argc, const ok_value* argv) {
  (void)p_ok;
  assert(argc == 2);
  assert(ok_value_is_num(argv[0]));
  assert(ok_value_is_num(argv[1]));

  return ok_value_num(ok_value_as_num(argv[0]) + ok_value_as_num(argv[1]));
}

static ok_value native_echo(ok* p_ok, uint8_t argc, const ok_value* argv) {
  (void)p_ok;
  assert(argc == 1);
  return argv[0];
}

static ok_value native_fail(ok* p_ok, uint8_t argc, const ok_value* argv) {
  (void)argc;
  (void)argv;
  ok_native_error(p_ok, SV("native failure expected"));
  return ok_value_nil();
}

static ok_value native_apply(ok* p_ok, uint8_t argc, const ok_value* argv) {
  assert(argc == 2);
  assert(ok_value_is_fn(argv[0]));
  assert(ok_value_is_num(argv[1]));

  ok_value arg = argv[1];
  ok_value result = ok_value_nil();
  if (!ok_call(p_ok, argv[0], 1, &arg, &result)) {
    return ok_value_nil();
  }
  return result;
}

static void native_destructor(void* ptr) {
  assert(ptr != nullptr);
  int* value = static_cast<int*>(ptr);
  assert(*value == 44);
  delete value;
  g_destructor_calls++;
}

static ok_value native_get_opaque(ok* p_ok, uint8_t argc, const ok_value* argv) {
  assert(argc == 1);
  assert(ok_value_is_native_instance(argv[0]));
  assert(ok_value_is_instance_of(p_ok, argv[0], g_opaque_type));
  assert(!ok_value_is_instance_of(p_ok, argv[0], g_vec_type));

  void* ptr = ok_value_as_native_instance(argv[0]);
  assert(ptr != nullptr);
  int* value = static_cast<int*>(ptr);
  assert(*value == 44);
  return ok_value_num(static_cast<double>(*value));
}

static void native_vector_destructor(void* ptr) {
  assert(ptr != nullptr);
  auto* vector = static_cast<std::vector<ok_value>*>(ptr);
  delete vector;
  g_vector_destructor_calls++;
}

static bool native_vector_tracer(ok* p_ok, void* ptr) {
  assert(ptr != nullptr);
  auto* vector = static_cast<std::vector<ok_value>*>(ptr);
  for (auto val : *vector) {
    assert(ok_gc_mark_value(p_ok, val));
  }
  return true;
}

static ok_value native_vector_ctor(ok* p_ok, uint8_t argc, const ok_value* argv) {
  (void)argv;
  assert(argc == 0);
  auto* vector = new std::vector<ok_value>{};
  ok_value vec_val =
      ok_value_native_instance_wrapped(p_ok, g_vec_type, vector, native_vector_destructor, native_vector_tracer);
  assert(!ok_value_is_nil(vec_val));
  assert(ok_value_is_object(vec_val));
  assert(ok_value_is_native_instance(vec_val));
  assert(ok_value_is_instance_of(p_ok, vec_val, g_vec_type));
  assert(ok_value_as_native_instance(vec_val) == vector);
  return vec_val;
}

static ok_value native_vector_len(ok* p_ok, uint8_t argc, const ok_value* argv) {
  assert(argc == 1);
  assert(ok_value_is_instance_of(p_ok, argv[0], g_vec_type));
  auto* vector = static_cast<std::vector<ok_value>*>(ok_value_as_native_instance(argv[0]));
  return ok_value_num(static_cast<double>(vector->size()));
}

static ok_value native_vector_push(ok* p_ok, uint8_t argc, const ok_value* argv) {
  assert(argc == 2);
  assert(ok_value_is_instance_of(p_ok, argv[0], g_vec_type));
  auto* vector = static_cast<std::vector<ok_value>*>(ok_value_as_native_instance(argv[0]));
  vector->push_back(argv[1]);
  return ok_value_nil();
}

static ok_value native_vector_pop(ok* p_ok, uint8_t argc, const ok_value* argv) {
  assert(argc == 1);
  assert(ok_value_is_instance_of(p_ok, argv[0], g_vec_type));
  auto* vector = static_cast<std::vector<ok_value>*>(ok_value_as_native_instance(argv[0]));
  if (vector->empty()) {
    return ok_value_nil();
  }
  ok_value v = vector->back();
  vector->pop_back();
  return v;
}

static void native_counter_dtor(void* ptr) {
  assert(ptr != nullptr);
  g_alloc_instance_dtor_calls++;
}

static ok_value native_counter_ctor(ok* p_ok, uint8_t argc, const ok_value* argv) {
  assert(argc == 1);
  assert(ok_value_is_num(argv[0]));
  ok_value inst =
      ok_value_native_instance_allocated(p_ok, g_counter_type, sizeof(boxed_counter), native_counter_dtor, nullptr);
  assert(!ok_value_is_nil(inst));
  auto* counter = static_cast<boxed_counter*>(ok_value_as_native_instance(inst));
  counter->value = static_cast<int>(ok_value_as_num(argv[0]));
  return inst;
}

static ok_value native_counter_get_val(ok* p_ok, uint8_t argc, const ok_value* argv) {
  assert(argc == 1);
  assert(ok_value_is_instance_of(p_ok, argv[0], g_counter_type));
  auto* counter = static_cast<boxed_counter*>(ok_value_as_native_instance(argv[0]));
  return ok_value_num(static_cast<double>(counter->value));
}

static ok_value native_counter_set_val(ok* p_ok, uint8_t argc, const ok_value* argv) {
  assert(argc == 2);
  assert(ok_value_is_instance_of(p_ok, argv[0], g_counter_type));
  if (!ok_value_is_num(argv[1])) {
    ok_native_error(p_ok, SV("counter value must be a number"));
    return ok_value_nil();
  }
  auto* counter = static_cast<boxed_counter*>(ok_value_as_native_instance(argv[0]));
  counter->value = static_cast<int>(ok_value_as_num(argv[1]));
  return ok_value_nil();
}

static ok_value native_counter_static_tag(ok* p_ok, uint8_t argc, const ok_value* argv) {
  assert(argc == 1);
  assert(ok_value_is_type(argv[0]));
  return ok_value_str(p_ok, SV("counter_v1"));
}

static ok_value native_immortalize(ok* p_ok, uint8_t argc, const ok_value* argv) {
  assert(argc == 1);
  assert(ok_value_is_object(argv[0]));

  ok_ref r = ok_gc_root(p_ok, argv[0]);
  assert(ok_is_ref_valid(r));
  g_immortalized_refs.push_back({argv[0], r});
  return ok_value_nil();
}

static ok_value native_ensure_belongings(ok* p_ok, uint8_t argc, const ok_value* argv) {
  (void)p_ok;
  assert(argc == 3);
  assert(ok_value_is_ptr(argv[0]));
  assert(ok_value_is_ptr(argv[1]));
  assert(ok_value_is_ptr(argv[2]));

  assert(ok_value_as_ptr_uint(argv[0]) == g_user_value_lower_limit);
  assert(ok_value_as_ptr_uint(argv[1]) == g_user_value_upper_limit);
  assert(ok_value_as_ptr(argv[2]) == g_user_ptr);
  return ok_value_nil();
}

static void* test_allocate(size_t size) {
  return std::malloc(size);
}

static void* test_reallocate(void* ptr, size_t new_size) {
  return std::realloc(ptr, new_size);
}

static void test_release(void* ptr) {
  std::free(ptr);
}

int main() {
  ok_specs specs = {};
  specs.allocators.allocate = test_allocate;
  specs.allocators.reallocate = test_reallocate;
  specs.allocators.release = test_release;

  ok* vm = ok_create(specs);
  assert(vm != nullptr);

  /* --- Primitive & Value Helpers --- */
  ok_value null_value = ok_value_nil();
  ok_value true_value = ok_value_bool(true);
  ok_value false_value = ok_value_bool(false);
  ok_value number_value = ok_value_num(123.5);

  assert(ok_value_is_nil(null_value));
  assert(ok_value_is_bool(true_value));
  assert(ok_value_is_bool(false_value));
  assert(ok_value_as_bool(true_value));
  assert(!ok_value_as_bool(false_value));

  assert(ok_value_is_num(number_value));
  assert(ok_value_as_num(number_value) == 123.5);
  assert(ok_values_equal(ok_value_num(0.0), ok_value_num(-0.0)));
  assert(!ok_values_equal(ok_value_num(1.0), ok_value_num(1.5)));

  assert(!ok_value_is_object(number_value));
  assert(!ok_value_is_str(number_value));

  {
    ok_value hello_value = ok_value_str(vm, SV("hello"));
    scoped_root hello_guard(vm, hello_value);

    ok_value hello_value_2 = ok_value_str(vm, SV("hello"));
    scoped_root hello2_guard(vm, hello_value_2);

    assert(ok_value_is_object(hello_value));
    assert(ok_value_is_str(hello_value));
    assert(ok_values_equal(hello_value, hello_value_2));

    ok_cstring_view hello_result = ok_value_as_str(hello_value);
    assert(hello_result.chars != nullptr);
    assert(std::strcmp(hello_result.chars, "hello") == 0);
    ok_cstring_view_deinit(&hello_result);
  }

  /* --- Globals & Native Functions --- */
  assert(ok_global_define(vm, SV("host_number"), ok_value_num(44), false));
  assert(ok_global_define(vm, SV("host_mutable"), ok_value_num(10), true));

  {
    ok_value add_fn = ok_value_native_fn(vm, SV("host_add"), 2, native_add);
    scoped_root add_guard(vm, add_fn);
    assert(ok_value_is_fn(add_fn));
    assert(ok_value_is_native_fn(add_fn));
    assert(ok_value_as_native_fn(add_fn) == native_add);
    assert(ok_global_define(vm, SV("host_add"), add_fn, false));
  }

  assert(ok_global_define(vm, SV("host_echo"), ok_value_native_fn(vm, SV("host_echo"), 1, native_echo), false));
  assert(ok_global_define(vm, SV("host_fail"), ok_value_native_fn(vm, SV("host_fail"), 0, native_fail), false));
  assert(ok_global_define(vm, SV("host_apply"), ok_value_native_fn(vm, SV("host_apply"), 2, native_apply), false));

  {
    g_opaque_type = ok_value_type(vm, SV("OpaqueInt"));
    scoped_root opaque_type_guard(vm, g_opaque_type);
    assert(ok_value_is_type(g_opaque_type));
    assert(ok_type_freeze(g_opaque_type));
    assert(!ok_type_freeze(g_opaque_type));

    {
      int* userdata = new int(44);
      ok_value native_value = ok_value_native_instance_wrapped(vm, g_opaque_type, userdata, native_destructor, nullptr);
      scoped_root native_val_guard(vm, native_value);
      assert(ok_value_is_native_instance(native_value));
      assert(ok_value_is_instance_of(vm, native_value, g_opaque_type));
      assert(ok_value_as_native_instance(native_value) == userdata);
      assert(ok_values_equal(ok_value_type_of(vm, native_value), g_opaque_type));
      assert(ok_global_define(vm, SV("host_object"), native_value, false));
    }
    assert(ok_global_define(
        vm, SV("host_get_object"), ok_value_native_fn(vm, SV("host_get_object"), 1, native_get_opaque), false));
    g_vec_type = ok_value_type(vm, SV("Vec"));
    scoped_root vec_type_guard(vm, g_vec_type);
    assert(ok_type_set_ctor(vm, g_vec_type, 0, native_vector_ctor));
    assert(!ok_type_set_ctor(vm, g_vec_type, 0, native_vector_ctor));
    assert(ok_type_attach_property(vm, g_vec_type, SV("len"), native_vector_len, nullptr));
    assert(!ok_type_attach_property(vm, g_vec_type, SV("len"), native_vector_len, nullptr));
    assert(ok_type_attach_fn(vm, g_vec_type, SV("push"), 2, native_vector_push));
    assert(ok_type_attach_fn(vm, g_vec_type, SV("pop"), 1, native_vector_pop));
    assert(ok_type_freeze(g_vec_type));
    assert(!ok_type_attach_fn(vm, g_vec_type, SV("extra"), 1, native_vector_pop));
    assert(ok_global_define(vm, SV("Vec"), g_vec_type, false));
    g_counter_type = ok_value_type(vm, SV("BoxedCounter"));
    scoped_root counter_type_guard(vm, g_counter_type);
    assert(ok_type_set_ctor(vm, g_counter_type, 1, native_counter_ctor));
    assert(ok_type_attach_property(vm, g_counter_type, SV("value"), native_counter_get_val, native_counter_set_val));
    assert(ok_type_attach_static_property(vm, g_counter_type, SV("tag"), native_counter_static_tag, nullptr));
    assert(ok_type_freeze(g_counter_type));
    assert(ok_global_define(vm, SV("BoxedCounter"), g_counter_type, false));
    ok_value global_value = ok_value_nil();
    assert(ok_global_get(vm, SV("host_number"), &global_value));
    assert(ok_value_is_num(global_value));
    assert(ok_value_as_num(global_value) == 44);
    assert(ok_global_get(vm, SV("host_mutable"), &global_value));
    assert(ok_value_is_num(global_value));
    assert(ok_value_as_num(global_value) == 10);
    assert(!ok_global_get(vm, SV("does_not_exist"), &global_value));
    assert(ok_value_is_nil(global_value));
    assert(ok_global_define(
        vm, SV("host_immortalize"), ok_value_native_fn(vm, SV("host_immortalize"), 1, native_immortalize), false));
    assert(ok_global_define(vm, SV("host_value_lower"), ok_value_ptr_uint(g_user_value_lower_limit), false));
    assert(ok_global_define(vm, SV("host_value_upper"), ok_value_ptr_uint(g_user_value_upper_limit), false));
    assert(ok_global_define(vm, SV("host_ptr"), ok_value_ptr(g_user_ptr), false));
    assert(ok_global_define(vm,
                            SV("host_ensure_belongings"),
                            ok_value_native_fn(vm, SV("host_ensure_belongings"), 3, native_ensure_belongings),
                            false));
    const char* code = R"(
    glob fu multiply(a, b) {
    return a * b;
    }
    let a = host_add(22, 22);
    if a != 44 {
    print "bad: add";
    }
    if host_number != 44 {
    print "bad: number";
    }
    host_mutable = 99;
    if host_mutable != 99 {
    print "bad: mutable";
    }
    let echoed = host_echo("hello");
    if echoed != "hello" {
    print "bad: echo";
    }
    let object_value = host_get_object(host_object);
    if object_value != 44 {
    print "bad: object";
    }
    glob fu double_it(x) {
    return x * 2;
    }
    let applied = host_apply(double_it, 21);
    if applied != 42 {
    print "bad: apply";
    }
    glob let g_vec = Vec();
    if type.of(g_vec) != Vec { print "bad: Vec type.of"; }
    if type.name(Vec) != "Vec" { print "bad: Vec type.name"; }
    g_vec.push("hello");
    g_vec.push("bad");
    if g_vec.len != 2 {
    print "bad: vec len";
    }
    let _bad = g_vec.pop();
    if _bad != "bad" {
    print "bad: vector pop bad";
    }
    let armed_push = g_vec.push;
    armed_push("world!");
    if g_vec.len != 2 {
    print "bad: armed push len";
    }
    let l_vec = Vec();
    l_vec.push("death");
    if BoxedCounter.tag != "counter_v1" {
    print "bad: static prop";
    }
    let c = BoxedCounter(10);
    if c.value != 10 {
    print "bad: counter get";
    }
    c.value = 25;
    if c.value != 25 {
    print "bad: counter set";
    }
    host_immortalize("life");
    host_immortalize(fu () {
    return "living";
    });
    host_ensure_belongings(host_value_lower, host_value_upper, host_ptr);
  )";

    ok_source source = {
        .from = OK_FROM_FILE,
        .code = code,
        .path = "embed",
    };
    ok_result result = ok_run(vm, source);
    assert(result == OK);
    ok_value multiply = ok_value_nil();
    assert(ok_global_get(vm, SV("multiply"), &multiply));
    assert(ok_value_is_fn(multiply));
    assert(!ok_value_is_native_fn(multiply));
    ok_value multiply_args[] = {ok_value_num(6), ok_value_num(7)};
    ok_value multiply_result = ok_value_nil();
    assert(ok_call(vm, multiply, 2, multiply_args, &multiply_result));
    assert(ok_value_is_num(multiply_result));
    assert(ok_value_as_num(multiply_result) == 42);
    ok_value host_add = ok_value_nil();
    assert(ok_global_get(vm, SV("host_add"), &host_add));
    ok_value add_args[] = {ok_value_num(22), ok_value_num(22)};
    ok_value add_result = ok_value_nil();
    assert(ok_call(vm, host_add, 2, add_args, &add_result));
    assert(ok_value_is_num(add_result));
    assert(ok_value_as_num(add_result) == 44);
    ok_value g_vec = ok_value_nil();
    assert(ok_global_get(vm, SV("g_vec"), &g_vec));
    assert(ok_value_is_native_instance(g_vec));
    assert(ok_value_is_instance_of(vm, g_vec, g_vec_type));
    auto vec = static_cast<std::vector<ok_value>*>(ok_value_as_native_instance(g_vec));
    assert(vec != nullptr);
    assert(vec->size() == 2);
    assert(ok_value_is_str(vec->at(0)));
    assert(ok_value_is_str(vec->at(1)));
    ok_cstring_view hello_str = ok_value_as_str(vec->at(0));
    ok_cstring_view world_str = ok_value_as_str(vec->at(1));
    assert(std::strcmp(hello_str.chars, "hello") == 0);
    assert(std::strcmp(world_str.chars, "world!") == 0);
    ok_cstring_view_deinit(&hello_str);
    ok_cstring_view_deinit(&world_str);
    assert(g_immortalized_refs.size() == 2);
    assert(ok_value_is_str(g_immortalized_refs.at(0).value));
    assert(ok_value_is_fn(g_immortalized_refs.at(1).value));
    assert(!ok_value_is_native_fn(g_immortalized_refs.at(1).value));
    ok_value life_result = ok_value_nil();
    assert(ok_call(vm, g_immortalized_refs.at(1).value, 0, nullptr, &life_result));
    assert(ok_value_is_str(life_result));
    ok_cstring_view living_str = ok_value_as_str(life_result);
    assert(std::strcmp(living_str.chars, "living") == 0);
    ok_cstring_view_deinit(&living_str);
    for (auto ref : g_immortalized_refs) {
      assert(ok_gc_unroot(vm, ref.ref));
    }
    g_immortalized_refs.clear();
    ok_value bad_args[] = {ok_value_num(1)};
    ok_value bad_result = ok_value_num(123);
    assert(!ok_call(vm, host_add, 1, bad_args, &bad_result));
    assert(ok_value_is_nil(bad_result));
    ok_value host_fail = ok_value_nil();
    assert(ok_global_get(vm, SV("host_fail"), &host_fail));
    ok_value fail_result = ok_value_num(123);
    assert(!ok_call(vm, host_fail, 0, nullptr, &fail_result));
    assert(ok_value_is_nil(fail_result));
    ok_value echo = ok_value_nil();
    assert(ok_global_get(vm, SV("host_echo"), &echo));
    ok_value echo_args[] = {ok_value_num(123)};
    ok_value echo_result = ok_value_nil();
    assert(ok_call(vm, echo, 1, echo_args, &echo_result));
    assert(ok_value_is_num(echo_result));
    assert(ok_value_as_num(echo_result) == 123);
    ok_source error_source = {.from = OK_FROM_FILE, .code = "host_fail();\n", .path = "embed"};
    assert(ok_run(vm, error_source) == OK_RUNTIME_ERROR);
    const char* callback_error_code = R"(
    glob fu failure_expected(x) {
      return x + "not a number";
    }
    host_apply(failure_expected, 1);
  )";

    ok_source callback_error_source = {.from = OK_FROM_FILE, .code = callback_error_code, .path = "embed"};
    assert(ok_run(vm, callback_error_source) == OK_RUNTIME_ERROR);
    ok_value recover_args[] = {ok_value_num(1), ok_value_num(2)};
    ok_value recover_result = ok_value_nil();
    assert(ok_call(vm, host_add, 2, recover_args, &recover_result));
    assert(ok_value_as_num(recover_result) == 3);
  }

  ok_free(vm);
  assert(g_destructor_calls == 1);
  assert(g_vector_destructor_calls == 2);
  assert(g_alloc_instance_dtor_calls == 1);
  std::puts("embedding API: OK");
  return 0;
}
