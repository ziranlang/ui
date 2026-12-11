#include "components.h"

enum { PRESS_START, PRESS_MOVE, PRESS_RELEASE, PRESS_CANCEL, PRESS_CLICK, PRESS_FRAME };

static zx_value active(zx_value state) {
  return u_get(u_get(state, "active"), "value");
}

static void cancel(zx_value state) {
  u_set(u_get(state, "active"), "value", zxv_string(""));
}

static void action(zx_value state, const char *name, zx_value id) {
  zxv_call1(u_get(u_get(state, "options"), name), id);
}

static int move(zx_value state, zx_value event) {
  double x = u_num(event, "clientX"), y = u_num(event, "clientY");
  double dx = x - u_num(state, "x"), dy = y - u_num(state, "y");
  if (dx * dx + dy * dy >= 36) {
    u_set(state, "moved", zxv_boolean(1));
  }
  int changed = 0;
  if (zxv_truth(u_get(state, "touch")) && zxv_truth(u_get(state, "moved"))) {
    zx_value pixels = zxv_number(u_num(state, "lastY") - y);
    changed = zxv_truth(zxv_call1(u_get(state, "scrollBy"), pixels));
  }
  u_number(state, "lastY", y);
  return changed;
}

static zx_value press_callback(zx_value capture, zx_value arguments) {
  zx_value context = u_at(capture, 0);
  int op = u_int(capture, 1);
  zx_value state = context, id = active(state);
  if (op == PRESS_CANCEL) {
    cancel(state);
  } else if (op == PRESS_START) {
    if (u_num(u_at(arguments, 1), "button") != 0) {
      return zxv_undefined();
    }
    cancel(state);
    u_set(u_get(state, "active"), "value", u_at(arguments, 0));
    u_number(state, "x", u_num(u_at(arguments, 1), "clientX"));
    u_number(state, "y", u_num(u_at(arguments, 1), "clientY"));
    u_number(state, "lastY", u_num(u_at(arguments, 1), "clientY"));
    u_number(state, "pressedAt", -1);
    u_set(state, "touch",
          zxv_boolean(u_is(u_get(u_at(arguments, 1), "pointerType"), "touch")));
    u_set(state, "moved", zxv_boolean(0));
    u_set(state, "held", zxv_boolean(0));
    u_set(state, "allowHold",
          zxv_boolean(u_length(arguments) < 3 || u_is_undefined(u_at(arguments, 2)) ||
                      zxv_truth(u_at(arguments, 2))));
  } else if (op == PRESS_CLICK) {
    // Pointer taps were handled on release. A held gesture cannot fire twice.
    if (u_num(u_at(arguments, 1), "detail") == 0) {
      action(state, "tap", u_at(arguments, 0));
    }
  } else if (!zxv_truth(id)) {
    return op == PRESS_MOVE || op == PRESS_FRAME ? zxv_boolean(0) : zxv_undefined();
  } else if (op == PRESS_MOVE || op == PRESS_RELEASE) {
    int changed = move(state, u_at(arguments, 0));
    if (op == PRESS_RELEASE) {
      int tap = !zxv_truth(u_get(state, "moved")) && !zxv_truth(u_get(state, "held"));
      cancel(state);
      if (tap) {
        action(state, "tap", id);
      }
    } else {
      return changed ? zxv_undefined() : zxv_boolean(0);
    }
  } else if (op == PRESS_FRAME) {
    double time = u_at_number(arguments, 0);
    if (u_num(state, "pressedAt") < 0) {
      u_number(state, "pressedAt", time);
    }
    if (zxv_truth(u_get(state, "allowHold")) && !zxv_truth(u_get(state, "moved")) &&
        !zxv_truth(u_get(state, "held")) && time - u_num(state, "pressedAt") >= 600) {
      u_set(state, "held", zxv_boolean(1));
      action(state, "hold", id);
      return zxv_boolean(1);
    }
    return zxv_boolean(0);
  }
  return zxv_undefined();
}

zx_value ui_press_gesture(zx_value options, zx_value default_scroll) {
  zx_value state = zxv_object(), result = zxv_object(), signal = zxv_object();
  u_set(signal, "value", zxv_string(""));
  u_set(state, "active", signal);
  u_set(result, "active", signal);
  u_set(state, "options", options);
  zx_value scroll = u_get(options, "scrollBy");
  u_set(state, "scrollBy", u_is_function(scroll) ? scroll : default_scroll);
  const char *methods[] = {"start", "move", "release", "cancel", "click", "frame"};
  for (int i = 0; i < 6; i++) {
    u_set(result, methods[i], u_bind(press_callback, state, i, 0));
  }
  return result;
}
