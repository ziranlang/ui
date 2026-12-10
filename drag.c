#include "native.h"

enum { DRAG_START, DRAG_MOVE, DRAG_RELEASE, DRAG_CANCEL, DRAG_CLICK, DRAG_FRAME };

static ZxValue signal_value(UiScope *s, ZxValue context, const char *key) {
  return u_get(s, u_get(s, context, key), "value");
}

static void set_signal(UiScope *s, ZxValue context, const char *key, ZxValue value) {
  u_set(s, u_get(s, context, key), "value", value);
}

static void cancel(UiScope *s, ZxValue state) {
  set_signal(s, state, "active", u_text(s, ""));
  set_signal(s, state, "moving", zx_boolean(0));
  u_set(s, state, "panning", zx_boolean(0));
  u_number(s, state, "edgeAt", -1);
  u_number(s, state, "carry", 0);
}

static ZxValue point(UiScope *s, double x, double y) {
  ZxValue result = u_object(s);
  u_number(s, result, "x", x);
  u_number(s, result, "y", y);
  return result;
}

static ZxValue drag_action(UiScope *s, ZxValue state, const char *action, ZxValue id,
                           ZxValue at) {
  ZxValue args[] = {id, at};
  return u_call(s, u_get(s, u_get(s, state, "options"), action), args,
                !strcmp(action, "tap") ? 1 : 2);
}

static int scroll_by(UiScope *s, ZxValue state, double pixels) {
  ZxValue arg = zx_number(pixels);
  return zx_truth(u_call(s, u_get(s, state, "scrollBy"), &arg, 1));
}

static void move(UiScope *s, ZxValue state, ZxValue event) {
  ZxValue at = point(s, u_num(s, event, "clientX"), u_num(s, event, "clientY"));
  set_signal(s, state, "point", at);
  ZxValue origin = u_get(s, state, "origin");
  double dx = u_num(s, at, "x") - u_num(s, origin, "x"),
         dy = u_num(s, at, "y") - u_num(s, origin, "y");
  if (!zx_truth(signal_value(s, state, "moving")) && dx * dx + dy * dy >= 36) {
    if (zx_truth(u_get(s, state, "touch"))) {
      u_set(s, state, "panning", zx_boolean(1));
    } else {
      set_signal(s, state, "moving", zx_boolean(1));
    }
  }
  if (zx_truth(u_get(s, state, "panning"))) {
    scroll_by(s, state, floor(u_num(s, state, "lastY") - u_num(s, at, "y") + 0.5));
  }
  u_number(s, state, "lastY", u_num(s, at, "y"));
  if (zx_truth(signal_value(s, state, "moving"))) {
    drag_action(s, state, "move", signal_value(s, state, "active"), at);
  }
}

