#include "native.h"

enum {
  DIALOG_OPEN,
  DIALOG_STYLE,
  DIALOG_WIDTH,
  DIALOG_LABEL,
  DIALOG_CLOSE_LABEL,
  POPOVER_CLASS,
  POPOVER_OPEN,
  POPOVER_WIDTH,
  POPOVER_X,
  POPOVER_Y
};

static UI_NATIVE(surface_binding) {
  UI_SCOPE;
  UI_CONTEXT;
  switch (op) {
  case DIALOG_OPEN:
  case POPOVER_OPEN:
    UI_RETURN(u_read(s, context, "open"));
  case DIALOG_STYLE:
    UI_RETURN(u_pixels(
        s, "max-height:", fmax(1, u_num(s, u_viewport(s), "height") - 32), "px"));
  case DIALOG_WIDTH:
    UI_RETURN(u_read(s, context, "width"));
  case DIALOG_LABEL:
    UI_RETURN(u_read(s, context, "label"));
  case DIALOG_CLOSE_LABEL: {
    ZxValue label = u_get(s, context, "closeLabel");
    UI_RETURN(label.type == ZX_VOID || label.type == ZX_NULL ? u_text(s, "Close")
                                                             : u_eval(s, label));
  }
  case POPOVER_CLASS: {
    ZxValue name = u_get(s, context, "className");
    if (name.type == ZX_VOID || name.type == ZX_NULL) {
      name = u_text(s, "");
    }
    char *text = zx_to_utf8(r, name);
    ZxValue result = u_suffix(s, u_text(s, "ziran-popover "), text);
    free(text);
    UI_RETURN(result);
  }
  case POPOVER_WIDTH: {
    ZxValue width = u_read(s, context, "width");
    UI_RETURN(width.type == ZX_VOID || width.type == ZX_NULL ? zx_number(240) : width);
  }
  case POPOVER_X:
  case POPOVER_Y: {
    ZxValue position = u_get(s, context, "position");
    UI_RETURN(zx_truth(position)
                  ? u_get(s, u_eval(s, position), op == POPOVER_X ? "x" : "y")
                  : zx_void());
  }
  }
  UI_RETURN(zx_void());
}

ZxValue ui_popover(UiScope *s, ZxValue props) {
  ZxValue node = u_node(s, "div", "", u_get(s, props, "children"));
  u_attr(s, node, "id", u_get(s, props, "id"));
  u_attr(s, node, "className", u_bind(s, surface_binding, props, POPOVER_CLASS, 0));
  u_attr(s, node, "popover", u_text(s, "manual"));
  u_attr(s, node, "popoverOpen", u_bind(s, surface_binding, props, POPOVER_OPEN, 0));
  u_attr(s, node, "popoverAnchor", u_get(s, props, "anchor"));
  ZxValue placement = u_get(s, props, "placement");
  u_attr(s, node, "popoverPlacement",
         placement.type == ZX_VOID || placement.type == ZX_NULL
             ? u_text(s, "bottom-start")
             : placement);
  u_attr(s, node, "width", u_bind(s, surface_binding, props, POPOVER_WIDTH, 0));
  u_attr(s, node, "popoverX", u_bind(s, surface_binding, props, POPOVER_X, 0));
  u_attr(s, node, "popoverY", u_bind(s, surface_binding, props, POPOVER_Y, 0));
  u_attr(s, node, "onDismiss", u_get(s, props, "onClose"));
  return node;
}

static UI_NATIVE(popover) {
  UI_SCOPE;
  UI_RETURN(ui_popover(s, args[0]));
}

static ZxValue dialog_close(UiScope *s, ZxValue props) {
  ZxValue path = u_node(s, "path", "", zx_void());
  u_attr(s, path, "d", u_text(s, "M6 6L18 18M18 6L6 18"));
  u_attr(s, path, "fill", u_text(s, "none"));
  u_attr(s, path, "stroke", u_text(s, "currentColor"));
  u_attr(s, path, "stroke-width", zx_number(2));
  u_attr(s, path, "stroke-linecap", u_text(s, "round"));
  ZxValue icon = u_node(s, "svg", "", path);
  u_attr(s, icon, "width", zx_number(24));
  u_attr(s, icon, "height", zx_number(24));
  u_attr(s, icon, "viewBox", u_text(s, "0 0 24 24"));
  u_attr(s, icon, "aria-hidden", zx_boolean(1));
  ZxValue button = u_node(s, "button", "ziran-dialog-close", icon);
  u_attr(s, button, "id", u_suffix(s, u_get(s, props, "id"), "-close"));
  u_attr(s, button, "type", u_text(s, "button"));
  u_attr(s, button, "aria-label",
         u_bind(s, surface_binding, props, DIALOG_CLOSE_LABEL, 0));
  u_attr(s, button, "onClick", u_get(s, props, "onCancel"));
  return button;
}

static ZxValue dialog_children(UiScope *s, ZxValue props) {
  ZxValue children = u_get(s, props, "children"), header = u_array(s),
          rest = u_array(s);
  size_t first = 0;
  if (children.type == ZX_ARRAY && u_length(children) > 0) {
    ZxValue lead = u_at(s, children, 0);
    ZxValue tag = lead.type == ZX_OBJECT ? u_get(s, lead, "tag") : zx_void();
    if (u_is(tag, "h1") || u_is(tag, "h2") || u_is(tag, "h3")) {
      ZxValue balance = u_node(s, "div", "ziran-dialog-header-balance", zx_void());
      u_attr(s, balance, "aria-hidden", zx_boolean(1));
      u_push(s, header, balance);
      u_push(s, header, lead);
      first = 1;
    }
  }
  if (!first) {
    u_push(s, header, u_node(s, "div", "ziran-dialog-header-space", zx_void()));
  }
  u_push(s, header, dialog_close(s, props));
  u_push(s, rest, u_node(s, "div", "ziran-dialog-header", header));
  if (children.type == ZX_ARRAY) {
    for (size_t i = first; i < u_length(children); i++) {
      u_push(s, rest, u_at(s, children, i));
    }
  } else if (children.type != ZX_VOID && children.type != ZX_NULL) {
    u_push(s, rest, children);
  }
  return rest;
}

