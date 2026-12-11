#include "components.h"

enum {
  TP_DISABLED,
  TP_LABEL,
  TP_EXPANDED,
  TP_TEXT,
  TP_TOGGLE,
  TP_KEYS,
  TP_OPEN,
  TP_CLOSE,
  TP_WIDTH,
  TP_ROWS_HEIGHT,
  TP_ROW_MARGIN,
  TP_ROW_HIDDEN,
  TP_ROW_CLASS,
  TP_ROW_SELECTED,
  TP_ROW_DOWN,
  TP_MOVE,
  TP_RELEASE,
  TP_CANCEL,
  TP_ROW_CLICK,
  TP_ROW_TEXT,
  TP_WHEEL,
  TP_BAR_MAX,
  TP_BAR_VALUE,
  TP_BAR_DOWN,
  TP_THUMB,
  TP_ACTIONS,
  TP_CLEAR,
  TP_NOW,
  TP_DONE,
  TP_MOVING,
  TP_FRAME,
  TP_COLUMN_LABEL,
  TP_CLEAR_LABEL,
  TP_NOW_LABEL,
  TP_DONE_LABEL
};

static zx_value props(zx_value context) {
  return u_get(context, "props");
}

static zx_value state(zx_value context) {
  return u_read(props(context), "state");
}

static double value(zx_value context) {
  return u_num(props(context), "value");
}

static double policy(zx_value context, const char *name, const zx_value *args,
                     size_t count) {
  return u_value_number(u_call(u_get(u_get(context, "policy"), name), args, count));
}

static double clamp_time(zx_value context, double minutes) {
  zx_value arg = zxv_number(minutes);
  return policy(context, "pickerClamp", &arg, 1);
}

static double part(zx_value context, double minutes, int column) {
  zx_value args[] = {zxv_number(minutes), zxv_number(column)};
  return policy(context, "pickerPart", args, 2);
}

static int disabled(zx_value context) {
  return zxv_truth(u_read(props(context), "disabled"));
}

static int column_count(int column) {
  return column == 0 ? 24 : 60;
}

static double rows(zx_value context) {
  zx_value view = zxv_viewport(), field = zxv_bounds(u_get(props(context), "id"));
  double height = u_num(view, "height");
  double room = zxv_truth(field)
                    ? u_max(u_num(field, "y") - 4,
                            height - u_num(field, "y") - u_num(field, "height") - 4)
                    : height;
  return u_max(1, u_min(5, floor((room - 68) / 36)));
}

static double maximum(zx_value context, int column) {
  return (column_count(column) - rows(context)) * 36;
}

static zx_value motion(zx_value context, int column) {
  return u_at(u_get(state(context), "scroll"), column);
}

static double position(zx_value context, int column) {
  return u_max(
      0, u_min(maximum(context, column), u_num(motion(context, column), "offset")));
}

static double first(zx_value context, int column) {
  return floor(position(context, column) / 36);
}

static double partial(zx_value context, int column) {
  return fmod(position(context, column), 36);
}

static void scroll(zx_value context, int column, double offset) {
  ui_scroll_to(motion(context, column), offset, maximum(context, column));
}

static void stop(zx_value context) {
  u_set(state(context), "pressed", zxv_boolean(0));
  for (int column = 0; column < 2; column++) {
    scroll(context, column, position(context, column));
  }
}

static void reveal(zx_value context, int column, int center) {
  double minutes = value(context);
  double row =
      part(context, minutes < 0 ? u_num(state(context), "anchor") : minutes, column);
  double visible = rows(context), offset = position(context, column);
  if (center) {
    zx_value args[] = {zxv_number(row), zxv_number(visible),
                       zxv_number(column_count(column))};
    scroll(context, column, policy(context, "pickerOffset", args, 3));
  } else if (row * 36 < offset) {
    scroll(context, column, row * 36);
  } else if ((row + 1) * 36 > offset + visible * 36) {
    scroll(context, column, (row - visible + 1) * 36);
  }
}

static void show(zx_value context) {
  if (disabled(context)) {
    return;
  }
  stop(context);
  zx_value current = state(context);
  u_number(current, "anchor",
           u_max(0, clamp_time(context, u_num(props(context), "now"))));
  u_number(current, "column", 0);
  u_set(current, "open", zxv_boolean(1));
  reveal(context, 0, 1);
  reveal(context, 1, 1);
}

