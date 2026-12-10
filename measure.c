#include "native.h"

enum { FIT_STYLE, FIT_LAYOUT, FIT_MEASURE_STYLE, FIT_TEXT, WIDTH_VALUE, WIDTH_TEXT };

static ZxValue measurement_id(UiScope *s, ZxValue context, double size) {
  ZxValue prefix = u_suffix(s, u_get(s, context, "id"), "-measure-");
  char number[64];
  zx_format_number(size, number, sizeof number);
  return u_suffix(s, prefix, number);
}

static ZxValue font_style(UiScope *s, ZxValue context, double size) {
  ZxValue formatter = u_get(s, context, "fontSize"), arg = zx_number(size);
  ZxValue value =
      zx_truth(formatter) ? u_call(s, formatter, &arg, 1) : u_pixels(s, "", size, "px");
  char *text = zx_to_utf8(s->runtime, value);
  ZxValue result = u_suffix(s, u_text(s, "font-size:"), text);
  free(text);
  return result;
}

static ZxValue text_layout(UiScope *s, ZxValue context) {
  ZxValue sizes = u_get(s, context, "sizes"), heights = u_array(s);
  for (size_t i = 0; i < u_length(sizes); i++) {
    ZxValue box = u_bounds(s, measurement_id(s, context, u_at(s, sizes, i).number));
    u_push(s, heights, zx_number(zx_truth(box) ? u_num(s, box, "height") : 0));
  }
  ZxValue args[] = {sizes, heights, u_read(s, context, "maximum")};
  return u_call(s, u_get(s, context, "choose"), args, 3);
}

static UI_NATIVE(measure_binding) {
  UI_SCOPE;
  UI_CONTEXT;
  if (op == FIT_TEXT || op == WIDTH_TEXT) {
    UI_RETURN(u_read(s, context, "text"));
  }
  if (op == WIDTH_VALUE) {
    ZxValue box = u_bounds(s, u_get(s, context, "id"));
    UI_RETURN(zx_number(zx_truth(box) ? u_num(s, box, "width") : 0));
  }
  if (op == FIT_LAYOUT) {
    UI_RETURN(text_layout(s, context));
  }
  if (op == FIT_STYLE) {
    UI_RETURN(font_style(s, context, u_num(s, text_layout(s, context), "size")));
  }
  ZxValue width = u_pixels(s, "width:", u_num(s, context, "width"), "px;");
  ZxValue font =
      font_style(s, context, u_at(s, u_get(s, context, "sizes"), index).number);
  char *text = zx_to_utf8(r, font);
  ZxValue result = u_suffix(s, width, text);
  free(text);
  UI_RETURN(result);
}

static UI_NATIVE(fit_text) {
  UI_SCOPE;
  ZxValue context = u_object(s), sizes = u_array(s);
  const char *keys[] = {"id",      "text",     "width",    "maximum",
                        "largest", "smallest", "fontSize", "choose"};
  for (size_t i = 0; i < 8; i++) {
    u_set(s, context, keys[i], args[i]);
  }
  u_set(s, context, "sizes", sizes);
  ZxValue children = u_array(s);
  for (double size = args[4].number; size >= args[5].number; size--) {
    u_push(s, sizes, zx_number(size));
    ZxValue node = u_node(s, "p", "ziran-fitted-text",
                          u_bind(s, measure_binding, context, FIT_TEXT, 0));
    u_attr(s, node, "id", measurement_id(s, context, size));
    u_attr(s, node, "style",
           u_bind(s, measure_binding, context, FIT_MEASURE_STYLE,
                  (int)u_length(sizes) - 1));
    u_push(s, children, node);
  }
  ZxValue measurements = u_node(s, "div", "ziran-text-measurements", children),
          result = u_object(s);
  u_attr(s, measurements, "aria-hidden", zx_boolean(1));
  u_set(s, result, "measurements", measurements);
  u_set(s, result, "layout", u_bind(s, measure_binding, context, FIT_LAYOUT, 0));
  u_set(s, result, "style", u_bind(s, measure_binding, context, FIT_STYLE, 0));
  UI_RETURN(result);
}

static UI_NATIVE(text_width) {
  UI_SCOPE;
  ZxValue context = u_object(s), result = u_object(s);
  u_set(s, context, "id", args[0]);
  u_set(s, context, "text", args[1]);
  ZxValue label =
      u_node(s, "span", "", u_bind(s, measure_binding, context, WIDTH_TEXT, 0));
  u_attr(s, label, "id", args[0]);
  ZxValue measurements = u_node(s, "div", "ziran-text-width-measurements", label);
  u_attr(s, measurements, "aria-hidden", zx_boolean(1));
  u_set(s, result, "measurements", measurements);
  u_set(s, result, "width", u_bind(s, measure_binding, context, WIDTH_VALUE, 0));
  UI_RETURN(result);
}

void ui_measure_register(ZxRuntime *r) {
  zx_register_native(r, "ui.fitText", fit_text);
  zx_register_native(r, "ui.measureTextWidth", text_width);
}
