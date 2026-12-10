#include "native.h"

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

static ZxValue props(UiScope *s, ZxValue context) {
  return u_get(s, context, "props");
}

static ZxValue state(UiScope *s, ZxValue context) {
  return u_read(s, props(s, context), "state");
}

static double value(UiScope *s, ZxValue context) {
  return u_num(s, props(s, context), "value");
}

static double policy(UiScope *s, ZxValue context, const char *name, const ZxValue *args,
                     size_t count) {
  return u_call(s, u_get(s, u_get(s, context, "policy"), name), args, count).number;
}

static double clamp_time(UiScope *s, ZxValue context, double minutes) {
  ZxValue arg = zx_number(minutes);
  return policy(s, context, "pickerClamp", &arg, 1);
}

static double part(UiScope *s, ZxValue context, double minutes, int column) {
  ZxValue args[] = {zx_number(minutes), zx_number(column)};
  return policy(s, context, "pickerPart", args, 2);
}

static int disabled(UiScope *s, ZxValue context) {
  return zx_truth(u_read(s, props(s, context), "disabled"));
}

static int column_count(int column) {
  return column == 0 ? 24 : 60;
}

static double rows(UiScope *s, ZxValue context) {
  ZxValue view = u_viewport(s), field = u_bounds(s, u_get(s, props(s, context), "id"));
  double height = u_num(s, view, "height");
  double room = zx_truth(field)
                    ? fmax(u_num(s, field, "y") - 4, height - u_num(s, field, "y") -
                                                         u_num(s, field, "height") - 4)
                    : height;
  return fmax(1, fmin(5, floor((room - 68) / 36)));
}

static double maximum(UiScope *s, ZxValue context, int column) {
  return (column_count(column) - rows(s, context)) * 36;
}

static ZxValue motion(UiScope *s, ZxValue context, int column) {
  return u_at(s, u_get(s, state(s, context), "scroll"), column);
}

static double position(UiScope *s, ZxValue context, int column) {
  return fmax(0, fmin(maximum(s, context, column),
                      u_num(s, motion(s, context, column), "offset")));
}

static double first(UiScope *s, ZxValue context, int column) {
  return floor(position(s, context, column) / 36);
}

static double partial(UiScope *s, ZxValue context, int column) {
  return fmod(position(s, context, column), 36);
}

static void scroll(UiScope *s, ZxValue context, int column, double offset) {
  ui_scroll_to(s, motion(s, context, column), offset, maximum(s, context, column));
}

static void stop(UiScope *s, ZxValue context) {
  u_set(s, state(s, context), "pressed", zx_boolean(0));
  for (int column = 0; column < 2; column++) {
    scroll(s, context, column, position(s, context, column));
  }
}

static void reveal(UiScope *s, ZxValue context, int column, int center) {
  double minutes = value(s, context);
  double row =
      part(s, context, minutes < 0 ? u_num(s, state(s, context), "anchor") : minutes,
           column);
  double visible = rows(s, context), offset = position(s, context, column);
  if (center) {
    ZxValue args[] = {zx_number(row), zx_number(visible),
                      zx_number(column_count(column))};
    scroll(s, context, column, policy(s, context, "pickerOffset", args, 3));
  } else if (row * 36 < offset) {
    scroll(s, context, column, row * 36);
  } else if ((row + 1) * 36 > offset + visible * 36) {
    scroll(s, context, column, (row - visible + 1) * 36);
  }
}

static void show(UiScope *s, ZxValue context) {
  if (disabled(s, context)) {
    return;
  }
  stop(s, context);
  ZxValue current = state(s, context);
  u_number(s, current, "anchor",
           fmax(0, clamp_time(s, context, u_num(s, props(s, context), "now"))));
  u_number(s, current, "column", 0);
  u_set(s, current, "open", zx_boolean(1));
  reveal(s, context, 0, 1);
  reveal(s, context, 1, 1);
}