static void close_picker(zx_value context) {
  stop(context);
  u_set(state(context), "open", zxv_boolean(0));
  zxv_focus(u_get(props(context), "id"));
}

static void change(zx_value context, double minutes) {
  zx_value arg = zxv_number(minutes);
  zxv_call1(u_get(props(context), "onChange"), arg);
}

static void pick(zx_value context, int column, double row) {
  stop(context);
  zx_value args[] = {zxv_number(value(context)), zxv_number(column), zxv_number(row)};
  change(context, policy(context, "pickerPick", args, 3));
  u_number(state(context), "column", 1);
}

static zx_value bar_id(zx_value context, int column) {
  return u_number_suffix(u_suffix(u_get(props(context), "id"), "-bar-"), column, "");
}

static void begin(zx_value context, int column, double row, zx_value event, int bar) {
  if (u_num(event, "button") != 0) {
    return;
  }
  zx_value current = state(context);
  u_number(current, "pressColumn", column);
  u_number(current, "pressRow", row);
  double y = u_num(event, "clientY");
  u_number(current, "pressY", y);
  u_number(current, "pressOffset", position(context, column));
  u_set(current, "dragged", zxv_boolean(0));
  u_set(current, "bar", zxv_boolean(bar));
  u_number(current, "column", column);
  stop(context);
  u_set(current, "pressed", zxv_boolean(1));
  if (!bar) {
    zx_value scroll_state = motion(context, column);
    ui_scroll_to(scroll_state, u_num(scroll_state, "offset"), maximum(context, column));
    u_set(scroll_state, "phase", zxv_string("drag"));
  } else {
    zx_value box = zxv_bounds(bar_id(context, column));
    double visible = rows(context), height = visible * 36;
    double thumb = u_max(16, height * visible / column_count(column));
    double top = zxv_truth(box) ? u_num(box, "y") : 0;
    double start =
        top + position(context, column) / maximum(context, column) * (height - thumb);
    double grab = y >= start && y < start + thumb ? y - start : thumb / 2;
    u_number(current, "grab", grab);
    scroll(context, column,
           (y - top - grab) / (height - thumb) * maximum(context, column));
  }
}

static int move(zx_value context, zx_value event) {
  zx_value current = state(context);
  if (!zxv_truth(u_get(current, "pressed"))) {
    return 0;
  }
  double delta = u_num(event, "clientY") - u_num(current, "pressY");
  if (fabs(delta) >= 6) {
    u_set(current, "dragged", zxv_boolean(1));
  }
  int column = (int)u_num(current, "pressColumn");
  if (zxv_truth(u_get(current, "bar"))) {
    zx_value box = zxv_bounds(bar_id(context, column));
    double visible = rows(context), height = visible * 36;
    double thumb = u_max(16, height * visible / column_count(column));
    if (zxv_truth(box)) {
      scroll(context, column,
             (u_num(event, "clientY") - u_num(box, "y") - u_num(current, "grab")) /
                 (height - thumb) * maximum(context, column));
    }
  } else if (zxv_truth(u_get(current, "dragged"))) {
    zx_value scroll_state = motion(context, column);
    double offset = u_num(current, "pressOffset") - delta;
    u_number(scroll_state, "offset",
             u_max(0, u_min(u_max(0, floor(maximum(context, column))), floor(offset))));
  }
  return 1;
}

static int keys(zx_value context, zx_value event) {
  if (disabled(context) || zxv_truth(u_get(event, "ctrlKey")) ||
      zxv_truth(u_get(event, "altKey"))) {
    return 0;
  }
  zx_value key = u_get(event, "key"), current = state(context);
  int up = u_is(key, "ArrowUp"), down = u_is(key, "ArrowDown");
  if (!zxv_truth(u_get(current, "open"))) {
    if (!up && !down) {
      return 0;
    }
    show(context);
    return 1;
  }
  if (u_is(key, "Tab")) {
    stop(context);
    u_set(current, "open", zxv_boolean(0));
    return 0;
  }
  if (u_is(key, "Escape") || u_is(key, "Enter")) {
    close_picker(context);
    return 1;
  }
  if (u_is(key, "ArrowLeft") || u_is(key, "ArrowRight")) {
    u_number(current, "column", u_is(key, "ArrowLeft") ? 0 : 1);
    return 1;
  }
  if (!up && !down) {
    return 0;
  }
  stop(context);
  int column = (int)u_num(current, "column");
  zx_value args[] = {zxv_number(value(context)), u_get(current, "anchor"),
                     zxv_number(column), zxv_number(up ? -1 : 1)};
  change(context, policy(context, "pickerStep", args, 4));
  reveal(context, column, 0);
  return 1;
}

