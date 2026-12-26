#include "components.h"

enum { FIT_STYLE, FIT_LAYOUT, FIT_MEASURE_STYLE, FIT_TEXT, WIDTH_VALUE, WIDTH_TEXT };

static zx_value measurement_id(zx_value context, double size) {
  zx_value prefix = u_suffix(u_get(context, "id"), "-measure-");
  return u_number_suffix(prefix, size, "");
}

static zx_value font_style(zx_value context, double size) {
  zx_value formatter = u_get(context, "fontSize"), arg = zxv_number(size);
  zx_value value =
      zxv_truth(formatter) ? zxv_call1(formatter, arg) : u_pixels("", size, "px");
  return zxv_concat(zxv_string("font-size:"), zxv_to_string(value));
}

static zx_value text_layout(zx_value context) {
  zx_value sizes = u_get(context, "sizes"), heights = zxv_array();
  for (size_t i = 0; i < u_length(sizes); i++) {
    zx_value box = zxv_bounds(measurement_id(context, u_at_number(sizes, i)));
    u_push(heights, zxv_number(zxv_truth(box) ? u_num(box, "height") : 0));
  }
  return zxv_call3(u_get(context, "choose"), sizes, heights,
                   u_read(context, "maximum"));
}

static zx_value measure_binding(zx_value capture, zx_value arguments) {
  (void)arguments;
  zx_value context = u_at(capture, 0);
  int op = u_int(capture, 1);
  int index = u_int(capture, 2);
  if (op == FIT_TEXT || op == WIDTH_TEXT) {
    return u_read(context, "text");
  }
  if (op == WIDTH_VALUE) {
    zx_value box = zxv_bounds(u_get(context, "id"));
    return zxv_number(zxv_truth(box) ? u_num(box, "width") : 0);
  }
  if (op == FIT_LAYOUT) {
    return text_layout(context);
  }
  if (op == FIT_STYLE) {
    return font_style(context, u_num(text_layout(context), "size"));
  }
  zx_value width = u_pixels("width:", u_num(context, "width"), "px;");
  zx_value font = font_style(context, u_at_number(u_get(context, "sizes"), index));
  return zxv_concat(width, font);
}

zx_value ui_fit_text(zx_value id, zx_value text, zx_value width, zx_value maximum,
                     zx_value largest, zx_value smallest, zx_value font_size,
                     zx_value choose) {
  zx_value context = zxv_object(), sizes = zxv_array();
  u_set(context, "id", id);
  u_set(context, "text", text);
  u_set(context, "width", width);
  u_set(context, "maximum", maximum);
  u_set(context, "fontSize", font_size);
  u_set(context, "choose", choose);
  u_set(context, "sizes", sizes);
  zx_value children = zxv_array();
  for (double size = u_value_number(largest); size >= u_value_number(smallest);
       size--) {
    u_push(sizes, zxv_number(size));
    zx_value node =
        u_node("p", "ziran-fitted-text", u_bind(measure_binding, context, FIT_TEXT, 0));
    u_attr(node, "id", measurement_id(context, size));
    u_attr(
        node, "style",
        u_bind(measure_binding, context, FIT_MEASURE_STYLE, (int)u_length(sizes) - 1));
    u_push(children, node);
  }
  zx_value measurements = u_node("div", "ziran-text-measurements", children),
           result = zxv_object();
  u_attr(measurements, "aria-hidden", zxv_boolean(1));
  u_set(result, "measurements", measurements);
  u_set(result, "layout", u_bind(measure_binding, context, FIT_LAYOUT, 0));
  u_set(result, "style", u_bind(measure_binding, context, FIT_STYLE, 0));
  return result;
}

static zx_value text_width(zx_value id, zx_value text, double minimum) {
  zx_value context = zxv_object(), result = zxv_object();
  u_set(context, "id", id);
  u_set(context, "text", text);
  zx_value label = u_node("span", "", u_bind(measure_binding, context, WIDTH_TEXT, 0));
  u_attr(label, "id", id);
  if (minimum > 0 && minimum <= 2147483647 && minimum == floor(minimum)) {
    u_attr(label, "style", u_pixels("min-width:", minimum, "px"));
    u_attr(label, "data-ziran-measure", zxv_string("width"));
    u_attr(label, "data-ziran-estimate", zxv_number(minimum));
  } else {
    u_attr(label, "data-ziran-measure", zxv_string("retain"));
  }
  zx_value measurements = u_node("div", "ziran-text-width-measurements", label);
  u_attr(measurements, "aria-hidden", zxv_boolean(1));
  u_set(result, "measurements", measurements);
  u_set(result, "width", u_bind(measure_binding, context, WIDTH_VALUE, 0));
  return result;
}

zx_value ui_text_width(zx_value id, zx_value text) {
  return text_width(id, text, 0);
}

zx_value ui_text_width_at_least(zx_value id, zx_value text, zx_value minimum) {
  return text_width(id, text, u_value_number(minimum));
}