static void close_picker(UiScope *s, ZxValue context) {
  stop(s, context);
  u_set(s, state(s, context), "open", zx_boolean(0));
  u_focus(s, u_get(s, props(s, context), "id"));
}

static void change(UiScope *s, ZxValue context, double minutes) {
  ZxValue arg = zx_number(minutes);
  u_call(s, u_get(s, props(s, context), "onChange"), &arg, 1);
}

static void pick(UiScope *s, ZxValue context, int column, double row) {
  stop(s, context);
  ZxValue args[] = {zx_number(value(s, context)), zx_number(column), zx_number(row)};
  change(s, context, policy(s, context, "pickerPick", args, 3));
  u_number(s, state(s, context), "column", 1);
}

static ZxValue bar_id(UiScope *s, ZxValue context, int column) {
  char suffix[32];
  snprintf(suffix, sizeof suffix, "-bar-%d", column);
  return u_suffix(s, u_get(s, props(s, context), "id"), suffix);
}

static void begin(UiScope *s, ZxValue context, int column, double row, ZxValue event,
                  int bar) {
  if (u_num(s, event, "button") != 0) {
    return;
  }
  ZxValue current = state(s, context);
  u_number(s, current, "pressColumn", column);
  u_number(s, current, "pressRow", row);
  double y = u_num(s, event, "clientY");
  u_number(s, current, "pressY", y);
  u_number(s, current, "pressOffset", position(s, context, column));
  u_set(s, current, "dragged", zx_boolean(0));
  u_set(s, current, "bar", zx_boolean(bar));
  u_number(s, current, "column", column);
  stop(s, context);
  u_set(s, current, "pressed", zx_boolean(1));
  if (!bar) {
    ZxValue scroll_state = motion(s, context, column);
    ui_scroll_to(s, scroll_state, u_num(s, scroll_state, "offset"),
                 maximum(s, context, column));
    u_set(s, scroll_state, "phase", u_text(s, "drag"));
  } else {
    ZxValue box = u_bounds(s, bar_id(s, context, column));
    double visible = rows(s, context), height = visible * 36;
    double thumb = fmax(16, height * visible / column_count(column));
    double top = zx_truth(box) ? u_num(s, box, "y") : 0;
    double start = top + position(s, context, column) / maximum(s, context, column) *
                             (height - thumb);
    double grab = y >= start && y < start + thumb ? y - start : thumb / 2;
    u_number(s, current, "grab", grab);
    scroll(s, context, column,
           (y - top - grab) / (height - thumb) * maximum(s, context, column));
  }
}

static int move(UiScope *s, ZxValue context, ZxValue event) {
  ZxValue current = state(s, context);
  if (!zx_truth(u_get(s, current, "pressed"))) {
    return 0;
  }
  double delta = u_num(s, event, "clientY") - u_num(s, current, "pressY");
  if (fabs(delta) >= 6) {
    u_set(s, current, "dragged", zx_boolean(1));
  }
  int column = (int)u_num(s, current, "pressColumn");
  if (zx_truth(u_get(s, current, "bar"))) {
    ZxValue box = u_bounds(s, bar_id(s, context, column));
    double visible = rows(s, context), height = visible * 36;
    double thumb = fmax(16, height * visible / column_count(column));
    if (zx_truth(box)) {
      scroll(s, context, column,
             (u_num(s, event, "clientY") - u_num(s, box, "y") -
              u_num(s, current, "grab")) /
                 (height - thumb) * maximum(s, context, column));
    }
  } else if (zx_truth(u_get(s, current, "dragged"))) {
    ZxValue scroll_state = motion(s, context, column);
    double offset = u_num(s, current, "pressOffset") - delta;
    u_number(s, scroll_state, "offset",
             fmax(0, fmin(fmax(0, floor(maximum(s, context, column))), floor(offset))));
  }
  return 1;
}