static UI_NATIVE(dialog) {
  UI_SCOPE;
  ZxValue props = args[0];
  int scrollable = zx_truth(u_get(s, props, "scrollable"));
  ZxValue node = u_node(
      s, "dialog", scrollable ? "ziran-dialog ziran-dialog-scroll" : "ziran-dialog",
      dialog_children(s, props));
  u_attr(s, node, "id", u_get(s, props, "id"));
  u_attr(s, node, "open", u_bind(s, surface_binding, props, DIALOG_OPEN, 0));
  u_attr(s, node, "style",
         scrollable ? u_bind(s, surface_binding, props, DIALOG_STYLE, 0)
                    : u_text(s, ""));
  u_attr(s, node, "width", u_bind(s, surface_binding, props, DIALOG_WIDTH, 0));
  u_attr(s, node, "aria-label", u_bind(s, surface_binding, props, DIALOG_LABEL, 0));
  u_attr(s, node, "aria-modal", zx_boolean(1));
  u_attr(s, node, "onCancel", u_get(s, props, "onCancel"));
  UI_RETURN(node);
}

static UI_NATIVE(dialog_body) {
  UI_SCOPE;
  UI_RETURN(u_node(s, "div", "ziran-dialog-body", u_get(s, args[0], "children")));
}

static UI_NATIVE(dialog_actions) {
  UI_SCOPE;
  UI_RETURN(u_node(s, "div", "ziran-dialog-actions", u_get(s, args[0], "children")));
}

enum { TIP_WIDTH, TIP_VISIBLE, TIP_X, TIP_Y, TIP_TEXT };

static double tooltip_width(UiScope *s, ZxValue props) {
  ZxValue box = u_bounds(s, u_get(s, props, "within"));
  return fmax(1, fmin(280, u_num(s, zx_truth(box) ? box : u_viewport(s), "width")));
}

static UI_NATIVE(tooltip_binding) {
  UI_SCOPE;
  UI_CONTEXT;
  if (op == TIP_TEXT) {
    UI_RETURN(u_read(s, context, "text"));
  }
  if (op == TIP_WIDTH) {
    UI_RETURN(zx_number(tooltip_width(s, context)));
  }
  ZxValue anchor = u_bounds(s, u_get(s, context, "anchor"));
  ZxValue viewport = u_viewport(s);
  if (op == TIP_VISIBLE) {
    int visible = zx_truth(u_read(s, context, "open")) &&
                  u_length(u_read(s, context, "text")) > 0 && zx_truth(anchor) &&
                  u_num(s, anchor, "y") < u_num(s, viewport, "height") &&
                  u_num(s, anchor, "y") + u_num(s, anchor, "height") > 0;
    UI_RETURN(zx_boolean(visible));
  }
  ZxValue area = u_bounds(s, u_get(s, context, "within"));
  ZxValue tip = u_bounds(s, u_get(s, context, "id"));
  ZxValue point = u_read(s, context, "point");
  if (!zx_truth(anchor) || !zx_truth(area)) {
    UI_RETURN(zx_number(0));
  }
  double left = fmax(0, u_num(s, area, "x")), top = fmax(0, u_num(s, area, "y"));
  double right =
      fmin(u_num(s, viewport, "width"), u_num(s, area, "x") + u_num(s, area, "width"));
  double bottom = fmin(u_num(s, viewport, "height"),
                       u_num(s, area, "y") + u_num(s, area, "height"));
  double height = zx_truth(tip) ? u_num(s, tip, "height") : 32;
  double x = u_num(s, anchor, "x") + u_num(s, point, "x"),
         y = u_num(s, anchor, "y") + u_num(s, point, "y");
  double above = y - height - 10, width = tooltip_width(s, context);
  UI_RETURN(zx_number(
      op == TIP_X ? fmax(left, fmin(right - width, x - width / 2))
                  : fmax(top, fmin(bottom - height, above < top ? y + 10 : above))));
}

static UI_NATIVE(tooltip) {
  UI_SCOPE;
  ZxValue props = args[0];
  ZxValue text = u_node(s, "p", "", u_bind(s, tooltip_binding, props, TIP_TEXT, 0));
  ZxValue node = u_node(s, "div", "ziran-popover ziran-tooltip", text);
  u_attr(s, node, "id", u_get(s, props, "id"));
  u_attr(s, node, "role", u_text(s, "tooltip"));
  u_attr(s, node, "popover", u_text(s, "manual"));
  u_attr(s, node, "popoverAnchor", u_get(s, props, "anchor"));
  u_attr(s, node, "popoverPlacement", u_text(s, "top-start"));
  const char *keys[] = {"width", "popoverOpen", "popoverX", "popoverY"};
  for (int i = 0; i < 4; i++) {
    u_attr(s, node, keys[i], u_bind(s, tooltip_binding, props, i, 0));
  }
  u_attr(s, node, "onDismiss", u_get(s, props, "onClose"));
  UI_RETURN(node);
}

void ui_surfaces_register(ZxRuntime *r) {
  zx_register_native(r, "ui.Dialog", dialog);
  zx_register_native(r, "ui.DialogBody", dialog_body);
  zx_register_native(r, "ui.DialogActions", dialog_actions);
  zx_register_native(r, "ui.Popover", popover);
  zx_register_native(r, "ui.Tooltip", tooltip);
}
