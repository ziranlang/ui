#include "native.h"

static double clamp(double offset, double maximum) {
  return fmax(0, fmin(fmax(0, floor(maximum)), floor(offset)));
}

ZxValue ui_motion(UiScope *s) {
  ZxValue state = u_object(s);
  const char *numbers[] = {"offset", "target", "velocity", "sampledOffset"};
  for (size_t i = 0; i < 4; i++) {
    u_number(s, state, numbers[i], 0);
  }
  u_number(s, state, "sampledAt", -1);
  u_set(s, state, "phase", u_text(s, "idle"));
  return state;
}

void ui_scroll_to(UiScope *s, ZxValue state, double offset, double maximum) {
  offset = clamp(offset, maximum);
  u_number(s, state, "offset", offset);
  u_number(s, state, "target", offset);
  u_number(s, state, "velocity", 0);
  u_set(s, state, "phase", u_text(s, "idle"));
  u_number(s, state, "sampledAt", -1);
  u_number(s, state, "sampledOffset", offset);
}

static void glide(UiScope *s, ZxValue state, double elapsed) {
  double offset = u_num(s, state, "offset"), target = u_num(s, state, "target");
  double distance = target - offset, share = fmin(1, elapsed * 18 / 1000);
  if (distance != 0 && elapsed > 0) {
    double pixels = fmax(1, floor(fabs(distance) * share));
    offset += distance < 0 ? -pixels : pixels;
    u_number(s, state, "offset", offset);
  }
  if (offset == target) {
    u_set(s, state, "phase", u_text(s, "idle"));
  }
}

void ui_scroll_glide(UiScope *s, ZxValue state, double delta, double maximum) {
  int active = u_is(u_get(s, state, "phase"), "glide");
  u_number(s, state, "target",
           clamp(u_num(s, state, active ? "target" : "offset") + delta, maximum));
  u_number(s, state, "velocity", 0);
  u_set(s, state, "phase", u_text(s, "glide"));
  if (!active) {
    u_number(s, state, "sampledAt", -1);
    glide(s, state, 16);
  }
}

int ui_scroll_frame(UiScope *s, ZxValue state, double time, double maximum) {
  double before = u_num(s, state, "offset");
  ZxValue phase = u_get(s, state, "phase");
  u_number(s, state, "offset", clamp(before, maximum));
  u_number(s, state, "target", clamp(u_num(s, state, "target"), maximum));
  double sampled = u_num(s, state, "sampledAt");
  double gap = sampled < 0 ? 0 : fmax(0, time - sampled), elapsed = fmin(100, gap);
  if (u_is(phase, "drag") || u_is(phase, "release")) {
    double moved = u_num(s, state, "offset") - u_num(s, state, "sampledOffset");
    if (elapsed > 0 && (u_is(phase, "drag") || moved != 0)) {
      u_number(s, state, "velocity",
               moved * 1000 / elapsed * 0.7 + u_num(s, state, "velocity") * 0.3);
    }
    if (u_is(phase, "release")) {
      int fling = gap > 0 && gap < 100 && fabs(u_num(s, state, "velocity")) >= 150;
      u_set(s, state, "phase", u_text(s, fling ? "fling" : "idle"));
      if (!fling) {
        u_number(s, state, "velocity", 0);
      }
    }
  } else if (u_is(phase, "glide")) {
    glide(s, state, elapsed);
  } else if (u_is(phase, "fling") && elapsed > 0) {
    double velocity = u_num(s, state, "velocity");
    double pixels = floor(fabs(velocity) * elapsed / 1000);
    double next = u_num(s, state, "offset") + (velocity < 0 ? -pixels : pixels);
    u_number(s, state, "offset", clamp(next, maximum));
    velocity *= fmax(0, 1 - 3.5 * elapsed / 1000);
    if (next <= 0 || next >= maximum || fabs(velocity) < 20) {
      u_set(s, state, "phase", u_text(s, "idle"));
      velocity = 0;
    }
    u_number(s, state, "velocity", velocity);
  }
  u_number(s, state, "sampledAt", time);
  u_number(s, state, "sampledOffset", u_num(s, state, "offset"));
  char *old_phase = zx_to_utf8(s->runtime, phase);
  int changed =
      u_num(s, state, "offset") != before || !u_is(u_get(s, state, "phase"), old_phase);
  free(old_phase);
  return changed;
}