static int moving(zx_value context) {
  return !u_is(u_get(motion(context, 0), "phase"), "idle") ||
         !u_is(u_get(motion(context, 1), "phase"), "idle");
}

static zx_value picker_binding(zx_value capture, zx_value arguments) {
  zx_value context = u_at(capture, 0);
  int op = u_int(capture, 1);
  int index = u_int(capture, 2);
  zx_value p = props(context), current = state(context),
           event = u_length(arguments) ? u_at(arguments, 0) : zxv_undefined();
  int column = index / 8, slot = index % 8;
  switch (op) {
  case TP_DISABLED:
    return zxv_boolean(disabled(context));
  case TP_LABEL:
    return u_read(p, "label");
  case TP_EXPANDED:
    return u_get(current, "open");
  case TP_TEXT: {
    zx_value minutes = zxv_number(clamp_time(context, value(context)));
    zx_value text = zxv_call1(u_get(u_get(context, "policy"), "clockText"), minutes);
    if (!zxv_truth(text)) {
      zx_value placeholder = u_get(p, "placeholder");
      text = zxv_truth(placeholder) ? u_eval(placeholder) : zxv_string("--:--");
    }
    return text;
  }
  case TP_TOGGLE:
    if (zxv_truth(u_get(current, "open"))) {
      close_picker(context);
    } else {
      show(context);
    }
    break;
  case TP_KEYS:
    return zxv_boolean(keys(context, event));
  case TP_OPEN:
    return zxv_boolean(zxv_truth(u_get(current, "open")) && !disabled(context));
  case TP_CLOSE:
  case TP_DONE:
    close_picker(context);
    break;
  case TP_WIDTH:
    return zxv_number(u_min(240, u_num(zxv_viewport(), "width") - 16));
  case TP_ROWS_HEIGHT:
    return zxv_number(rows(context) * 36);
  case TP_ROW_MARGIN:
    return u_pixels("margin-top:", -partial(context, column), "px");
  case TP_ROW_HIDDEN:
    return zxv_boolean(slot >= rows(context) + (partial(context, column) > 0 ? 1 : 0) ||
                       first(context, column) + slot >= column_count(column));
  case TP_ROW_CLASS:
    return zxv_string(u_num(current, "column") == column
                          ? "ziran-time-row ziran-time-column-active"
                          : "ziran-time-row ");
  case TP_ROW_SELECTED:
    return zxv_boolean(part(context, value(context), column) ==
                       first(context, column) + slot);
  case TP_ROW_DOWN:
    begin(context, column, first(context, column) + slot, event, 0);
    break;
  case TP_MOVE:
    return move(context, event) ? zxv_undefined() : zxv_boolean(0);
  case TP_RELEASE:
    if (zxv_truth(u_get(current, "pressed"))) {
      move(context, event);
      u_set(current, "pressed", zxv_boolean(0));
      int col = (int)u_num(current, "pressColumn");
      if (!zxv_truth(u_get(current, "dragged")) && !zxv_truth(u_get(current, "bar"))) {
        pick(context, col, u_num(current, "pressRow"));
      } else if (!zxv_truth(u_get(current, "bar"))) {
        u_set(motion(context, col), "phase", zxv_string("release"));
      }
    }
    break;
  case TP_CANCEL:
    stop(context);
    u_set(current, "dragged", zxv_boolean(1));
    break;
  case TP_ROW_CLICK:
    if (u_num(event, "detail") == 0) {
      pick(context, column, first(context, column) + slot);
    }
    break;
  case TP_ROW_TEXT: {
    double row = first(context, column) + slot;
    if (row >= column_count(column)) {
      return zxv_string("");
    }
    return u_pixels(row < 10 ? "0" : "", row, "");
  }
  case TP_WHEEL: {
    double delta = u_num(event, "deltaY"), mode = u_num(event, "deltaMode");
    if (delta == 0) {
      return zxv_boolean(0);
    }
    double pixels = delta * (mode == 1 ? 36 : mode == 2 ? rows(context) * 36 : 1);
    ui_scroll_glide(motion(context, column), pixels, maximum(context, column));
    return zxv_boolean(1);
  }
  case TP_BAR_MAX:
    return zxv_number(maximum(context, column));
  case TP_BAR_VALUE:
    return zxv_number(position(context, column));
  case TP_BAR_DOWN:
    begin(context, column, 0, event, 1);
    break;
  case TP_THUMB: {
    double visible = rows(context), height = visible * 36,
           thumb = u_max(16, height * visible / column_count(column));
    zx_value text = u_pixels("height:", thumb, "px;margin-top:");
    zx_value offset = u_pixels(
        "", position(context, column) / maximum(context, column) * (height - thumb),
        "px");
    return zxv_concat(text, offset);
  }
  case TP_ACTIONS:
    return zxv_boolean(u_num(zxv_viewport(), "height") >= 104);
  case TP_CLEAR:
    change(context, -1);
    close_picker(context);
    break;
  case TP_NOW:
    change(context, u_max(0, clamp_time(context, u_num(p, "now"))));
    reveal(context, 0, 1);
    reveal(context, 1, 1);
    break;
  case TP_MOVING:
    return zxv_boolean(moving(context));
  case TP_FRAME: {
    int changed = 0;
    for (int col = 0; col < 2; col++) {
      zx_value scroll_state = motion(context, col);
      if (!u_is(u_get(scroll_state, "phase"), "idle") &&
          ui_scroll_frame_changed(scroll_state, u_value_number(event),
                                  maximum(context, col))) {
        changed = 1;
      }
    }
    return zxv_boolean(changed);
  }
  case TP_COLUMN_LABEL:
    return u_read(p, column == 0 ? "hourLabel" : "minuteLabel");
  case TP_CLEAR_LABEL:
  case TP_NOW_LABEL:
  case TP_DONE_LABEL: {
    const char *name = op == TP_CLEAR_LABEL ? "clearLabel"
                       : op == TP_NOW_LABEL ? "nowLabel"
                                            : "doneLabel";
    zx_value label = u_get(p, name);
    return zxv_truth(label) ? u_eval(label) : zxv_string("");
  }
  }
  return zxv_undefined();
}

