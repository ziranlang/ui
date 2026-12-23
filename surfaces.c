#include "components.h"

enum {
  DIALOG_OPEN,
  DIALOG_STYLE,
  DIALOG_WIDTH,
  DIALOG_LABEL,
  DIALOG_CLOSE_LABEL,
  DIALOG_CLOSEDBY,
  POPOVER_CLASS,
  POPOVER_OPEN,
  POPOVER_WIDTH,
  POPOVER_X,
  POPOVER_Y
};

static zx_value surface_binding(zx_value capture, zx_value arguments) {
  (void)arguments;
  zx_value context = u_at(capture, 0);
  int op = u_int(capture, 1);
  switch (op) {
  case DIALOG_OPEN:
  case POPOVER_OPEN:
    return u_read(context, "open");
  case DIALOG_STYLE:
    return u_pixels("max-height:", u_max(1, u_num(zxv_viewport(), "height") - 32),
                    "px");
  case DIALOG_WIDTH:
    return u_read(context, "width");
  case DIALOG_LABEL:
    return u_read(context, "label");
  case DIALOG_CLOSE_LABEL: {
    zx_value label = u_get(context, "closeLabel");
    return u_is_undefined(label) || u_is_null(label) ? zxv_string("Close")
                                                     : u_eval(label);
  }
  case DIALOG_CLOSEDBY: {
    zx_value by = u_get(context, "closedby");
    return u_is_undefined(by) || u_is_null(by) ? zxv_string("any") : u_eval(by);
  }
  case POPOVER_CLASS: {
    zx_value name = u_get(context, "className");
    if (u_is_undefined(name) || u_is_null(name)) {
      name = zxv_string("");
    }
    return zxv_concat(zxv_string("ziran-popover "), zxv_to_string(name));
  }
  case POPOVER_WIDTH: {
    zx_value width = u_read(context, "width");
    return u_is_undefined(width) || u_is_null(width) ? zxv_number(240) : width;
  }
  case POPOVER_X:
  case POPOVER_Y: {
    zx_value position = u_get(context, "position");
    return zxv_truth(position) ? u_get(u_eval(position), op == POPOVER_X ? "x" : "y")
                               : zxv_undefined();
  }
  }
  return zxv_undefined();
}

zx_value ui_popover(zx_value props) {
  zx_value node = u_node("div", "", u_get(props, "children"));
  u_attr(node, "id", u_get(props, "id"));
  u_attr(node, "className", u_bind(surface_binding, props, POPOVER_CLASS, 0));
  u_attr(node, "popover", zxv_string("manual"));
  u_attr(node, "popoverOpen", u_bind(surface_binding, props, POPOVER_OPEN, 0));
  u_attr(node, "popoverAnchor", u_get(props, "anchor"));
  u_attr(node, "popoverPersistent", u_get(props, "persistent"));
  zx_value placement = u_get(props, "placement");
  u_attr(node, "popoverPlacement",
         u_is_undefined(placement) || u_is_null(placement) ? zxv_string("bottom-start")
                                                           : placement);
  u_attr(node, "width", u_bind(surface_binding, props, POPOVER_WIDTH, 0));
  u_attr(node, "popoverX", u_bind(surface_binding, props, POPOVER_X, 0));
  u_attr(node, "popoverY", u_bind(surface_binding, props, POPOVER_Y, 0));
  u_attr(node, "onDismiss", u_get(props, "onClose"));
  return node;
}

static zx_value dialog_close(zx_value props) {
  zx_value path = u_node("path", "", zxv_undefined());
  u_attr(path, "d", zxv_string("M6 6L18 18M18 6L6 18"));
  u_attr(path, "fill", zxv_string("none"));
  u_attr(path, "stroke", zxv_string("currentColor"));
  u_attr(path, "stroke-width", zxv_number(2));
  u_attr(path, "stroke-linecap", zxv_string("round"));
  zx_value icon = u_node("svg", "", path);
  u_attr(icon, "width", zxv_number(24));
  u_attr(icon, "height", zxv_number(24));
  u_attr(icon, "viewBox", zxv_string("0 0 24 24"));
  u_attr(icon, "aria-hidden", zxv_boolean(1));
  zx_value button = u_node("button", "ziran-dialog-close", icon);
  u_attr(button, "id", u_suffix(u_get(props, "id"), "-close"));
  u_attr(button, "type", zxv_string("button"));
  u_attr(button, "aria-label", u_bind(surface_binding, props, DIALOG_CLOSE_LABEL, 0));
  u_attr(button, "onClick", u_get(props, "onCancel"));
  return button;
}