static ZxValue motion_native(ZxRuntime *r, ZxValue self, const ZxValue *args,
                             size_t count, int op) {
  UI_SCOPE;
  if (op == 0) {
    UI_RETURN(ui_motion(s));
  }
  ZxValue state = args[0];
  if (op == 1 || op == 4) {
    if (op == 1) {
      ui_scroll_to(s, state, args[1].number, args[2].number);
    } else {
      u_number(s, state, "offset", clamp(args[1].number, args[2].number));
    }
  } else if (op == 2) {
    ui_scroll_glide(s, state, args[1].number, args[2].number);
  } else if (op == 3) {
    ui_scroll_to(s, state, u_num(s, state, "offset"), args[1].number);
    u_set(s, state, "phase", u_text(s, "drag"));
  } else if (op == 5) {
    u_set(s, state, "phase", u_text(s, "release"));
  } else if (op == 6) {
    UI_RETURN(zx_boolean(ui_scroll_frame(s, state, args[1].number, args[2].number)));
  }
  UI_RETURN(zx_void());
}

static UI_NATIVE(picker_state) {
  UI_SCOPE;
  ZxValue state = u_object(s), scroll = u_array(s);
  u_push(s, scroll, ui_motion(s));
  u_push(s, scroll, ui_motion(s));
  u_set(s, state, "scroll", scroll);
  const char *numbers[] = {"column",      "anchor",   "pressY", "pressOffset",
                           "pressColumn", "pressRow", "grab"};
  const char *flags[] = {"open", "pressed", "dragged", "bar"};
  for (size_t i = 0; i < 7; i++) {
    u_number(s, state, numbers[i], 0);
  }
  for (size_t i = 0; i < 4; i++) {
    u_set(s, state, flags[i], zx_boolean(0));
  }
  UI_RETURN(state);
}

static UI_NATIVE(clock_callback) {
  UI_SCOPE;
  UI_CONTEXT;
  if (op == 0) {
    UI_RETURN(u_get(s, context, "elapsed"));
  }
  double time = args[0].number;
  if (u_num(s, context, "start") < 0) {
    u_number(s, context, "start", time);
  }
  u_number(s, context, "elapsed", time - u_num(s, context, "start"));
  UI_RETURN(zx_void());
}

static UI_NATIVE(animation_clock) {
  UI_SCOPE;
  ZxValue context = u_object(s), result = u_object(s);
  u_number(s, context, "start", -1);
  u_number(s, context, "elapsed", 0);
  u_set(s, result, "elapsed", u_bind(s, clock_callback, context, 0, 0));
  u_set(s, result, "frame", u_bind(s, clock_callback, context, 1, 0));
  UI_RETURN(result);
}

static UI_NATIVE(grid_rows) {
  UI_SCOPE;
  double columns = args[1].number;
  if (!isfinite(columns) || columns < 1 || floor(columns) != columns) {
    zx_error("ui.gridRows: columns must be a positive integer");
  }
  ZxValue rows = u_array(s), items = args[0];
  for (size_t i = 0; i < u_length(items);) {
    ZxValue row = u_array(s);
    for (size_t j = 0; j < columns && i < u_length(items); j++, i++) {
      u_push(s, row, u_at(s, items, i));
    }
    u_push(s, rows, row);
  }
  UI_RETURN(rows);
}

static UI_NATIVE(native_scrollMotion) {
  return motion_native(r, self, args, count, 0);
}

static UI_NATIVE(native_scrollTo) {
  return motion_native(r, self, args, count, 1);
}

static UI_NATIVE(native_scrollGlide) {
  return motion_native(r, self, args, count, 2);
}

static UI_NATIVE(native_scrollBegin) {
  return motion_native(r, self, args, count, 3);
}

static UI_NATIVE(native_scrollDrag) {
  return motion_native(r, self, args, count, 4);
}

static UI_NATIVE(native_scrollRelease) {
  return motion_native(r, self, args, count, 5);
}

static UI_NATIVE(native_scrollFrame) {
  return motion_native(r, self, args, count, 6);
}

void ui_motion_register(ZxRuntime *r) {
  zx_register_native(r, "ui.scrollMotion", native_scrollMotion);
  zx_register_native(r, "ui.scrollTo", native_scrollTo);
  zx_register_native(r, "ui.scrollGlide", native_scrollGlide);
  zx_register_native(r, "ui.scrollBegin", native_scrollBegin);
  zx_register_native(r, "ui.scrollDrag", native_scrollDrag);
  zx_register_native(r, "ui.scrollRelease", native_scrollRelease);
  zx_register_native(r, "ui.scrollFrame", native_scrollFrame);
  zx_register_native(r, "ui.timePickerState", picker_state);
  zx_register_native(r, "ui.animationClock", animation_clock);
  zx_register_native(r, "ui.gridRows", grid_rows);
}
