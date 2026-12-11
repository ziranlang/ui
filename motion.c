#include "components.h"

static double clamp(double offset, double maximum) {
  return u_max(0, u_min(u_max(0, floor(maximum)), floor(offset)));
}

zx_value ui_motion(void) {
  zx_value state = zxv_object();
  const char *numbers[] = {"offset", "target", "velocity", "sampledOffset"};
  for (size_t i = 0; i < 4; i++) {
    u_number(state, numbers[i], 0);
  }
  u_number(state, "sampledAt", -1);
  u_set(state, "phase", zxv_string("idle"));
  return state;
}

void ui_scroll_to(zx_value state, double offset, double maximum) {
  offset = clamp(offset, maximum);
  u_number(state, "offset", offset);
  u_number(state, "target", offset);
  u_number(state, "velocity", 0);
  u_set(state, "phase", zxv_string("idle"));
  u_number(state, "sampledAt", -1);
  u_number(state, "sampledOffset", offset);
}

static void glide(zx_value state, double elapsed) {
  double offset = u_num(state, "offset"), target = u_num(state, "target");
  double distance = target - offset, share = u_min(1, elapsed * 18 / 1000);
  if (distance != 0 && elapsed > 0) {
    double pixels = u_max(1, floor(fabs(distance) * share));
    offset += distance < 0 ? -pixels : pixels;
    u_number(state, "offset", offset);
  }
  if (offset == target) {
    u_set(state, "phase", zxv_string("idle"));
  }
}

void ui_scroll_glide(zx_value state, double delta, double maximum) {
  int active = u_is(u_get(state, "phase"), "glide");
  u_number(state, "target",
           clamp(u_num(state, active ? "target" : "offset") + delta, maximum));
  u_number(state, "velocity", 0);
  u_set(state, "phase", zxv_string("glide"));
  if (!active) {
    u_number(state, "sampledAt", -1);
    glide(state, 16);
  }
}

int ui_scroll_frame_changed(zx_value state, double time, double maximum) {
  double before = u_num(state, "offset");
  zx_value phase = u_get(state, "phase");
  u_number(state, "offset", clamp(before, maximum));
  u_number(state, "target", clamp(u_num(state, "target"), maximum));
  double sampled = u_num(state, "sampledAt");
  double gap = sampled < 0 ? 0 : u_max(0, time - sampled), elapsed = u_min(100, gap);
  if (u_is(phase, "drag") || u_is(phase, "release")) {
    double moved = u_num(state, "offset") - u_num(state, "sampledOffset");
    if (elapsed > 0 && (u_is(phase, "drag") || moved != 0)) {
      u_number(state, "velocity",
               moved * 1000 / elapsed * 0.7 + u_num(state, "velocity") * 0.3);
    }
    if (u_is(phase, "release")) {
      int fling = gap > 0 && gap < 100 && fabs(u_num(state, "velocity")) >= 150;
      u_set(state, "phase", zxv_string(fling ? "fling" : "idle"));
      if (!fling) {
        u_number(state, "velocity", 0);
      }
    }
  } else if (u_is(phase, "glide")) {
    glide(state, elapsed);
  } else if (u_is(phase, "fling") && elapsed > 0) {
    double velocity = u_num(state, "velocity");
    double pixels = floor(fabs(velocity) * elapsed / 1000);
    double next = u_num(state, "offset") + (velocity < 0 ? -pixels : pixels);
    u_number(state, "offset", clamp(next, maximum));
    velocity *= u_max(0, 1 - 3.5 * elapsed / 1000);
    if (next <= 0 || next >= maximum || fabs(velocity) < 20) {
      u_set(state, "phase", zxv_string("idle"));
      velocity = 0;
    }
    u_number(state, "velocity", velocity);
  }
  u_number(state, "sampledAt", time);
  u_number(state, "sampledOffset", u_num(state, "offset"));
  return u_num(state, "offset") != before || !zxv_equal(u_get(state, "phase"), phase);
}

void ui_scroll_begin(zx_value state, double maximum) {
  ui_scroll_to(state, u_num(state, "offset"), maximum);
  u_set(state, "phase", zxv_string("drag"));
}

void ui_scroll_drag(zx_value state, double offset, double maximum) {
  u_number(state, "offset", clamp(offset, maximum));
}

void ui_scroll_release(zx_value state) {
  u_set(state, "phase", zxv_string("release"));
}

zx_value ui_picker_state(void) {
  zx_value state = zxv_object(), scroll = zxv_array();
  u_push(scroll, ui_motion());
  u_push(scroll, ui_motion());
  u_set(state, "scroll", scroll);
  const char *numbers[] = {"column",      "anchor",   "pressY", "pressOffset",
                           "pressColumn", "pressRow", "grab"};
  const char *flags[] = {"open", "pressed", "dragged", "bar"};
  for (size_t i = 0; i < 7; i++) {
    u_number(state, numbers[i], 0);
  }
  for (size_t i = 0; i < 4; i++) {
    u_set(state, flags[i], zxv_boolean(0));
  }
  return state;
}

static zx_value clock_callback(zx_value capture, zx_value arguments) {
  zx_value context = u_at(capture, 0);
  int op = u_int(capture, 1);
  if (op == 0) {
    return u_get(context, "elapsed");
  }
  double time = u_at_number(arguments, 0);
  if (u_num(context, "start") < 0) {
    u_number(context, "start", time);
  }
  u_number(context, "elapsed", time - u_num(context, "start"));
  return zxv_undefined();
}

zx_value ui_animation_clock(void) {
  zx_value context = zxv_object(), result = zxv_object();
  u_number(context, "start", -1);
  u_number(context, "elapsed", 0);
  u_set(result, "elapsed", u_bind(clock_callback, context, 0, 0));
  u_set(result, "frame", u_bind(clock_callback, context, 1, 0));
  return result;
}

zx_value ui_grid_rows(zx_value items, zx_value column_count) {
  double columns = u_value_number(column_count);
  if (!u_is_finite(columns) || columns < 1 || floor(columns) != columns) {
    zxv_throw(zxv_string("ui.gridRows: columns must be a positive integer"));
  }
  zx_value rows = zxv_array();
  for (size_t i = 0; i < u_length(items);) {
    zx_value row = zxv_array();
    for (size_t j = 0; j < columns && i < u_length(items); j++, i++) {
      u_push(row, u_at(items, i));
    }
    u_push(rows, row);
  }
  return rows;
}

zx_value ui_scroll_frame(zx_value state, double time, double maximum) {
  return zxv_boolean(ui_scroll_frame_changed(state, time, maximum));
}