static int keys(UiScope *s, ZxValue context, ZxValue event) {
  if (disabled(s, context) || zx_truth(u_get(s, event, "ctrlKey")) ||
      zx_truth(u_get(s, event, "altKey"))) {
    return 0;
  }
  ZxValue key = u_get(s, event, "key"), current = state(s, context);
  int up = u_is(key, "ArrowUp"), down = u_is(key, "ArrowDown");
  if (!zx_truth(u_get(s, current, "open"))) {
    if (!up && !down) {
      return 0;
    }
    show(s, context);
    return 1;
  }
  if (u_is(key, "Tab")) {
    stop(s, context);
    u_set(s, current, "open", zx_boolean(0));
    return 0;
  }
  if (u_is(key, "Escape") || u_is(key, "Enter")) {
    close_picker(s, context);
    return 1;
  }
  if (u_is(key, "ArrowLeft") || u_is(key, "ArrowRight")) {
    u_number(s, current, "column", u_is(key, "ArrowLeft") ? 0 : 1);
    return 1;
  }
  if (!up && !down) {
    return 0;
  }
  stop(s, context);
  int column = (int)u_num(s, current, "column");
  ZxValue args[] = {zx_number(value(s, context)), u_get(s, current, "anchor"),
                    zx_number(column), zx_number(up ? -1 : 1)};
  change(s, context, policy(s, context, "pickerStep", args, 4));
  reveal(s, context, column, 0);
  return 1;
}

static int moving(UiScope *s, ZxValue context) {
  return !u_is(u_get(s, motion(s, context, 0), "phase"), "idle") ||
         !u_is(u_get(s, motion(s, context, 1), "phase"), "idle");
}

