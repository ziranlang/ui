#include "components.h"

enum { DRAG_START, DRAG_MOVE, DRAG_RELEASE, DRAG_CANCEL, DRAG_CLICK, DRAG_FRAME };

static zx_value signal_value(zx_value context, const char *key) {
  return u_get(u_get(context, key), "value");
}

static void set_signal(zx_value context, const char *key, zx_value value) {
  u_set(u_get(context, key), "value", value);
}

static void cancel(zx_value state) {
  set_signal(state, "active", zxv_string(""));
  set_signal(state, "moving", zxv_boolean(0));
  u_set(state, "panning", zxv_boolean(0));
  u_number(state, "edgeAt", -1);
  u_number(state, "carry", 0);
}

static zx_value point(double x, double y) {
  zx_value result = zxv_object();
  u_number(result, "x", x);
  u_number(result, "y", y);
  return result;
}

static zx_value drag_action(zx_value state, const char *action, zx_value id,
                            zx_value at) {
  zx_value handler = u_get(u_get(state, "options"), action);
  return !strcmp(action, "tap") ? zxv_call1(handler, id) : zxv_call2(handler, id, at);
}

static int scroll_by(zx_value state, double pixels) {
  zx_value arg = zxv_number(pixels);
  return zxv_truth(zxv_call1(u_get(state, "scrollBy"), arg));
}

static void move(zx_value state, zx_value event) {
  zx_value at = point(u_num(event, "clientX"), u_num(event, "clientY"));
  set_signal(state, "point", at);
  zx_value origin = u_get(state, "origin");
  double dx = u_num(at, "x") - u_num(origin, "x"),
         dy = u_num(at, "y") - u_num(origin, "y");
  if (!zxv_truth(signal_value(state, "moving")) && dx * dx + dy * dy >= 36) {
    if (zxv_truth(u_get(state, "touch"))) {
      u_set(state, "panning", zxv_boolean(1));
    } else {
      set_signal(state, "moving", zxv_boolean(1));
    }
  }
  if (zxv_truth(u_get(state, "panning"))) {
    scroll_by(state, floor(u_num(state, "lastY") - u_num(at, "y") + 0.5));
  }
  u_number(state, "lastY", u_num(at, "y"));
  if (zxv_truth(signal_value(state, "moving"))) {
    drag_action(state, "move", signal_value(state, "active"), at);
  }
}

static zx_value drag_callback(zx_value capture, zx_value arguments) {
  zx_value context = u_at(capture, 0);
  int op = u_int(capture, 1);
  zx_value state = context, active = signal_value(state, "active");
  if (op == DRAG_CANCEL) {
    cancel(state);
  } else if (op == DRAG_START) {
    zx_value event = u_at(arguments, 1);
    if (u_num(event, "button") != 0) {
      return zxv_undefined();
    }
    cancel(state);
    set_signal(state, "active", u_at(arguments, 0));
    int pan = u_is(u_get(event, "pointerType"), "touch") &&
              !zxv_truth(u_get(u_get(state, "options"), "handle"));
    u_set(state, "touch", zxv_boolean(pan));
    zx_value at = point(u_num(event, "clientX"), u_num(event, "clientY"));
    u_set(state, "origin", at);
    set_signal(state, "point", at);
    u_number(state, "lastY", u_num(at, "y"));
    u_number(state, "pressedAt", -1);
    u_number(state, "lastFrame", -1);
  } else if (op == DRAG_CLICK) {
    if (u_num(u_at(arguments, 1), "detail") == 0) {
      drag_action(state, "tap", u_at(arguments, 0), zxv_undefined());
    }
  } else if (!zxv_truth(active)) {
    return op == DRAG_MOVE || op == DRAG_FRAME ? zxv_boolean(0) : zxv_undefined();
  } else if (op == DRAG_MOVE || op == DRAG_RELEASE) {
    move(state, u_at(arguments, 0));
    if (op == DRAG_RELEASE) {
      int dragged = zxv_truth(signal_value(state, "moving")),
          panning = zxv_truth(u_get(state, "panning"));
      zx_value at = signal_value(state, "point");
      cancel(state);
      if (dragged || !panning) {
        drag_action(state, dragged ? "drop" : "tap", active, at);
      }
    }
  } else if (op == DRAG_FRAME) {
    double time = u_at_number(arguments, 0);
    if (u_num(state, "pressedAt") < 0) {
      u_number(state, "pressedAt", time);
    }
    double last = u_num(state, "lastFrame"),
           elapsed = last < 0 ? 0 : u_max(0, u_min(100, time - last));
    u_number(state, "lastFrame", time);
    int changed = 0;
    if (zxv_truth(u_get(state, "touch")) && !zxv_truth(u_get(state, "panning")) &&
        !zxv_truth(signal_value(state, "moving")) &&
        time - u_num(state, "pressedAt") >= 600) {
      set_signal(state, "moving", zxv_boolean(1));
      changed = 1;
    }
    if (!zxv_truth(signal_value(state, "moving"))) {
      return zxv_boolean(0);
    }
    zx_value edge_fn = u_get(u_get(state, "options"), "edge");
    if (zxv_truth(edge_fn)) {
      zx_value edge = u_eval(edge_fn);
      double y = u_num(signal_value(state, "point"), "y");
      double top = u_num(edge, "top"), bottom = u_num(edge, "bottom");
      double depth = u_max(-2, u_min(2, y < top + 48      ? (y - top - 48) / 48
                                        : y > bottom - 48 ? (y - bottom + 48) / 48
                                                          : 0));
      if (depth == 0) {
        u_number(state, "edgeAt", -1);
        u_number(state, "carry", 0);
      } else {
        if (u_num(state, "edgeAt") < 0) {
          u_number(state, "edgeAt", time);
        }
        if (time - u_num(state, "edgeAt") >= 150) {
          double carry = u_num(state, "carry") + 700 * depth * elapsed / 1000;
          double pixels = u_trunc(carry);
          u_number(state, "carry", carry - pixels);
          if (pixels && scroll_by(state, pixels)) {
            changed = 1;
          }
        }
      }
    }
    if (changed) {
      drag_action(state, "move", signal_value(state, "active"),
                  signal_value(state, "point"));
    }
    return zxv_boolean(changed);
  }
  return zxv_undefined();
}

zx_value ui_drag_gesture(zx_value options, zx_value default_scroll) {
  zx_value state = zxv_object(), result = zxv_object();
  u_set(state, "options", options);
  zx_value scroll = u_get(options, "scrollBy");
  u_set(state, "scrollBy", u_is_function(scroll) ? scroll : default_scroll);
  const char *names[] = {"active", "moving", "point"};
  zx_value values[] = {zxv_string(""), zxv_boolean(0), point(0, 0)};
  for (int i = 0; i < 3; i++) {
    zx_value signal = zxv_object();
    u_set(signal, "value", values[i]);
    u_set(state, names[i], signal);
    u_set(result, names[i], signal);
  }
  const char *numbers[] = {"lastY", "carry", "pressedAt", "lastFrame", "edgeAt"};
  for (int i = 0; i < 5; i++) {
    u_number(state, numbers[i], i >= 2 ? -1 : 0);
  }
  u_set(state, "origin", point(0, 0));
  u_set(state, "touch", zxv_boolean(0));
  u_set(state, "panning", zxv_boolean(0));
  const char *methods[] = {"start", "move", "release", "cancel", "click", "frame"};
  for (int i = 0; i < 6; i++) {
    u_set(result, methods[i], u_bind(drag_callback, state, i, 0));
  }
  return result;
}