static UI_NATIVE(drag_callback) {
  UI_SCOPE;
  UI_CONTEXT;
  ZxValue state = context, active = signal_value(s, state, "active");
  if (op == DRAG_CANCEL) {
    cancel(s, state);
  } else if (op == DRAG_START) {
    ZxValue event = args[1];
    if (u_num(s, event, "button") != 0) {
      UI_RETURN(zx_void());
    }
    cancel(s, state);
    set_signal(s, state, "active", args[0]);
    u_set(s, state, "touch", zx_boolean(u_is(u_get(s, event, "pointerType"), "touch")));
    ZxValue at = point(s, u_num(s, event, "clientX"), u_num(s, event, "clientY"));
    u_set(s, state, "origin", at);
    set_signal(s, state, "point", at);
    u_number(s, state, "lastY", u_num(s, at, "y"));
    u_number(s, state, "pressedAt", -1);
    u_number(s, state, "lastFrame", -1);
  } else if (op == DRAG_CLICK) {
    if (u_num(s, args[1], "detail") == 0) {
      drag_action(s, state, "tap", args[0], zx_void());
    }
  } else if (!zx_truth(active)) {
    UI_RETURN(op == DRAG_MOVE || op == DRAG_FRAME ? zx_boolean(0) : zx_void());
  } else if (op == DRAG_MOVE || op == DRAG_RELEASE) {
    move(s, state, args[0]);
    if (op == DRAG_RELEASE) {
      int dragged = zx_truth(signal_value(s, state, "moving")),
          panning = zx_truth(u_get(s, state, "panning"));
      ZxValue at = signal_value(s, state, "point");
      cancel(s, state);
      if (dragged || !panning) {
        drag_action(s, state, dragged ? "drop" : "tap", active, at);
      }
    }
  } else if (op == DRAG_FRAME) {
    double time = args[0].number;
    if (u_num(s, state, "pressedAt") < 0) {
      u_number(s, state, "pressedAt", time);
    }
    double last = u_num(s, state, "lastFrame"),
           elapsed = last < 0 ? 0 : fmax(0, fmin(100, time - last));
    u_number(s, state, "lastFrame", time);
    int changed = 0;
    if (zx_truth(u_get(s, state, "touch")) && !zx_truth(u_get(s, state, "panning")) &&
        !zx_truth(signal_value(s, state, "moving")) &&
        time - u_num(s, state, "pressedAt") >= 600) {
      set_signal(s, state, "moving", zx_boolean(1));
      changed = 1;
    }
    if (!zx_truth(signal_value(s, state, "moving"))) {
      UI_RETURN(zx_boolean(0));
    }
    ZxValue edge_fn = u_get(s, u_get(s, state, "options"), "edge");
    if (zx_truth(edge_fn)) {
      ZxValue edge = u_eval(s, edge_fn);
      double y = u_num(s, signal_value(s, state, "point"), "y");
      double top = u_num(s, edge, "top"), bottom = u_num(s, edge, "bottom");
      double depth = fmax(-2, fmin(2, y < top + 48      ? (y - top - 48) / 48
                                      : y > bottom - 48 ? (y - bottom + 48) / 48
                                                        : 0));
      if (depth == 0) {
        u_number(s, state, "edgeAt", -1);
        u_number(s, state, "carry", 0);
      } else {
        if (u_num(s, state, "edgeAt") < 0) {
          u_number(s, state, "edgeAt", time);
        }
        if (time - u_num(s, state, "edgeAt") >= 150) {
          double carry = u_num(s, state, "carry") + 700 * depth * elapsed / 1000;
          double pixels = trunc(carry);
          u_number(s, state, "carry", carry - pixels);
          if (pixels && scroll_by(s, state, pixels)) {
            changed = 1;
          }
        }
      }
    }
    if (changed) {
      drag_action(s, state, "move", signal_value(s, state, "active"),
                  signal_value(s, state, "point"));
    }
    UI_RETURN(zx_boolean(changed));
  }
  UI_RETURN(zx_void());
}

static UI_NATIVE(drag_gesture) {
  UI_SCOPE;
  ZxValue state = u_object(s), result = u_object(s);
  u_set(s, state, "options", args[0]);
  ZxValue scroll = u_get(s, args[0], "scrollBy");
  u_set(s, state, "scrollBy", scroll.type == ZX_FUNCTION ? scroll : args[1]);
  const char *names[] = {"active", "moving", "point"};
  ZxValue values[] = {u_text(s, ""), zx_boolean(0), point(s, 0, 0)};
  for (int i = 0; i < 3; i++) {
    ZxValue signal = u_object(s);
    u_set(s, signal, "value", values[i]);
    u_set(s, state, names[i], signal);
    u_set(s, result, names[i], signal);
  }
  const char *numbers[] = {"lastY", "carry", "pressedAt", "lastFrame", "edgeAt"};
  for (int i = 0; i < 5; i++) {
    u_number(s, state, numbers[i], i >= 2 ? -1 : 0);
  }
  u_set(s, state, "origin", point(s, 0, 0));
  u_set(s, state, "touch", zx_boolean(0));
  u_set(s, state, "panning", zx_boolean(0));
  const char *methods[] = {"start", "move", "release", "cancel", "click", "frame"};
  for (int i = 0; i < 6; i++) {
    u_set(s, result, methods[i], u_bind(s, drag_callback, state, i, 0));
  }
  UI_RETURN(result);
}

void ui_drag_register(ZxRuntime *r) {
  zx_register_native(r, "ui.dragGesture", drag_gesture);
}
