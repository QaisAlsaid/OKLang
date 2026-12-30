#ifndef OK_H
#define OK_H

#include <stdbool.h>
#include <stddef.h>

#include "ok/ok_fwd.h"
#include "ok/ok_source.h"
#include "ok/ok_specs.h"
#include "ok/ok_string.h"

#ifdef __cplusplus
extern "C" {
#endif // __cplusplus

typedef enum {
  OK,
  OK_PARSE_ERROR,
  OK_COMPILE_ERROR,
  OK_RUNTIME_ERROR,
} ok_result;

/* runtime */

/* creates parser + compiler + vm.
 * sets up the pipline.
 * */
ok* ok_create(ok_specs p_specs);
void ok_free(ok* p_ok);

/* runs the pipline with the source.
 * takes ownership of p_source.
 * */
ok_result ok_run(ok* p_ok, ok_source p_source);

/* values */

/* check if values are equal according to the vm rules. */
bool ok_values_equal(ok_value p_lhs, ok_value p_rhs);

/* nil;
 *   => type.of(null) == nil;
 * */
ok_value ok_value_nil(void);
bool ok_value_is_nil(ok_value p_value);

/* bool;
 *   => type.of(true) == type.of(false) == bool
 * */
ok_value ok_value_bool(bool p_value);
bool ok_value_is_bool(ok_value p_value);
bool ok_value_as_bool(ok_value p_value);

/* num;
 *   => type.of(0..9(.)0..9) == type.of(num.nan) == num
 * */
ok_value ok_value_num(double p_value);
bool ok_value_is_num(ok_value p_value);
double ok_value_as_num(ok_value p_value);

/* ptr;
 *   => type.of(<user_ptr>) == ptr
 * */
ok_value ok_value_ptr_uint(uint64_t p_value);
ok_value ok_value_ptr(void* p_value);
bool ok_value_is_ptr(ok_value p_value);
uint64_t ok_value_as_ptr_uint(ok_value p_value);
void* ok_value_as_ptr(ok_value p_value);

/* str;
 *   => type.of("hi!") == str
 * */
ok_value ok_value_str(ok* p_ok, ok_string_view p_str);
bool ok_value_is_str(ok_value p_value);
ok_cstring_view ok_value_as_str(ok_value p_value);

/* type;
 *   => type.of(type) == type
 * */

/* type; create a new native-backed type with name p_name. */
ok_value ok_value_type(ok* p_ok, ok_string_view p_name);

/* type;
 *   => type.of(<type>) == type
 * */
bool ok_value_is_type(ok_value p_value);

/* type;
 *   => type.of(p_value) == p_type
 * */
bool ok_value_is_instance_of(ok* p_ok, ok_value p_value, ok_value p_type);

/* type;
 *   => type.of(p_value)
 * */
ok_value ok_value_type_of(ok* p_ok, ok_value p_value);

/* type; set the constructor for a newly created type.
 * p_arity: the number of arguments that this constructor takes.
 * p_cb: the native callback to call to construct a value from the type.
 * the callback should return null on failure, and the new constructed value on success.
 *
 * fails when the type is frozen, or has a constructor.
 * */
bool ok_type_set_ctor(ok* p_ok, ok_value p_type, uint8_t p_arity, ok_native_fn p_cb);

/* type; attach a function into the type.
 * the function will receive the value upon calls using instance.<name>
 *
 * p_type: the type to attach the function to (mustn't be frozen).
 * p_name: the function's name.
 * p_arity: the function's arity (including the receiver).
 * p_cb: the native callback.
 *
 * fails when a p_name collides with existing memeber (property or function).
 * */
bool ok_type_attach_fn(ok* p_ok, ok_value p_type, ok_string_view p_name, uint8_t p_arity, ok_native_fn p_cb);
bool ok_type_attach_static_fn(ok* p_ok, ok_value p_type, ok_string_view p_name, uint8_t p_arity, ok_native_fn p_cb);

/* type; attach a property into the type.
 * p_type: the type to attach the property to (mustn't be frozen).
 * p_name: the property's name.
 * p_getter: the native callback to call when accessing the property.
 * p_setter: the native callback to call when storing into the property. (can be NULL for readonly).
 *
 * fails when a p_name collides with existing memeber (property or function).
 * */
bool ok_type_attach_property(
    ok* p_ok, ok_value p_type, ok_string_view p_name, ok_native_fn p_getter, ok_native_fn p_setter);
bool ok_type_attach_static_property(
    ok* p_ok, ok_value p_type, ok_string_view p_name, ok_native_fn p_getter, ok_native_fn p_setter);

/* type; freeze the type.
 * can't add attach any property or function into a type after freezing it.
 * this function must be called after attaching all the properties and functions into a type.
 *
 * p_type: the type to freeze.
 *
 * fails when the type is already frozen.
 * */
bool ok_type_freeze(ok_value p_type);

/* type; checks if value is native instance.
 *   => type.is_native(type.of(<native_instance>)) == true
 *   => type.is_native(type.of(1)) == false;
 * */
bool ok_value_is_native_instance(ok_value p_value);
void* ok_value_as_native_instance(ok_value p_value);

/* type; allocate the native-backed instance.
 * this function should be used from inside native constructor callback.
 *
 * p_type: the type of the instance.
 * p_size: the required allocation size (aligned to no more then max_align_t).
 * p_dtor: the destructor callback for the instance. (can be NULL for no destructor).
 * p_tracer: the tracer callback for the instance. (can be NULL for no tracer).
 *
 * returns null on failure, and the newly created instance on success.
 * */

ok_value ok_value_native_instance_allocated(
    ok* p_ok, ok_value p_type, size_t p_size, ok_native_destructor p_dtor, ok_native_tracer p_tracer);

/* type; wrap an already allocated native-backed instance.
 * this function should be used from inside native constructor callback.
 *
 * p_type: the type of the instance.
 * p_userdata: the already-allocated instance to wrap.
 * p_dtor: the destructor callback for the instance. (can be NULL for no destructor).
 * p_tracer: the tracer callback for the instance. (can be NULL for no tracer).
 *
 * returns null on failure, and the newly created instance on success.
 * */
ok_value ok_value_native_instance_wrapped(
    ok* p_ok, ok_value p_type, void* p_userdata, ok_native_destructor p_dtor, ok_native_tracer p_tracer);

/* type; non-primitive types; eveything other than (nil, bool, num, ptr).
 *   => type.is_object("...") == true
 * */
bool ok_value_is_object(ok_value p_value);

/* type; all callable functions (script or native).
 *   => type.is_fn(<native_callback>) == true
 *
 * let obj = Obj();
 *   => type.is_fn(obj.method) == true
 *
 *   => type.is_fn(fu () {}) == true
 * */
bool ok_value_is_fn(ok_value p_value);

/* fn; discriminate native functions from script function.
 *   => fn.is_native(<native_callback>) == true
 *   => fn.is_native(fu () {}) == false
 * */
bool ok_value_is_native_fn(ok_value p_value);
ok_native_fn ok_value_as_native_fn(ok_value p_value);
ok_value ok_value_native_fn(ok* p_ok, ok_string_view p_name, uint8_t p_arity, ok_native_fn p_cb);

/* call a callable value.
 * this function can be used to call a value fn.is_fn or to construct types.
 *
 * p_calle: the value to be called. can be script or native functions.
 * p_argc: the arguments count (including the receiver for attached functions).
 * p_argv: array of arguments, should have at least p_argc values.
 * p_result: the result from the call.
 *
 * fails when p_callee isn't callable.
 * */
bool ok_call(ok* p_ok, ok_value p_callee, uint8_t p_argc, const ok_value* p_argv, ok_value* p_result);

/* native error: raise a runtime error from inside a native call.
 *
 * fails when not in a native call.
 * */
bool ok_native_error(ok* p_ok, ok_string_view p_message);

/* globals */

/* define a global value.
 * p_name: the global's name.
 * p_value: the global's value.
 * p_is_mutable: should this global be mutable?!
 *
 * fails if name collides with other global.
 * */
bool ok_global_define(ok* p_ok, ok_string_view p_name, ok_value p_value, bool p_is_mutable);

/* get a global value by name.
 * p_name: the global's name.
 * p_value: the output value.
 *
 * fails when there is no global with such a name.
 * */
bool ok_global_get(ok* p_ok, ok_string_view p_name, ok_value* p_value);

/* gc */

/* pause the gc. (idempotent is already paused). */
void ok_gc_pause(ok* p_ok);

/* resume the gc. (idempotent if already resumed). */
void ok_gc_resume(ok* p_ok);

/* mark a value.
 * p_value: the value to mark.
 *
 * fails when called from outside the tracer callback.
 * */
bool ok_gc_mark_value(ok* p_ok, ok_value p_value);

/* root a value.
 * p_value: the value to root.
 *
 * returns a reference to the rooted value for unrooting, returns invalid_ref on failure, check with ok_is_ref_valid().
 * */

ok_ref ok_gc_root(ok* p_ok, ok_value p_value);

bool ok_is_ref_valid(ok_ref p_ref);

/*
 * unroot a value.
 * p_ref: the reference returned by ok_gc_root().
 *
 * fails when the reference is invalid. or double unroot.
 * */

bool ok_gc_unroot(ok* p_ok, ok_ref p_ref);

#ifdef __cplusplus
}
#endif // __cplusplus

#endif // OK_H
