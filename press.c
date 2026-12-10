#include "native.h"

enum { PRESS_START, PRESS_MOVE, PRESS_RELEASE, PRESS_CANCEL, PRESS_CLICK, PRESS_FRAME };

static ZxValue active(UiScope *s, ZxValue state) {
  return u_get(s, u_get(s, state, "active"), "value");
}

static void cancel(UiScope *s, ZxValue state) {
  u_set(s, u_get(s, state, "active"), "value", u_text(s, ""));
}

static void action(UiScope *s, ZxValue state, const char *name, ZxValue id) {
  u_call(s, u_get(s, u_get(s, state, "options"), name), &id, 1);
}

static int move(UiScope *s, ZxValue state, ZxValue event) {
  double x = u_num(s, event, "clientX"), y = u_num(s, event, "clientY");
  double dx = x - u_num(s, state, "x"), dy = y - u_num(s, state, "y");
  if (dx * dx + dy * dy >= 36) {
    u_set(s, state, "moved", zx_boolean(1));
  }
  int changed = 0;
  if (zx_truth(u_get(s, state, "touch")) && zx_truth(u_get(s, state, "moved"))) {
    ZxValue pixels = zx_number(u_num(s, state, "lastY") - y);
    changed = zx_truth(u_call(s, u_get(s, state, "scrollBy"), &pixels, 1));
  }
  u_number(s, state, "lastY", y);
  return changed;
}

static UI_NATIVE(press_callback) {
  UI_SCOPE;
  UI_CONTEXT;
  ZxValue state = context, id = active(s, state);
  if (op == PRESS_CANCEL) {
    cancel(s, state);
  } else if (op == PRESS_START) {
    if (u_num(s, args[1], "button") != 0) {
      UI_RETURN(zx_void());
    }
    cancel(s, state);
    u_set(s, u_get(s, state, "active"), "value", args[0]);
    u_number(s, state, "x", u_num(s, args[1], "clientX"));
    u_number(s, state, "y", u_num(s, args[1], "clientY"));
    u_number(s, state, "lastY", u_num(s, args[1], "clientY"));
    u_number(s, state, "pressedAt", -1);
    u_set(s, state, "touch",
          zx_boolean(u_is(u_get(s, args[1], "pointerType"), "touch")));
    u_set(s, state, "moved", zx_boolean(0));
    u_set(s, state, "held", zx_boolean(0));
    u_set(s, state, "allowHold",
          zx_boolean(count < 3 || args[2].type == ZX_VOID || zx_truth(args[2])));
  } else if (op == PRESS_CLICK) {
    // Pointer taps were handled on release. A held gesture cannot fire twice.
    if (u_num(s, args[1], "detail") == 0) {
      action(s, state, "tap", args[0]);
    }
  } else if (!zx_truth(id)) {
    UI_RETURN(op == PRESS_MOVE || op == PRESS_FRAME ? zx_boolean(0) : zx_void());
  } else if (op == PRESS_MOVE || op == PRESS_RELEASE) {
    int changed = move(s, state, args[0]);
    if (op == PRESS_RELEASE) {
      int tap =
          !zx_truth(u_get(s, state, "moved")) && !zx_truth(u_get(s, state, "held"));
      cancel(s, state);
      if (tap) {
        action(s, state, "tap", id);
      }
    } else {
      UI_RETURN(changed ? zx_void() : zx_boolean(0));
    }
  } else if (op == PRESS_FRAME) {
    double time = args[0].number;
    if (u_num(s, state, "pressedAt") < 0) {
      u_number(s, state, "pressedAt", time);
    }
    if (zx_truth(u_get(s, state, "allowHold")) && !zx_truth(u_get(s, state, "moved")) &&
        !zx_truth(u_get(s, state, "held")) &&
        time - u_num(s, state, "pressedAt") >= 600) {
      u_set(s, state, "held", zx_boolean(1));
      action(s, state, "hold", id);
      UI_RETURN(zx_boolean(1));
    }
    UI_RETURN(zx_boolean(0));
  }
  UI_RETURN(zx_void());
}

static UI_NATIVE(press_gesture) {
  UI_SCOPE;
  ZxValue state = u_object(s), result = u_object(s), signal = u_object(s);
  u_set(s, signal, "value", u_text(s, ""));
  u_set(s, state, "active", signal);
  u_set(s, result, "active", signal);
  u_set(s, state, "options", args[0]);
  ZxValue scroll = u_get(s, args[0], "scrollBy");
  u_set(s, state, "scrollBy", scroll.type == ZX_FUNCTION ? scroll : args[1]);
  const char *methods[] = {"start", "move", "release", "cancel", "click", "frame"};
  for (int i = 0; i < 6; i++) {
    u_set(s, result, methods[i], u_bind(s, press_callback, state, i, 0));
  }
  UI_RETURN(result);
}

void ui_press_register(ZxRuntime *r) {
  zx_register_native(r, "ui.pressGesture", press_gesture);
}