static UI_NATIVE(picker_binding) {
  UI_SCOPE;
  UI_CONTEXT;
  ZxValue p = props(s, context), current = state(s, context),
          event = count ? args[0] : zx_void();
  int column = index / 8, slot = index % 8;
  switch (op) {
  case TP_DISABLED:
    UI_RETURN(zx_boolean(disabled(s, context)));
  case TP_LABEL:
    UI_RETURN(u_read(s, p, "label"));
  case TP_EXPANDED:
    UI_RETURN(u_get(s, current, "open"));
  case TP_TEXT: {
    ZxValue minutes = zx_number(clamp_time(s, context, value(s, context)));
    ZxValue text =
        u_call(s, u_get(s, u_get(s, context, "policy"), "clockText"), &minutes, 1);
    if (!zx_truth(text)) {
      ZxValue placeholder = u_get(s, p, "placeholder");
      text = zx_truth(placeholder) ? u_eval(s, placeholder) : u_text(s, "--:--");
    }
    UI_RETURN(text);
  }
  case TP_TOGGLE:
    if (zx_truth(u_get(s, current, "open"))) {
      close_picker(s, context);
    } else {
      show(s, context);
    }
    break;
  case TP_KEYS:
    UI_RETURN(zx_boolean(keys(s, context, event)));
  case TP_OPEN:
    UI_RETURN(zx_boolean(zx_truth(u_get(s, current, "open")) && !disabled(s, context)));
  case TP_CLOSE:
  case TP_DONE:
    close_picker(s, context);
    break;
  case TP_WIDTH:
    UI_RETURN(zx_number(fmin(240, u_num(s, u_viewport(s), "width") - 16)));
  case TP_ROWS_HEIGHT:
    UI_RETURN(zx_number(rows(s, context) * 36));
  case TP_ROW_MARGIN:
    UI_RETURN(u_pixels(s, "margin-top:", -partial(s, context, column), "px"));
  case TP_ROW_HIDDEN:
    UI_RETURN(zx_boolean(slot >= rows(s, context) +
                                     (partial(s, context, column) > 0 ? 1 : 0) ||
                         first(s, context, column) + slot >= column_count(column)));
  case TP_ROW_CLASS:
    UI_RETURN(u_text(s, u_num(s, current, "column") == column
                            ? "ziran-time-row ziran-time-column-active"
                            : "ziran-time-row "));
  case TP_ROW_SELECTED:
    UI_RETURN(zx_boolean(part(s, context, value(s, context), column) ==
                         first(s, context, column) + slot));
  case TP_ROW_DOWN:
    begin(s, context, column, first(s, context, column) + slot, event, 0);
    break;
  case TP_MOVE:
    UI_RETURN(move(s, context, event) ? zx_void() : zx_boolean(0));
  case TP_RELEASE:
    if (zx_truth(u_get(s, current, "pressed"))) {
      move(s, context, event);
      u_set(s, current, "pressed", zx_boolean(0));
      int col = (int)u_num(s, current, "pressColumn");
      if (!zx_truth(u_get(s, current, "dragged")) &&
          !zx_truth(u_get(s, current, "bar"))) {
        pick(s, context, col, u_num(s, current, "pressRow"));
      } else if (!zx_truth(u_get(s, current, "bar"))) {
        u_set(s, motion(s, context, col), "phase", u_text(s, "release"));
      }
    }
    break;
  case TP_CANCEL:
    stop(s, context);
    u_set(s, current, "dragged", zx_boolean(1));
    break;
  case TP_ROW_CLICK:
    if (u_num(s, event, "detail") == 0) {
      pick(s, context, column, first(s, context, column) + slot);
    }
    break;
  case TP_ROW_TEXT: {
    double row = first(s, context, column) + slot;
    if (row >= column_count(column)) {
      UI_RETURN(u_text(s, ""));
    }
    UI_RETURN(u_pixels(s, row < 10 ? "0" : "", row, ""));
  }
  case TP_WHEEL: {
    double delta = u_num(s, event, "deltaY"), mode = u_num(s, event, "deltaMode");
    if (delta == 0) {
      UI_RETURN(zx_boolean(0));
    }
    double pixels = delta * (mode == 1 ? 36 : mode == 2 ? rows(s, context) * 36 : 1);
    ui_scroll_glide(s, motion(s, context, column), pixels, maximum(s, context, column));
    UI_RETURN(zx_boolean(1));
  }
  case TP_BAR_MAX:
    UI_RETURN(zx_number(maximum(s, context, column)));
  case TP_BAR_VALUE:
    UI_RETURN(zx_number(position(s, context, column)));
  case TP_BAR_DOWN:
    begin(s, context, column, 0, event, 1);
    break;
  case TP_THUMB: {
    double visible = rows(s, context), height = visible * 36,
           thumb = fmax(16, height * visible / column_count(column));
    ZxValue text = u_pixels(s, "height:", thumb, "px;margin-top:");
    ZxValue offset = u_pixels(s, "",
                              position(s, context, column) /
                                  maximum(s, context, column) * (height - thumb),
                              "px");
    char *suffix = zx_to_utf8(r, offset);
    ZxValue result = u_suffix(s, text, suffix);
    free(suffix);
    UI_RETURN(result);
  }
  case TP_ACTIONS:
    UI_RETURN(zx_boolean(u_num(s, u_viewport(s), "height") >= 104));
  case TP_CLEAR:
    change(s, context, -1);
    close_picker(s, context);
    break;
  case TP_NOW:
    change(s, context, fmax(0, clamp_time(s, context, u_num(s, p, "now"))));
    reveal(s, context, 0, 1);
    reveal(s, context, 1, 1);
    break;
  case TP_MOVING:
    UI_RETURN(zx_boolean(moving(s, context)));
  case TP_FRAME: {
    int changed = 0;
    for (int col = 0; col < 2; col++) {
      ZxValue scroll_state = motion(s, context, col);
      if (!u_is(u_get(s, scroll_state, "phase"), "idle") &&
          ui_scroll_frame(s, scroll_state, event.number, maximum(s, context, col))) {
        changed = 1;
      }
    }
    UI_RETURN(zx_boolean(changed));
  }
  case TP_COLUMN_LABEL:
    UI_RETURN(u_read(s, p, column == 0 ? "hourLabel" : "minuteLabel"));
  case TP_CLEAR_LABEL:
  case TP_NOW_LABEL:
  case TP_DONE_LABEL: {
    const char *name = op == TP_CLEAR_LABEL ? "clearLabel"
                       : op == TP_NOW_LABEL ? "nowLabel"
                                            : "doneLabel";
    ZxValue label = u_get(s, p, name);
    UI_RETURN(zx_truth(label) ? u_eval(s, label) : u_text(s, ""));
  }
  }
  UI_RETURN(zx_void());
}