static zx_value dialog_children(zx_value props) {
  zx_value children = u_get(props, "children"), header = zxv_array(),
           rest = zxv_array();
  size_t first = 0;
  if (zxv_is_array(children) && u_length(children) > 0) {
    zx_value lead = u_at(children, 0);
    zx_value tag = u_is_object(lead) ? u_get(lead, "tag") : zxv_undefined();
    if (u_is(tag, "h1") || u_is(tag, "h2") || u_is(tag, "h3")) {
      zx_value balance = u_node("div", "ziran-dialog-header-balance", zxv_undefined());
      u_attr(balance, "aria-hidden", zxv_boolean(1));
      u_push(header, balance);
      u_push(header, lead);
      first = 1;
    }
  }
  if (!first) {
    u_push(header, u_node("div", "ziran-dialog-header-space", zxv_undefined()));
  }
  u_push(header, dialog_close(props));
  u_push(rest, u_node("div", "ziran-dialog-header", header));
  if (zxv_is_array(children)) {
    for (size_t i = first; i < u_length(children); i++) {
      u_push(rest, u_at(children, i));
    }
  } else if (!u_is_undefined(children) && !u_is_null(children)) {
    u_push(rest, children);
  }
  return rest;
}

zx_value ui_dialog(zx_value props) {
  int scrollable = zxv_truth(u_get(props, "scrollable"));
  zx_value node =
      u_node("dialog", scrollable ? "ziran-dialog ziran-dialog-scroll" : "ziran-dialog",
             dialog_children(props));
  u_attr(node, "id", u_get(props, "id"));
  u_attr(node, "open", u_bind(surface_binding, props, DIALOG_OPEN, 0));
  u_attr(node, "style",
         scrollable ? u_bind(surface_binding, props, DIALOG_STYLE, 0) : zxv_string(""));
  u_attr(node, "width", u_bind(surface_binding, props, DIALOG_WIDTH, 0));
  u_attr(node, "aria-label", u_bind(surface_binding, props, DIALOG_LABEL, 0));
  u_attr(node, "aria-modal", zxv_boolean(1));
  u_attr(node, "closedby", u_bind(surface_binding, props, DIALOG_CLOSEDBY, 0));
  u_attr(node, "initialFocus", zxv_string("field"));
  u_attr(node, "onCancel", u_get(props, "onCancel"));
  return node;
}

zx_value ui_dialog_body(zx_value props) {
  return u_node("div", "ziran-dialog-body", u_get(props, "children"));
}

zx_value ui_dialog_actions(zx_value props) {
  return u_node("div", "ziran-dialog-actions", u_get(props, "children"));
}

enum { TIP_WIDTH, TIP_VISIBLE, TIP_X, TIP_Y, TIP_TEXT };

static double tooltip_width(zx_value props) {
  zx_value box = zxv_bounds(u_get(props, "within"));
  return u_max(1, u_min(280, u_num(zxv_truth(box) ? box : zxv_viewport(), "width")));
}

static zx_value tooltip_binding(zx_value capture, zx_value arguments) {
  (void)arguments;
  zx_value context = u_at(capture, 0);
  int op = u_int(capture, 1);
  if (op == TIP_TEXT) {
    return u_read(context, "text");
  }
  if (op == TIP_WIDTH) {
    return zxv_number(tooltip_width(context));
  }
  zx_value anchor = zxv_bounds(u_get(context, "anchor"));
  zx_value viewport = zxv_viewport();
  if (op == TIP_VISIBLE) {
    int visible = zxv_truth(u_read(context, "open")) &&
                  u_length(u_read(context, "text")) > 0 && zxv_truth(anchor) &&
                  u_num(anchor, "y") < u_num(viewport, "height") &&
                  u_num(anchor, "y") + u_num(anchor, "height") > 0;
    return zxv_boolean(visible);
  }
  zx_value area = zxv_bounds(u_get(context, "within"));
  zx_value tip = zxv_bounds(u_get(context, "id"));
  zx_value point = u_read(context, "point");
  if (!zxv_truth(anchor) || !zxv_truth(area)) {
    return zxv_number(0);
  }
  double left = u_max(0, u_num(area, "x")), top = u_max(0, u_num(area, "y"));
  double right =
      u_min(u_num(viewport, "width"), u_num(area, "x") + u_num(area, "width"));
  double bottom =
      u_min(u_num(viewport, "height"), u_num(area, "y") + u_num(area, "height"));
  double height = zxv_truth(tip) ? u_num(tip, "height") : 32;
  double x = u_num(anchor, "x") + u_num(point, "x"),
         y = u_num(anchor, "y") + u_num(point, "y");
  double above = y - height - 10, width = tooltip_width(context);
  return zxv_number(
      op == TIP_X ? u_max(left, u_min(right - width, x - width / 2))
                  : u_max(top, u_min(bottom - height, above < top ? y + 10 : above)));
}

zx_value ui_tooltip(zx_value props) {
  zx_value text = u_node("p", "", u_bind(tooltip_binding, props, TIP_TEXT, 0));
  zx_value node = u_node("div", "ziran-popover ziran-tooltip", text);
  u_attr(node, "id", u_get(props, "id"));
  u_attr(node, "role", zxv_string("tooltip"));
  u_attr(node, "popover", zxv_string("manual"));
  u_attr(node, "popoverAnchor", u_get(props, "anchor"));
  u_attr(node, "popoverPlacement", zxv_string("top-start"));
  const char *keys[] = {"width", "popoverOpen", "popoverX", "popoverY"};
  for (int i = 0; i < 4; i++) {
    u_attr(node, keys[i], u_bind(tooltip_binding, props, i, 0));
  }
  u_attr(node, "onDismiss", u_get(props, "onClose"));
  return node;
}
