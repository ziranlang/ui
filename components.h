#ifndef ZIRAN_UI_COMPONENTS_H
#define ZIRAN_UI_COMPONENTS_H

#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include <ziran_value.h>

/* Keep literal keys visible to the portable compiler. These single-use
 * arguments lower to direct value instructions without creating C pointers. */
#define u_is(value, text) zxv_equal((value), zxv_string(text))
#define u_get(object, key) zxv_get((object), zxv_string(key))
#define u_set(object, key, value) zxv_set((object), zxv_string(key), (value))
#define u_at(array, index) zxv_get((array), zxv_number(index))

static inline int u_is_undefined(zx_value value) {
  return zxv_equal(value, zxv_undefined());
}

static inline int u_is_null(zx_value value) {
  return zxv_equal(value, zxv_null());
}

static inline int u_is_function(zx_value value) {
  return u_is(zxv_typeof(value), "function");
}

static inline int u_is_object(zx_value value) {
  return !u_is_null(value) && !zxv_is_array(value) && u_is(zxv_typeof(value), "object");
}

static inline double u_value_number(zx_value value) {
  if (zxv_is_number(value)) {
    return zxv_as_number(value);
  }
  return zxv_equal(value, zxv_boolean(1));
}

static inline size_t u_length(zx_value value) {
  if (zxv_is_string(value) || zxv_is_array(value)) {
    return (size_t)zxv_length(value);
  }
  return 0;
}

static inline double u_at_number(zx_value array, size_t index) {
  return u_value_number(u_at(array, index));
}

static inline int u_int(zx_value array, size_t index) {
  return (int)u_at_number(array, index);
}

static inline void u_push(zx_value array, zx_value value) {
  zxv_set(array, zxv_number(zxv_length(array)), value);
}

static inline zx_value u_array(const zx_value *items, size_t length) {
  zx_value values = zxv_array();
  for (size_t i = 0; i < length; i++) {
    zxv_set(values, zxv_number(i), items[i]);
  }
  return values;
}

static inline zx_value u_call(zx_value function, const zx_value *arguments,
                              size_t length) {
  return zxv_call(function, u_array(arguments, length));
}

static inline zx_value u_eval(zx_value value) {
  if (u_is_function(value)) {
    return zxv_call0(value);
  }
  return value;
}

static inline zx_value u_read(zx_value object, const char *key) {
  return u_eval(u_get(object, key));
}

static inline double u_num(zx_value object, const char *key) {
  return u_value_number(u_read(object, key));
}

static inline void u_number(zx_value object, const char *key, double number) {
  u_set(object, key, zxv_number(number));
}

static inline unsigned u_code(zx_value text, size_t index) {
  return (unsigned)zxv_char_code(text, index);
}

static inline zx_value u_suffix(zx_value prefix, const char *suffix) {
  return zxv_concat(zxv_to_string(prefix), zxv_string(suffix));
}

static inline zx_value u_number_suffix(zx_value prefix, double number,
                                       const char *suffix) {
  return u_suffix(zxv_concat(prefix, zxv_to_string(zxv_number(number))), suffix);
}

static inline zx_value u_pixels(const char *prefix, double number, const char *suffix) {
  return u_number_suffix(zxv_string(prefix), number, suffix);
}

/* Portable counterpart of zx_ui_element. Preserve a caller's child array,
 * including nested arrays and lazy values, without flattening or evaluating it. */
static inline zx_value u_element(zx_value tag, zx_value props, zx_value children) {
  zx_value node = zxv_object();
  u_set(node, "tag", tag);
  u_set(node, "props", props);
  u_set(node, "children", children);
  return node;
}

static inline zx_value u_children(zx_value child) {
  zx_value content = zxv_array();
  if (!u_is_undefined(child)) {
    u_push(content, child);
  }
  return content;
}

static inline zx_value u_node(const char *tag, const char *class_name,
                              zx_value children) {
  zx_value props = zxv_object();
  if (class_name[0]) {
    u_set(props, "className", zxv_string(class_name));
  }
  return u_element(zxv_string(tag), props, u_children(children));
}

static inline void u_attr(zx_value node, const char *key, zx_value value) {
  u_set(u_get(node, "props"), key, value);
}

/* Forward only the attributes a component accepts, including lazy bindings. */
static inline void u_copy_attrs(zx_value node, zx_value props, const char **keys,
                                size_t count) {
  for (size_t i = 0; i < count; i++) {
    u_attr(node, keys[i], u_get(props, keys[i]));
  }
}

#define u_count(keys) (sizeof(keys) / sizeof((keys)[0]))

static inline zx_value u_bind(zx_value (*function)(zx_value, zx_value),
                              zx_value context, int op, int index) {
  zx_value data = zxv_array();
  u_push(data, context);
  u_push(data, zxv_number(op));
  u_push(data, zxv_number(index));
  return zxv_bind(function, data);
}

static inline double u_min(double left, double right) {
  return right != right || left < right ? left : right;
}

static inline double u_max(double left, double right) {
  return right != right || left > right ? left : right;
}

static inline double u_trunc(double number) {
  return number < 0 ? ceil(number) : floor(number);
}

static inline int u_is_finite(double number) {
  return number - number == 0;
}

void ui_scroll_to(zx_value state, double offset, double maximum);
void ui_scroll_glide(zx_value state, double delta, double maximum);
int ui_scroll_frame_changed(zx_value state, double time, double maximum);
zx_value ui_popover(zx_value props);

#endif