static void bind_attr(UiScope *s, ZxValue node, const char *key, ZxValue context,
                      int op, int index) {
  u_attr(s, node, key, u_bind(s, picker_binding, context, op, index));
}

static void pointer_events(UiScope *s, ZxValue node, ZxValue context, int down,
                           int index) {
  bind_attr(s, node, "onPointerDown", context, down, index);
  bind_attr(s, node, "onPointerMove", context, TP_MOVE, 0);
  bind_attr(s, node, "onPointerUp", context, TP_RELEASE, 0);
  bind_attr(s, node, "onPointerCancel", context, TP_CANCEL, 0);
  bind_attr(s, node, "onKeyDown", context, TP_KEYS, 0);
}

static UI_NATIVE(time_picker) {
  UI_SCOPE;
  ZxValue context = u_object(s), p = args[0], id = u_get(s, p, "id");
  u_set(s, context, "props", p);
  u_set(s, context, "policy", args[1]);
  ZxValue field = u_node(s, "button", "ziran-time-field",
                         u_bind(s, picker_binding, context, TP_TEXT, 0));
  u_attr(s, field, "id", id);
  u_attr(s, field, "type", u_text(s, "button"));
  u_attr(s, field, "role", u_text(s, "combobox"));
  u_attr(s, field, "aria-haspopup", u_text(s, "dialog"));
  u_attr(s, field, "aria-controls", u_suffix(s, id, "-popup"));
  bind_attr(s, field, "aria-label", context, TP_LABEL, 0);
  bind_attr(s, field, "aria-expanded", context, TP_EXPANDED, 0);
  bind_attr(s, field, "disabled", context, TP_DISABLED, 0);
  bind_attr(s, field, "onClick", context, TP_TOGGLE, 0);
  bind_attr(s, field, "onKeyDown", context, TP_KEYS, 0);
  ZxValue columns = u_array(s);
  for (int col = 0; col < 2; col++) {
    ZxValue buttons = u_array(s);
    for (int slot = 0; slot < 6; slot++) {
      int index = col * 8 + slot;
      char suffix[48];
      snprintf(suffix, sizeof suffix, "-row-%d-%d", col, slot);
      ZxValue row = u_node(s, "button", "",
                           u_bind(s, picker_binding, context, TP_ROW_TEXT, index));
      u_attr(s, row, "id", u_suffix(s, id, suffix));
      u_attr(s, row, "type", u_text(s, "button"));
      u_attr(s, row, "role", u_text(s, "option"));
      u_attr(s, row, "tabIndex", zx_number(-1));
      u_attr(s, row, "key", u_pixels(s, "", slot, ""));
      bind_attr(s, row, "aria-hidden", context, TP_ROW_HIDDEN, index);
      bind_attr(s, row, "className", context, TP_ROW_CLASS, index);
      bind_attr(s, row, "aria-selected", context, TP_ROW_SELECTED, index);
      pointer_events(s, row, context, TP_ROW_DOWN, index);
      bind_attr(s, row, "onClick", context, TP_ROW_CLICK, index);
      u_push(s, buttons, row);
    }
    ZxValue list = u_node(s, "div", "ziran-time-row-list", buttons);
    bind_attr(s, list, "style", context, TP_ROW_MARGIN, col * 8);
    ZxValue row_box = u_node(s, "div", "ziran-time-rows", list);
    char suffix[32];
    snprintf(suffix, sizeof suffix, "-rows-%d", col);
    u_attr(s, row_box, "id", u_suffix(s, id, suffix));
    bind_attr(s, row_box, "height", context, TP_ROWS_HEIGHT, 0);
    ZxValue thumb = u_node(s, "span", "ziran-time-thumb", zx_void());
    bind_attr(s, thumb, "style", context, TP_THUMB, col * 8);
    ZxValue bar = u_node(s, "button", "ziran-time-scrollbar", thumb);
    u_attr(s, bar, "id", bar_id(s, context, col));
    u_attr(s, bar, "type", u_text(s, "button"));
    u_attr(s, bar, "role", u_text(s, "scrollbar"));
    u_attr(s, bar, "tabIndex", zx_number(-1));
    u_attr(s, bar, "aria-valuemin", zx_number(0));
    u_attr(s, bar, "aria-orientation", u_text(s, "vertical"));
    bind_attr(s, bar, "aria-label", context, TP_COLUMN_LABEL, col * 8);
    bind_attr(s, bar, "aria-valuemax", context, TP_BAR_MAX, col * 8);
    bind_attr(s, bar, "aria-valuenow", context, TP_BAR_VALUE, col * 8);
    bind_attr(s, bar, "height", context, TP_ROWS_HEIGHT, 0);
    pointer_events(s, bar, context, TP_BAR_DOWN, col * 8);
    ZxValue column_children = u_array(s);
    u_push(s, column_children, row_box);
    u_push(s, column_children, bar);
    ZxValue column = u_node(s, "div", "ziran-time-column", column_children);
    u_attr(s, column, "role", u_text(s, "listbox"));
    bind_attr(s, column, "aria-label", context, TP_COLUMN_LABEL, col * 8);
    bind_attr(s, column, "onWheel", context, TP_WHEEL, col * 8);
    u_push(s, columns, column);
  }
  ZxValue body = u_array(s);
  u_push(s, body, u_node(s, "div", "ziran-time-columns", columns));
  ZxValue actions = u_array(s);
  const char *labels[] = {"clearLabel", "nowLabel", "doneLabel"};
  for (int i = 0; i < 3; i++) {
    ZxValue button = u_node(s, "button", "",
                            u_bind(s, picker_binding, context, TP_CLEAR_LABEL + i, 0));
    u_attr(s, button, "when", zx_boolean(u_get(s, p, labels[i]).type != ZX_VOID));
    bind_attr(s, button, "onClick", context, TP_CLEAR + i, 0);
    u_push(s, actions, button);
  }
  ZxValue action_box = u_node(s, "div", "ziran-time-actions", actions);
  bind_attr(s, action_box, "when", context, TP_ACTIONS, 0);
  u_push(s, body, action_box);
  ZxValue frame = u_node(s, "div", "", zx_void());
  u_attr(s, frame, "key", u_suffix(s, id, "-motion"));
  bind_attr(s, frame, "when", context, TP_MOVING, 0);
  bind_attr(s, frame, "onFrame", context, TP_FRAME, 0);
  u_push(s, body, frame);
  ZxValue dialog = u_node(s, "div", "", body);
  u_attr(s, dialog, "role", u_text(s, "dialog"));
  bind_attr(s, dialog, "aria-label", context, TP_LABEL, 0);
  ZxValue popup_props = u_object(s);
  u_set(s, popup_props, "id", u_suffix(s, id, "-popup"));
  u_set(s, popup_props, "anchor", id);
  u_set(s, popup_props, "open", u_bind(s, picker_binding, context, TP_OPEN, 0));
  u_set(s, popup_props, "onClose", u_bind(s, picker_binding, context, TP_CLOSE, 0));
  u_set(s, popup_props, "width", u_bind(s, picker_binding, context, TP_WIDTH, 0));
  u_set(s, popup_props, "className", u_text(s, "ziran-time-popup"));
  u_set(s, popup_props, "children", dialog);
  ZxValue children = u_array(s);
  u_push(s, children, field);
  u_push(s, children, ui_popover(s, popup_props));
  UI_RETURN(u_node(s, "div", "ziran-time-picker", children));
}

void ui_picker_register(ZxRuntime *r) {
  zx_register_native(r, "ui.TimePicker", time_picker);
}
