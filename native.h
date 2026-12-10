#ifndef ZIRAN_UI_NATIVE_H
#define ZIRAN_UI_NATIVE_H

#include "zx/ui/builder.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

/* Frontend callbacks may collect: retain temporaries until this call returns.
   The temporary array itself is managed, so protected errors can unwind the
   root chain without leaking a separately allocated C buffer. */
typedef struct {
  ZxRuntime *runtime;
  ZxRoots roots;
  ZxValue temporaries;
} UiScope;

static inline void u_begin(UiScope *s, ZxRuntime *r) {
  s->runtime = r;
  s->temporaries = zx_array(r, NULL, 0);
  s->roots = (ZxRoots){r->roots, &s->temporaries, 1};
  r->roots = &s->roots;
}

static inline ZxValue u_keep(UiScope *s, ZxValue value) {
  zx_set(s->runtime, s->temporaries, zx_number(s->temporaries.heap->length), value);
  return value;
}

static inline ZxValue u_end(UiScope *s, ZxValue value) {
  s->runtime->roots = s->roots.parent;
  return value;
}

static inline ZxValue u_text(UiScope *s, const char *text) {
  return u_keep(s, zx_utf8(s->runtime, text));
}

static inline ZxValue u_get(UiScope *s, ZxValue object, const char *key) {
  return u_keep(s, zx_get(s->runtime, object, u_text(s, key)));
}

static inline void u_set(UiScope *s, ZxValue object, const char *key, ZxValue value) {
  zx_set(s->runtime, object, u_text(s, key), value);
}

static inline ZxValue u_object(UiScope *s) {
  return u_keep(s, zx_object(s->runtime, NULL, NULL, 0));
}

static inline ZxValue u_array(UiScope *s) {
  return u_keep(s, zx_array(s->runtime, NULL, 0));
}

static inline size_t u_length(ZxValue array) {
  return array.heap ? array.heap->length : 0;
}

static inline ZxValue u_at(UiScope *s, ZxValue array, size_t index) {
  return u_keep(s, zx_get(s->runtime, array, zx_number(index)));
}

static inline void u_push(UiScope *s, ZxValue array, ZxValue value) {
  zx_set(s->runtime, array, zx_number(u_length(array)), value);
}

static inline ZxValue u_call(UiScope *s, ZxValue fn, const ZxValue *args, size_t n) {
  return u_keep(s, zx_call(s->runtime, fn, args, n));
}

static inline ZxValue u_eval(UiScope *s, ZxValue value) {
  return value.type == ZX_FUNCTION ? u_call(s, value, NULL, 0) : value;
}

static inline ZxValue u_read(UiScope *s, ZxValue object, const char *key) {
  return u_eval(s, u_get(s, object, key));
}

static inline double u_num(UiScope *s, ZxValue object, const char *key) {
  return u_read(s, object, key).number;
}

static inline void u_number(UiScope *s, ZxValue object, const char *key, double n) {
  u_set(s, object, key, zx_number(n));
}

static inline int u_is(ZxValue value, const char *text) {
  if (value.type != ZX_STRING || u_length(value) != strlen(text)) {
    return 0;
  }
  for (size_t i = 0; i < u_length(value); i++) {
    if (value.heap->text[i] != (unsigned char)text[i]) {
      return 0;
    }
  }
  return 1;
}

static inline ZxValue u_suffix(UiScope *s, ZxValue prefix, const char *suffix) {
  char *left = zx_to_utf8(s->runtime, prefix);
  size_t n = strlen(left) + strlen(suffix) + 1;
  char *text = malloc(n);
  if (!text) {
    zx_error("ui: out of memory");
  }
  snprintf(text, n, "%s%s", left, suffix);
  ZxValue value = u_text(s, text);
  free(text);
  free(left);
  return value;
}

static inline ZxValue u_pixels(UiScope *s, const char *prefix, double n,
                               const char *suffix) {
  char number[64];
  zx_format_number(n, number, sizeof number);
  return u_suffix(s, u_suffix(s, u_text(s, prefix), number), suffix);
}

static inline ZxValue u_node(UiScope *s, const char *tag, const char *class_name,
                             ZxValue children) {
  ZxUiProperty props[] = {{"className", u_text(s, class_name)}};
  return u_keep(s, zx_ui_element(s->runtime, tag, props, class_name[0] ? 1 : 0,
                                 children.type == ZX_VOID ? NULL : &children,
                                 children.type == ZX_VOID ? 0 : 1));
}

static inline void u_attr(UiScope *s, ZxValue node, const char *key, ZxValue value) {
  u_set(s, u_get(s, node, "props"), key, value);
}

static inline ZxValue u_bind(UiScope *s, ZxNative fn, ZxValue context, int op,
                             int index) {
  ZxValue captures[] = {context, zx_number(op), zx_number(index)};
  return u_keep(s, zx_native_closure(s->runtime, fn, captures, 3));
}

static inline ZxValue u_bounds(UiScope *s, ZxValue id) {
  if (!s->runtime->bounds) {
    zx_error("ui: bounds requires a UI host");
  }
  char *text = zx_to_utf8(s->runtime, id);
  ZxValue result = u_keep(s, s->runtime->bounds(s->runtime, text));
  free(text);
  return result;
}

static inline ZxValue u_viewport(UiScope *s) {
  if (!s->runtime->viewport) {
    zx_error("ui: viewport requires a UI host");
  }
  return u_keep(s, s->runtime->viewport(s->runtime));
}

static inline void u_focus(UiScope *s, ZxValue id) {
  if (!s->runtime->focus) {
    zx_error("ui: focus requires a UI host");
  }
  char *text = zx_to_utf8(s->runtime, id);
  s->runtime->focus(s->runtime, text, 0, 0);
  free(text);
}

#define UI_NATIVE(name)                                                                \
  ZxValue name(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t count)
#define UI_SCOPE                                                                       \
  UiScope scope;                                                                       \
  u_begin(&scope, r);                                                                  \
  UiScope *s = &scope;                                                                 \
  (void)self;                                                                          \
  (void)args;                                                                          \
  (void)count
#define UI_RETURN(value) return u_end(s, (value))
#define UI_CONTEXT                                                                     \
  ZxValue context = self.heap->items[0];                                               \
  int op = (int)self.heap->items[1].number;                                            \
  int index = (int)self.heap->items[2].number;                                         \
  (void)index;                                                                         \
  (void)op

ZxValue ui_motion(UiScope *s);
void ui_scroll_to(UiScope *s, ZxValue state, double offset, double maximum);
void ui_scroll_glide(UiScope *s, ZxValue state, double delta, double maximum);
int ui_scroll_frame(UiScope *s, ZxValue state, double time, double maximum);
ZxValue ui_popover(UiScope *s, ZxValue props);
void zx_ui_components_register(ZxRuntime *r, void *host);
#endif