static void bind_attr(zx_value node, const char *key, zx_value context, int op,
                      int index) {
  u_attr(node, key, u_bind(picker_binding, context, op, index));
}

static void pointer_events(zx_value node, zx_value context, int down, int index) {
  bind_attr(node, "onPointerDown", context, down, index);
  bind_attr(node, "onPointerMove", context, TP_MOVE, 0);
  bind_attr(node, "onPointerUp", context, TP_RELEASE, 0);
  bind_attr(node, "onPointerCancel", context, TP_CANCEL, 0);
  bind_attr(node, "onKeyDown", context, TP_KEYS, 0);
}

zx_value ui_time_picker(zx_value p, zx_value policy_functions) {
  zx_value context = zxv_object(), id = u_get(p, "id");
  u_set(context, "props", p);
  u_set(context, "policy", policy_functions);
  zx_value field =
      u_node("button", "ziran-time-field", u_bind(picker_binding, context, TP_TEXT, 0));
  u_attr(field, "id", id);
  u_attr(field, "type", zxv_string("button"));
  u_attr(field, "role", zxv_string("combobox"));
  u_attr(field, "aria-haspopup", zxv_string("dialog"));
  u_attr(field, "aria-controls", u_suffix(id, "-popup"));
  bind_attr(field, "aria-label", context, TP_LABEL, 0);
  bind_attr(field, "aria-expanded", context, TP_EXPANDED, 0);
  bind_attr(field, "disabled", context, TP_DISABLED, 0);
  bind_attr(field, "onClick", context, TP_TOGGLE, 0);
  bind_attr(field, "onKeyDown", context, TP_KEYS, 0);
  zx_value columns = zxv_array();
  for (int col = 0; col < 2; col++) {
    zx_value buttons = zxv_array();
    for (int slot = 0; slot < 6; slot++) {
      int index = col * 8 + slot;
      zx_value row =
          u_node("button", "", u_bind(picker_binding, context, TP_ROW_TEXT, index));
      zx_value row_prefix = u_number_suffix(u_suffix(id, "-row-"), col, "-");
      u_attr(row, "id", u_number_suffix(row_prefix, slot, ""));
      u_attr(row, "type", zxv_string("button"));
      u_attr(row, "role", zxv_string("option"));
      u_attr(row, "tabIndex", zxv_number(-1));
      u_attr(row, "key", u_pixels("", slot, ""));
      bind_attr(row, "aria-hidden", context, TP_ROW_HIDDEN, index);
      bind_attr(row, "className", context, TP_ROW_CLASS, index);
      bind_attr(row, "aria-selected", context, TP_ROW_SELECTED, index);
      pointer_events(row, context, TP_ROW_DOWN, index);
      bind_attr(row, "onClick", context, TP_ROW_CLICK, index);
      u_push(buttons, row);
    }
    zx_value list = u_node("div", "ziran-time-row-list", buttons);
    bind_attr(list, "style", context, TP_ROW_MARGIN, col * 8);
    zx_value row_box = u_node("div", "ziran-time-rows", list);
    u_attr(row_box, "id", u_number_suffix(u_suffix(id, "-rows-"), col, ""));
    bind_attr(row_box, "height", context, TP_ROWS_HEIGHT, 0);
    zx_value thumb = u_node("span", "ziran-time-thumb", zxv_undefined());
    bind_attr(thumb, "style", context, TP_THUMB, col * 8);
    zx_value bar = u_node("button", "ziran-time-scrollbar", thumb);
    u_attr(bar, "id", bar_id(context, col));
    u_attr(bar, "type", zxv_string("button"));
    u_attr(bar, "role", zxv_string("scrollbar"));
    u_attr(bar, "tabIndex", zxv_number(-1));
    u_attr(bar, "aria-valuemin", zxv_number(0));
    u_attr(bar, "aria-orientation", zxv_string("vertical"));
    bind_attr(bar, "aria-label", context, TP_COLUMN_LABEL, col * 8);
    bind_attr(bar, "aria-valuemax", context, TP_BAR_MAX, col * 8);
    bind_attr(bar, "aria-valuenow", context, TP_BAR_VALUE, col * 8);
    bind_attr(bar, "height", context, TP_ROWS_HEIGHT, 0);
    pointer_events(bar, context, TP_BAR_DOWN, col * 8);
    zx_value column_children = zxv_array();
    u_push(column_children, row_box);
    u_push(column_children, bar);
    zx_value column = u_node("div", "ziran-time-column", column_children);
    u_attr(column, "role", zxv_string("listbox"));
    bind_attr(column, "aria-label", context, TP_COLUMN_LABEL, col * 8);
    bind_attr(column, "onWheel", context, TP_WHEEL, col * 8);
    u_push(columns, column);
  }
  zx_value body = zxv_array();
  u_push(body, u_node("div", "ziran-time-columns", columns));
  zx_value actions = zxv_array();
  const char *labels[] = {"clearLabel", "nowLabel", "doneLabel"};
  for (int i = 0; i < 3; i++) {
    zx_value button =
        u_node("button", "", u_bind(picker_binding, context, TP_CLEAR_LABEL + i, 0));
    u_attr(button, "when", zxv_boolean(!u_is_undefined(u_get(p, labels[i]))));
    bind_attr(button, "onClick", context, TP_CLEAR + i, 0);
    u_push(actions, button);
  }
  zx_value action_box = u_node("div", "ziran-time-actions", actions);
  bind_attr(action_box, "when", context, TP_ACTIONS, 0);
  u_push(body, action_box);
  zx_value frame = u_node("div", "", zxv_undefined());
  u_attr(frame, "key", u_suffix(id, "-motion"));
  bind_attr(frame, "when", context, TP_MOVING, 0);
  bind_attr(frame, "onFrame", context, TP_FRAME, 0);
  u_push(body, frame);
  zx_value dialog = u_node("div", "", body);
  u_attr(dialog, "role", zxv_string("dialog"));
  bind_attr(dialog, "aria-label", context, TP_LABEL, 0);
  zx_value popup_props = zxv_object();
  u_set(popup_props, "id", u_suffix(id, "-popup"));
  u_set(popup_props, "anchor", id);
  u_set(popup_props, "open", u_bind(picker_binding, context, TP_OPEN, 0));
  u_set(popup_props, "onClose", u_bind(picker_binding, context, TP_CLOSE, 0));
  u_set(popup_props, "width", u_bind(picker_binding, context, TP_WIDTH, 0));
  u_set(popup_props, "className", zxv_string("ziran-time-popup"));
  u_set(popup_props, "children", dialog);
  zx_value children = zxv_array();
  u_push(children, field);
  u_push(children, ui_popover(popup_props));
  return u_node("div", "ziran-time-picker", children);
}
