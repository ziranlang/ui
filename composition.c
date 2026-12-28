#include "components.h"

/* A scope owns one ordered stream of groups and remembered values. A second
 * stream is built during a pass so moving a keyed child never moves its state
 * to the child now occupying its old index. Repeated keys match in order. */
static int same_inputs(zx_value a, zx_value b) {
  if (u_length(a) != u_length(b)) {
    return 0;
  }
  for (size_t i = 0; i < u_length(a); ++i) {
    if (!zxv_equal(u_at(a, i), u_at(b, i))) {
      return 0;
    }
  }
  return 1;
}

static zx_value scope_new(zx_value parent) {
  return zxv_record("parent", parent, "slots", zxv_array(), "reads", zxv_array(),
                    "dirty", zxv_boolean(1));
}

static void check_active(zx_value scope) {
  if (!zxv_truth(u_get(scope, "active"))) {
    zxv_throw(zxv_string("Inactive composition scope"));
  }
}

enum GroupMode { ORDINARY, COLLECT, KEYED };

static int same_key(zx_value a, zx_value b, int keyed) {
  return keyed ? same_inputs(a, b) : zxv_equal(a, b);
}

static zx_value claim(zx_value scope, zx_value site, zx_value key, int group,
                      int saveable, int keyed) {
  check_active(scope);
  zx_value slots = u_get(scope, "slots");
  /* Preserve skipped keys for later moves. In stable order each lookup now
   * visits one slot instead of rescanning the entire consumed prefix. */
  size_t first = (size_t)u_num(scope, "first"), count = u_length(slots);
  for (size_t i = first; i < count; ++i) {
    zx_value slot = u_at(slots, i);
    if (!zxv_truth(slot) || !zxv_equal(u_get(slot, "site"), site) ||
        !!zxv_truth(u_get(slot, "keyed")) != keyed ||
        !same_key(u_get(slot, "key"), key, keyed) ||
        !!zxv_truth(u_get(slot, "saveable")) != saveable ||
        !zxv_equal(u_get(slot, "group"), zxv_boolean(group))) {
      continue;
    }
    zxv_set(slots, zxv_number(i), zxv_null());
    if (i == first) {
      ++first;
      while (first < count && !zxv_truth(u_at(slots, first))) {
        ++first;
      }
      u_number(scope, "first", first);
    }
    return slot;
  }
  return zxv_null();
}

/* Snapshots contain only scalar values and structural identity. Never retain
 * live observers, callbacks or the old parent. The same snapshot can seed
 * multiple independent roots. */
static int scalar(zx_value value) {
  return u_is_null(value) || zxv_is_string(value) ||
         zxv_value_type(value) == ZXV_BOOLEAN ||
         (zxv_is_number(value) && isfinite(zxv_as_number(value)));
}

static zx_value key_tuple(zx_value keys) {
  zx_value tuple = zxv_array();
  for (size_t i = 0; i < u_length(keys); ++i) {
    u_push(tuple, u_at(keys, i));
  }
  return tuple;
}

/* A key part that is no scalar crosses as plain data too. Its group starts afresh when
 * the host has no such form for it. */
static zx_value encoded_key(zx_value key, zx_value encode) {
  zx_value result = zxv_array();
  for (size_t i = 0; i < u_length(key); ++i) {
    zx_value part = u_at(key, i);
    if (!scalar(part)) {
      part = u_is_function(encode) ? zxv_call1(encode, part) : zxv_undefined();
      if (u_is_undefined(part)) {
        return zxv_undefined();
      }
    }
    u_push(result, part);
  }
  return result;
}

static int snapshot_key(zx_value key, zx_value kind, int decodes) {
  if (!u_is(kind, "keyed")) {
    return scalar(key);
  }
  if (!zxv_is_array(key)) {
    return 0;
  }
  for (size_t i = 0; i < u_length(key); ++i) {
    if (!scalar(u_at(key, i)) && !decodes) {
      return 0;
    }
  }
  return 1;
}

/* ENCODE turns a value that is not a scalar into plain data, for a host that writes the
 * snapshot down. It gives undefined for a value it does not know. */
static zx_value save_scope(zx_value scope, zx_value encode) {
  if (zxv_truth(u_get(scope, "active")) || zxv_truth(u_get(scope, "disposed"))) {
    zxv_throw(zxv_string("Cannot save an active or disposed composition"));
  }
  /* A second recreation can precede the first frame or list measurement. */
  zx_value pending = u_get(scope, "pending");
  if (zxv_is_array(pending)) {
    zx_value saved = zxv_array();
    for (size_t i = 0; i < u_length(pending); ++i) {
      u_push(saved, u_at(pending, i));
    }
    return saved;
  }
  zx_value result = zxv_array(), slots = u_get(scope, "slots");
  for (size_t i = 0; i < u_length(slots); ++i) {
    zx_value slot = u_at(slots, i), value = u_get(slot, "value"),
             key = u_get(slot, "key");
    zx_value kind, payload;
    if (zxv_truth(u_get(slot, "group"))) {
      kind = zxv_string(zxv_truth(u_get(slot, "keyed")) ? "keyed" : "group");
      payload = save_scope(slot, encode);
    } else if (zxv_truth(u_get(slot, "listScope"))) {
      kind = zxv_string("list");
      payload = save_scope(value, encode);
    } else if (zxv_truth(u_get(slot, "saveable"))) {
      kind = zxv_string("state");
      payload = u_get(value, "value");
      if (!scalar(payload)) {
        payload = u_is_function(encode) ? zxv_call1(encode, payload) : zxv_undefined();
        if (u_is_undefined(payload)) {
          zxv_throw(zxv_string("Unsupported saved state value"));
        }
      }
    } else {
      continue;
    }
    if (u_is(kind, "keyed") && u_is_function(encode)) {
      key = encoded_key(key, encode);
      if (u_is_undefined(key)) {
        continue;
      }
    } else if (!snapshot_key(key, kind, 0)) {
      if (!u_length(payload)) {
        continue;
      }
      zxv_throw(zxv_string("Unsupported saved group key"));
    } else if (u_is(kind, "keyed")) {
      key = key_tuple(key);
    }
    u_push(result, zxv_list(u_get(slot, "site"), key, kind, payload));
  }
  return result;
}

/* What turns the plain data of an encoded value back into it. */
static zx_value decoder(zx_value scope) {
  while (zxv_truth(u_get(scope, "parent"))) {
    scope = u_get(scope, "parent");
  }
  return u_get(scope, "decode");
}

static zx_value restore_scope(zx_value scope, zx_value saved) {
  if (!zxv_is_array(saved) || zxv_truth(u_get(scope, "active")) ||
      zxv_truth(u_get(scope, "disposed")) || !u_is_undefined(u_get(scope, "first")) ||
      !u_is_undefined(u_get(scope, "pending"))) {
    zxv_throw(zxv_string("Restore requires a fresh composition and a snapshot"));
  }
  zx_value pending = zxv_array();
  for (size_t i = 0; i < u_length(saved); ++i) {
    zx_value entry = u_at(saved, i);
    if (!zxv_is_array(entry) || u_length(entry) != 4 ||
        !snapshot_key(u_at(entry, 1), u_at(entry, 2), u_is_function(decoder(scope))) ||
        !(zxv_is_string(u_at(entry, 0)) || zxv_is_number(u_at(entry, 0)))) {
      zxv_throw(zxv_string("Invalid saved composition entry"));
    }
    zx_value kind = u_at(entry, 2), payload = u_at(entry, 3);
    if (u_is(kind, "state")
            ? !scalar(payload) && !u_is_function(decoder(scope))
            : (!(u_is(kind, "group") || u_is(kind, "keyed") || u_is(kind, "list")) ||
               !zxv_is_array(payload))) {
      zxv_throw(zxv_string("Invalid saved composition payload"));
    }
    u_push(pending, entry);
  }
  u_set(scope, "pending", pending);
  return zxv_undefined();
}

static zx_value restore_composition(zx_value root, zx_value saved, zx_value decode) {
  u_set(root, "decode", decode);
  return restore_scope(root, saved);
}

static int saved_key(zx_value scope, zx_value saved, zx_value key, int keyed) {
  if (!keyed || u_length(saved) != u_length(key)) {
    return !keyed && zxv_equal(saved, key);
  }
  for (size_t i = 0; i < u_length(saved); ++i) {
    zx_value part = u_at(saved, i);
    if (!zxv_equal(scalar(part) ? part : zxv_call1(decoder(scope), part),
                   u_at(key, i))) {
      return 0;
    }
  }
  return 1;
}

static zx_value consume(zx_value scope, zx_value site, zx_value key, zx_value kind) {
  zx_value pending = u_get(scope, "pending");
  for (size_t i = 0; i < u_length(pending); ++i) {
    zx_value entry = u_at(pending, i);
    if (zxv_truth(entry) && zxv_equal(u_at(entry, 0), site) &&
        zxv_equal(u_at(entry, 2), kind) &&
        saved_key(scope, u_at(entry, 1), key, u_is(kind, "keyed"))) {
      zxv_set(pending, zxv_number(i), zxv_null());
      zx_value payload = u_at(entry, 3);
      return !u_is(kind, "state") || scalar(payload)
                 ? payload
                 : zxv_call1(decoder(scope), payload);
    }
  }
  return zxv_undefined();
}

static void unsubscribe(zx_value scope) {
  zx_value reads = u_get(scope, "reads");
  for (size_t i = 0; i < u_length(reads); ++i) {
    zx_value state = u_at(reads, i), readers = u_get(state, "readers"),
             keep = zxv_array();
    for (size_t j = 0; j < u_length(readers); ++j) {
      zx_value reader = u_at(readers, j);
      if (!zxv_equal(reader, scope)) {
        u_push(keep, reader);
      }
    }
    u_set(state, "readers", keep);
  }
  u_set(scope, "reads", zxv_array());
}

/* Effect slots use a distinct key from remember's null. Match by occurrence
 * before comparing inputs so changing keys restarts the same slot. */
static zx_value compose_effect(zx_value scope, zx_value site, zx_value keys,
                               zx_value start) {
  if (!zxv_is_array(keys) || !u_is_function(start)) {
    zxv_throw(zxv_string("Expected effect keys and start callback"));
  }
  zx_value slot = claim(scope, site, zxv_boolean(1), 0, 0, 0);
  if (!zxv_truth(slot)) {
    slot = zxv_record("site", site, "key", zxv_boolean(1), "group", zxv_boolean(0));
  }
  u_push(u_get(scope, "next"), slot);
  if (!u_is_function(u_get(slot, "cancel")) ||
      !same_inputs(keys, u_get(slot, "inputs"))) {
    u_push(u_get(u_get(scope, "pass"), "starts"),
           zxv_record("slot", slot, "inputs", key_tuple(keys), "start", start));
  }
  return zxv_undefined();
}

static void cancel_effect(zx_value slot) {
  zx_value cancel = u_get(slot, "cancel");
  if (u_is_function(cancel)) {
    u_set(slot, "cancel", zxv_null());
    zxv_call0(cancel);
  }
}

/* Focus may change while an Android activity remains resumed. Only actual
 * background transitions end an interval. Ignore queued calls after disposal. */
static zx_value resume_transition(zx_value entry, zx_value args) {
  zx_value state = u_at(args, 0);
  if (zxv_truth(u_get(entry, "closed"))) {
    return zxv_undefined();
  }
  if (u_is(state, "background")) {
    u_set(entry, "active", zxv_boolean(0));
    cancel_effect(entry);
  } else if (u_is(state, "active") && !zxv_truth(u_get(entry, "active"))) {
    u_set(entry, "active", zxv_boolean(1));
    zx_value result = zxv_protect(u_get(entry, "start"));
    if (!zxv_truth(u_at(result, 0)) || !u_is_function(u_at(result, 1))) {
      u_set(entry, "active", zxv_boolean(0));
      zxv_throw(zxv_truth(u_at(result, 0))
                    ? zxv_string("Resume effect requires cleanup")
                    : u_at(result, 1));
    }
    zx_value cleanup = u_at(result, 1);
    if (zxv_truth(u_get(entry, "closed")) || !zxv_truth(u_get(entry, "active"))) {
      zxv_call0(cleanup);
    } else {
      u_set(entry, "cancel", cleanup);
    }
  }
  return zxv_undefined();
}

static zx_value resume_close(zx_value entry, zx_value args) {
  (void)args;
  if (!zxv_truth(u_get(entry, "closed"))) {
    u_set(entry, "closed", zxv_boolean(1));
    zxv_call0(u_get(entry, "unsubscribe"));
    cancel_effect(entry);
  }
  return zxv_undefined();
}

static zx_value resume_initial(zx_value pair, zx_value args) {
  (void)args;
  return zxv_call1(u_at(pair, 0), u_at(pair, 1));
}

static zx_value observe_resume(zx_value current, zx_value listen, zx_value start) {
  zx_value entry = zxv_record("start", start);
  zx_value initial = zxv_call0(current);
  if (!u_is(initial, "active") && !u_is(initial, "background")) {
    zxv_throw(zxv_string("Unknown host lifecycle state"));
  }
  zx_value change = zxv_bind(resume_transition, entry);
  zx_value unsubscribe = zxv_call1(listen, change);
  if (!u_is_function(unsubscribe)) {
    zxv_throw(zxv_string("Expected window listener removal callback"));
  }
  u_set(entry, "unsubscribe", unsubscribe);
  zx_value close = zxv_bind(resume_close, entry);
  zx_value result = zxv_protect(zxv_bind(resume_initial, zxv_list(change, initial)));
  if (!zxv_truth(u_at(result, 0))) {
    zxv_call0(close);
    zxv_throw(u_at(result, 1));
  }
  return close;
}

static void dispose_slots(zx_value slots) {
  for (size_t i = u_length(slots); i > 0; --i) {
    zx_value slot = u_at(slots, i - 1);
    if (!zxv_truth(slot)) {
      continue;
    }
    if (zxv_truth(u_get(slot, "group"))) {
      unsubscribe(slot);
      dispose_slots(u_get(slot, "slots"));
    } else if (zxv_truth(u_get(slot, "key"))) {
      cancel_effect(slot);
    } else if (u_is_function(u_get(slot, "dispose"))) {
      zxv_call1(u_get(slot, "dispose"), u_get(slot, "value"));
    }
  }
}

static zx_value remember(zx_value scope, zx_value site, zx_value keys, zx_value init,
                         zx_value dispose) {
  zx_value slot = claim(scope, site, zxv_null(), 0, 0, 0);
  if (zxv_truth(slot) && !same_inputs(keys, u_get(slot, "inputs"))) {
    if (u_is_function(u_get(slot, "dispose"))) {
      zxv_call1(u_get(slot, "dispose"), u_get(slot, "value"));
    }
    slot = zxv_null();
  }
  if (!zxv_truth(slot)) {
    zx_value value = zxv_call0(init);
    slot = zxv_record("site", site, "key", zxv_null(), "group", zxv_boolean(0),
                      "inputs", keys, "value", value, "dispose", dispose);
  }
  u_push(u_get(scope, "next"), slot);
  return u_get(slot, "value");
}

/* A child may finish before a sibling or ancestor throws. Keep unclaimed
 * slots alive until the whole root (or measured list window) succeeds. */
static void finish_pass(zx_value root, zx_value pass) {
  zx_value draws = u_get(pass, "draws"), failure = u_get(pass, "failure");
  for (size_t i = 0; i < u_length(draws); ++i) {
    zx_value entry = u_at(draws, i), scope = u_get(entry, "scope");
    zx_value old = u_get(entry, "old");
    if (zxv_truth(failure)) {
      /* Retry even children whose inputs would otherwise skip rendering. */
      u_set(scope, "dirty", zxv_boolean(1));
      for (size_t j = 0; j < u_length(old); ++j) {
        if (zxv_truth(u_at(old, j))) {
          u_push(u_get(scope, "slots"), u_at(old, j));
        }
      }
    } else {
      dispose_slots(old);
    }
  }
  if (zxv_truth(failure)) {
    zxv_throw(u_at(failure, 1));
  }
  zx_value starts = u_get(pass, "starts");
  for (size_t i = 0; i < u_length(starts); ++i) {
    zx_value entry = u_at(starts, i), slot = u_get(entry, "slot");
    cancel_effect(slot);
    if (zxv_truth(u_get(root, "disposed"))) {
      return;
    }
    zx_value cancel = zxv_call0(u_get(entry, "start"));
    if (!u_is_function(cancel)) {
      zxv_throw(zxv_string("Effect start must return a cancellation callback"));
    }
    u_set(slot, "inputs", u_get(entry, "inputs"));
    u_set(slot, "cancel", cancel);
    if (zxv_truth(u_get(root, "disposed"))) {
      cancel_effect(slot);
      return;
    }
  }
}

static zx_value finish_bound(zx_value capture, zx_value args) {
  (void)args;
  finish_pass(u_at(capture, 0), u_at(capture, 1));
  return zxv_undefined();
}

static zx_value invoke_render(zx_value scope, zx_value args) {
  (void)args;
  return zxv_call1(u_get(scope, "render"), scope);
}

/* Set while a composition draws or starts its effects. A state change made then is
 * too late for the tree that the host is building. */
static int drawing;

static zx_value draw(zx_value scope, zx_value render) {
  if (zxv_truth(u_get(scope, "active"))) {
    zxv_throw(zxv_string("Recursive composition"));
  }
  if (!zxv_truth(u_get(scope, "dirty"))) {
    return u_get(scope, "view");
  }
  int boundary = !zxv_truth(u_get(scope, "group"));
  zx_value pass = boundary ? zxv_record("draws", zxv_array(), "starts", zxv_array())
                           : u_get(u_get(scope, "parent"), "pass");
  u_set(scope, "pass", pass);
  unsubscribe(scope);
  u_set(scope, "dirty", zxv_boolean(0));
  u_set(scope, "active", zxv_boolean(1));
  u_number(scope, "first", 0);
  u_set(scope, "next", zxv_array());
  u_set(scope, "emitted", zxv_undefined());
  u_set(scope, "render", render);
  int outer = drawing;
  drawing = 1;
  zx_value result = zxv_protect(zxv_bind(invoke_render, scope));
  u_set(scope, "active", zxv_boolean(0));
  u_set(scope, "render", zxv_null());
  u_set(scope, "pending", zxv_undefined());
  zx_value old = u_get(scope, "slots");
  u_set(scope, "slots", u_get(scope, "next"));
  u_set(scope, "next", zxv_null());
  u_set(scope, "pass", zxv_null());
  u_push(u_get(pass, "draws"), zxv_record("scope", scope, "old", old));
  if (!zxv_truth(u_at(result, 0))) {
    u_set(pass, "failure", result);
  } else {
    u_set(scope, "view", u_at(result, 1));
  }
  if (boundary) {
    zx_value finished = zxv_protect(zxv_bind(finish_bound, zxv_list(scope, pass)));
    drawing = outer;
    if (!zxv_truth(u_at(finished, 0))) {
      zxv_throw(u_at(finished, 1));
    }
  } else if (!zxv_truth(u_at(result, 0))) {
    zxv_throw(u_at(result, 1));
  }
  return u_at(result, 1);
}

/* A Unit-returning composable can emit multiple siblings. Retain the emitted
 * nodes independently of its return value and replay them for skipped groups. */
static void emit_node(zx_value scope, zx_value node) {
  zx_value nodes = u_get(scope, "emitted");
  if (!zxv_is_array(nodes)) {
    nodes = zxv_array();
    u_set(scope, "emitted", nodes);
  }
  u_push(nodes, node);
}

static zx_value rendered(zx_value scope, zx_value result) {
  zx_value nodes = u_get(scope, "emitted");
  if (!zxv_is_array(nodes)) {
    return result;
  }
  return u_length(nodes) == 1 ? u_at(nodes, 0) : nodes;
}

static zx_value group_result(zx_value parent, zx_value site, zx_value key,
                             zx_value inputs, zx_value render, enum GroupMode mode) {
  int keyed = mode == KEYED;
  zx_value child = claim(parent, site, key, 1, 0, keyed);
  if (!zxv_truth(child)) {
    child = scope_new(parent);
    zx_value saved = consume(parent, site, key, zxv_string(keyed ? "keyed" : "group"));
    if (zxv_is_array(saved)) {
      restore_scope(child, saved);
    }
    u_set(child, "site", site);
    if (keyed) {
      u_set(child, "keyed", zxv_boolean(1));
    }
    u_set(child, "key", key);
    u_set(child, "group", zxv_boolean(1));
  } else if (!same_inputs(inputs, u_get(child, "inputs"))) {
    u_set(child, "dirty", zxv_boolean(1));
  }
  u_set(child, "inputs", inputs);
  u_push(u_get(parent, "next"), child);
  zx_value value = draw(child, render);
  if (mode == COLLECT) {
    return rendered(child, value);
  }
  zx_value nodes = u_get(child, "emitted");
  for (size_t i = 0; i < u_length(nodes); i++) {
    emit_node(parent, u_at(nodes, i));
  }
  return value;
}

static zx_value compose_group(zx_value parent, zx_value site, zx_value key,
                              zx_value inputs, zx_value render) {
  return group_result(parent, site, key, inputs, render, ORDINARY);
}

/* A fresh tuple must match by component, including when siblings move.
 * Ordinary composeGroup object and array keys still use identity. */
static zx_value compose_keyed(zx_value parent, zx_value site, zx_value keys,
                              zx_value render) {
  if (!zxv_is_array(keys) || !u_is_function(render)) {
    zxv_throw(zxv_string("Expected composition keys and content"));
  }
  return group_result(parent, site, key_tuple(keys), zxv_list(render), render, KEYED);
}

static zx_value mutable_state(zx_value initial) {
  return zxv_record("value", initial, "readers", zxv_array());
}

static zx_value remember_saveable_state(zx_value scope, zx_value site, zx_value keys,
                                        zx_value init) {
  zx_value slot = claim(scope, site, zxv_null(), 0, 1, 0);
  if (!zxv_truth(slot) || !same_inputs(keys, u_get(slot, "inputs"))) {
    zx_value saved = consume(scope, site, zxv_null(), zxv_string("state"));
    zx_value state = u_is_undefined(saved) ? zxv_call0(init) : mutable_state(saved);
    slot = zxv_record("site", site, "key", zxv_null(), "group", zxv_boolean(0),
                      "inputs", keys, "value", state, "saveable", zxv_boolean(1));
  }
  u_push(u_get(scope, "next"), slot);
  return u_get(slot, "value");
}

static zx_value read_state(zx_value scope, zx_value state) {
  if (zxv_truth(scope)) {
    check_active(scope);
    zx_value reads = u_get(scope, "reads");
    for (size_t i = 0; i < u_length(reads); ++i) {
      if (zxv_equal(u_at(reads, i), state)) {
        return u_get(state, "value");
      }
    }
    u_push(reads, state);
    u_push(u_get(state, "readers"), scope);
  }
  return u_get(state, "value");
}

static zx_value write_state(zx_value state, zx_value value) {
  if (zxv_equal(u_get(state, "value"), value)) {
    return zxv_boolean(0);
  }
  u_set(state, "value", value);
  zx_value readers = u_get(state, "readers"), pending = zxv_array();
  for (size_t i = 0; i < u_length(readers); ++i) {
    zx_value scope = u_at(readers, i);
    while (zxv_truth(scope) && !zxv_truth(u_get(scope, "dirty"))) {
      u_set(scope, "dirty", zxv_boolean(1));
      zx_value parent = u_get(scope, "parent");
      if (!zxv_truth(parent)) {
        u_push(pending, scope);
      }
      scope = parent;
    }
  }
  for (size_t i = 0; i < u_length(pending); ++i) {
    zx_value request = u_get(u_at(pending, i), "request");
    if (u_is_function(request)) {
      zxv_call1(request, zxv_boolean(drawing));
    }
  }
  return zxv_boolean(1);
}

static zx_value create_composition(zx_value render, zx_value request, zx_value layout) {
  zx_value root = scope_new(zxv_null());
  u_set(root, "content", render);
  u_set(root, "layout", layout);
  u_set(root, "request", request);
  return root;
}

/* A hosted composition keeps its owner across delayed list measurements and
 * recompositions. Switching activities requires disposing the old root. */
static zx_value bind_context(zx_value root, zx_value owner) {
  check_active(root);
  if (zxv_truth(u_get(root, "parent")) || u_is_null(owner) || u_is_undefined(owner)) {
    zxv_throw(zxv_string("Expected a composition root and host context"));
  }
  zx_value previous = u_get(root, "hostContext");
  if (!u_is_undefined(previous) && !zxv_equal(previous, owner)) {
    zxv_throw(zxv_string("Composition already belongs to another host"));
  }
  u_set(root, "hostContext", owner);
  return zxv_undefined();
}

/* The size of text that the reader chose, as Compose's sp follows it. */
static zx_value set_font_scale(zx_value root, zx_value scale) {
  if (zxv_truth(u_get(root, "parent")) || !zxv_is_number(scale) ||
      !isfinite(zxv_as_number(scale)) || zxv_as_number(scale) <= 0) {
    zxv_throw(zxv_string("Expected a composition root and positive font scale"));
  }
  u_set(root, "fontScale", scale);
  return zxv_undefined();
}

static double font_scale(zx_value scope) {
  while (zxv_truth(u_get(scope, "parent"))) {
    scope = u_get(scope, "parent");
  }
  zx_value scale = u_get(scope, "fontScale");
  return u_is_undefined(scale) ? 1 : zxv_as_number(scale);
}

/* Compose enlarges small text by the whole scale and large text by less, so headings
 * still fit. These are the sizes it gives at each scale. */
static double scaled_size(double size, double scale) {
  static const double from[] = {0, 8, 10, 12, 14, 18, 20, 24, 30, 100};
  static const double scales[] = {1, 1.15, 1.3, 1.5, 1.8, 2};
  static const double to[][10] = {
      {0, 8, 10, 12, 14, 18, 20, 24, 30, 100},
      {0, 9.2, 11.5, 13.8, 16.4, 19.8, 21.8, 25.2, 30, 100},
      {0, 10.4, 13, 15.6, 18.8, 21.6, 23.6, 26.4, 30, 100},
      {0, 12, 15, 18, 22, 24, 26, 28, 30, 100},
      {0, 14.4, 18, 21.6, 24.4, 27.6, 30.8, 32.8, 34.8, 100},
      {0, 16, 20, 24, 26, 30, 34, 36, 38, 100},
  };
  double wanted = fabs(size);
  if (scale < 1.03 || scale > 2) {
    return size * scale;
  }
  if (wanted >= 100) {
    return size;
  }
  size_t row = 1, column = 1;
  while (scale > scales[row]) {
    row++;
  }
  while (wanted > from[column]) {
    column++;
  }
  double down = (scale - scales[row - 1]) / (scales[row] - scales[row - 1]);
  double across = (wanted - from[column - 1]) / (from[column] - from[column - 1]);
  double low =
      to[row - 1][column - 1] + (to[row][column - 1] - to[row - 1][column - 1]) * down;
  double high = to[row - 1][column] + (to[row][column] - to[row - 1][column]) * down;
  /* Sizes keep four decimals, as steps of a table in binary do not. */
  return copysign(round((low + (high - low) * across) * 1e4) / 1e4, size);
}

static zx_value current_context(zx_value scope) {
  check_active(scope);
  while (zxv_truth(u_get(scope, "parent"))) {
    scope = u_get(scope, "parent");
  }
  zx_value owner = u_get(scope, "hostContext");
  if (u_is_undefined(owner)) {
    zxv_throw(zxv_string("No host context for this composition"));
  }
  return owner;
}

static zx_value refresh(zx_value root, zx_value args) {
  (void)args;
  if (zxv_truth(u_get(root, "disposed"))) {
    return zxv_null();
  }
  zx_value value = draw(root, u_get(root, "content"));
  return rendered(root, value);
}

static zx_value compose_view(zx_value root) {
  return zxv_bind(refresh, root);
}

static zx_value dispose_composition(zx_value root) {
  if (zxv_truth(u_get(root, "active"))) {
    zxv_throw(zxv_string("Composition is rendering"));
  }
  u_set(root, "disposed", zxv_boolean(1));
  u_set(root, "hostContext", zxv_undefined());
  u_set(root, "pending", zxv_undefined());
  unsubscribe(root);
  zx_value slots = u_get(root, "slots");
  u_set(root, "slots", zxv_array());
  u_set(root, "view", zxv_null());
  u_set(root, "content", zxv_null());
  u_set(root, "layout", zxv_null());
  u_set(root, "emitted", zxv_null());
  u_set(root, "window", zxv_null());
  u_set(root, "request", zxv_null());
  dispose_slots(slots);
  return zxv_undefined();
}

/* Viewport measurement happens after the parent returns. Retain a separate
 * scope for the mounted window and attach it to the parent's invalidation
 * chain. Re-evaluate geometry each pass, but only draw changed rows. */
static zx_value new_window(zx_value parent, zx_value args) {
  (void)args;
  return scope_new(parent);
}

static zx_value draw_item(zx_value capture, zx_value args) {
  return zxv_call2(u_at(capture, 0), u_at(args, 0), u_at(capture, 1));
}

/* Each interval describes one item, a collection or a range of indices.
 * Keep an exclusive end per interval so a long list needs no per-item setup. */
static zx_value interval_at(zx_value context, size_t index) {
  zx_value ends = u_get(context, "ends");
  size_t first = 0, end = u_length(ends);
  while (first < end) {
    size_t mid = first + (end - first) / 2;
    if (u_at_number(ends, mid) <= index) {
      first = mid + 1;
    } else {
      end = mid;
    }
  }
  zx_value section = u_at(u_get(context, "sections"), first);
  size_t local = index - (first ? (size_t)u_at_number(ends, first - 1) : 0);
  zx_value data = u_get(section, "items");
  zx_value value = zxv_is_array(data) ? u_at(data, local) : zxv_number(local);
  return zxv_list(section, value);
}

static zx_value section_key(zx_value context, zx_value args) {
  size_t index = (size_t)u_at_number(args, 0);
  zx_value row = interval_at(context, index);
  zx_value fn = u_get(u_at(row, 0), "key");
  if (!u_is_function(fn)) {
    return u_pixels("position:", index, "");
  }
  zx_value key = zxv_call1(fn, u_at(row, 1));
  if (!zxv_is_number(key) && !zxv_is_string(key)) {
    zxv_throw(zxv_string("Lazy list key must be a number or string"));
  }
  zx_value tag = zxv_concat(zxv_string(zxv_is_string(key) ? "string:" : "number:"),
                            zxv_to_string(key));
  zx_value seen = u_get(context, "seen");
  if (zxv_truth(zxv_get(seen, tag))) {
    zxv_throw(zxv_concat(zxv_string("Duplicate lazy list key "), tag));
  }
  zxv_set(seen, tag, zxv_boolean(1));
  return tag;
}

static zx_value measured_row(zx_value view, double index) {
  return u_number_suffix(u_suffix(u_get(view, "id"), "-row-"), index, "");
}

static zx_value mounted_item(zx_value context, zx_value args) {
  zx_value index = u_at(args, 0), key = u_at(args, 1);
  zx_value props = u_get(context, "props"), render = u_get(props, "render");
  zx_value type = zxv_undefined();
  if (zxv_is_array(u_get(context, "sections"))) {
    zx_value row = interval_at(context, (size_t)u_at_number(args, 0));
    zx_value section = u_at(row, 0), classify = u_get(section, "contentType");
    render = u_get(section, "render");
    index = u_at(row, 1);
    if (u_is_function(classify)) {
      type = zxv_call1(classify, index);
    }
  }
  zx_value inputs = zxv_list(render, index, u_get(props, "version"), type);
  zx_value row = group_result(u_get(context, "scope"), zxv_string("row"), key, inputs,
                              zxv_bind(draw_item, inputs), COLLECT);
  zx_value view = u_get(props, "measured");
  if (!u_is_object(view)) {
    return row;
  }
  zx_value node = u_node("div", "", row);
  u_attr(node, "id", measured_row(view, u_at_number(args, 0)));
  u_attr(node, "data-ziran-measure", zxv_string("retain"));
  u_attr(node, "style", u_get(view, "rowStyle"));
  return node;
}

static zx_value measure_window(zx_value context, zx_value args) {
  (void)args;
  zx_value scope = u_get(context, "scope");
  if (zxv_truth(u_get(scope, "disposed")) ||
      !zxv_equal(u_get(scope, "window"), context)) {
    return zxv_array();
  }
  u_set(scope, "dirty", zxv_boolean(1));
  if (zxv_is_array(u_get(context, "sections"))) {
    u_set(context, "seen", zxv_object());
  }
  return draw(scope, u_get(context, "measure"));
}

static zx_value build_list(zx_value parent, zx_value site, zx_value props,
                           zx_value sections) {
  zx_value scope = remember(parent, site, zxv_array(), zxv_bind(new_window, parent),
                            zxv_callback(dispose_composition));
  zx_value next = u_get(parent, "next");
  u_set(u_at(next, u_length(next) - 1), "listScope", zxv_boolean(1));
  zx_value saved = consume(parent, site, zxv_null(), zxv_string("list"));
  if (zxv_is_array(saved)) {
    restore_scope(scope, saved);
  }
  zx_value context = zxv_record("scope", scope, "props", props);
  zx_value options =
      zxv_record("id", u_get(props, "id"), "count", u_get(props, "count"), "rowHeight",
                 u_get(props, "rowHeight"), "rowKey", u_get(props, "rowKey"), "retain",
                 u_get(props, "retain"), "mountedRows", u_get(props, "mountedRows"),
                 "renderKeyed", zxv_bind(mounted_item, context));
  if (zxv_is_array(sections)) {
    zx_value ends = zxv_array();
    double count = 0;
    for (size_t i = 0; i < u_length(sections); ++i) {
      zx_value section = u_at(sections, i), data = u_get(section, "items");
      double length = zxv_is_array(data) ? (double)u_length(data) : zxv_as_number(data);
      if ((!zxv_is_array(data) && !zxv_is_number(data)) ||
          !(length >= 0 && length <= 2147483647 - count) || floor(length) != length ||
          !u_is_function(u_get(section, "render"))) {
        zxv_throw(zxv_string("Invalid lazy list interval"));
      }
      count += length;
      u_push(ends, zxv_number(count));
    }
    u_set(context, "ends", ends);
    u_set(context, "sections", sections);
    u_number(options, "count", count);
    u_set(options, "rowKey", zxv_bind(section_key, context));
    if (u_is_object(u_get(props, "measured"))) {
      u_number(u_get(props, "measured"), "count", count);
    }
  }
  zx_value node = zxv_call1(zxv_import("./content.c", "ui_virtual_list"), options);
  zx_value children = u_get(node, "children");
  u_set(context, "measure", u_at(children, 0));
  u_set(scope, "window", context);
  zxv_set(children, zxv_number(0), zxv_bind(measure_window, context));
  return node;
}

static zx_value compose_list(zx_value parent, zx_value site, zx_value props) {
  return build_list(parent, site, props, zxv_undefined());
}

static zx_value compose_lazy_list(zx_value parent, zx_value site, zx_value props,
                                  zx_value sections) {
  if (!zxv_is_array(sections)) {
    zxv_throw(zxv_string("Expected lazy list sections"));
  }
  return build_list(parent, site, props, sections);
}

/* Scaffold bar heights change during layout without recomposing the list.
 * Content padding and row gaps remain inputs to the row geometry provider. */
static zx_value lazy_viewport_style(zx_value options, zx_value args) {
  (void)args;
  zx_value edges = u_get(options, "scaffoldPadding");
  zx_value style = u_get(options, "modifier");
  if (u_is_undefined(style)) {
    style = zxv_string("");
  }
  if (!zxv_is_string(style)) {
    zxv_throw(zxv_string("Expected resolved list modifier"));
  }
  if (zxv_length(style)) {
    style = u_suffix(style, ";");
  }
  style = u_number_suffix(u_suffix(style, "padding:"), u_num(edges, "top"), "px ");
  style = u_number_suffix(style, u_num(edges, "right"), "px ");
  style = u_number_suffix(style, u_num(edges, "bottom"), "px ");
  return u_number_suffix(style, u_num(edges, "left"), "px");
}

static zx_value viewport_init(zx_value, zx_value);
static zx_value viewport_dispose(zx_value, zx_value);
static zx_value axis_alignment(zx_value, int);

/* Without an outside provider, a lazy column measures its own rows. The saved
 * position is an item and an offset into it, so correcting the estimated height
 * of a row above it cannot move what the reader sees. */
static zx_value measured_heights(zx_value view, zx_value args) {
  (void)args;
  size_t count = (size_t)u_num(view, "count");
  double gap = u_num(view, "gap"), sum = 0;
  zx_value previous = u_get(view, "content"), content = zxv_array(),
           heights = zxv_array();
  size_t known = 0;
  for (size_t i = 0; i < count; ++i) {
    zx_value box = zxv_bounds(measured_row(view, (double)i));
    zx_value height = zxv_truth(box)           ? u_get(box, "height")
                      : i < u_length(previous) ? u_at(previous, i)
                                               : zxv_null();
    u_push(content, height);
    if (zxv_is_number(height)) {
      sum += zxv_as_number(height);
      known++;
    }
  }
  double estimate = known ? sum / (double)known : 64;
  for (size_t i = 0; i < count; ++i) {
    zx_value height = u_at(content, i);
    u_push(heights,
           zxv_number((zxv_is_number(height) ? zxv_as_number(height) : estimate) +
                      (i + 1 < count ? gap : 0)));
  }
  u_set(view, "content", content);
  u_set(view, "heights", heights);
  return heights;
}

/* Saved state holds scalars, so one number carries the item index and, in its
 * low 20 bits and fraction, the offset into that item. */
enum { ITEM_SPAN = 1 << 20 };

static zx_value list_position(double index, double offset) {
  return zxv_number(index * ITEM_SPAN + fmin(offset, ITEM_SPAN - 1));
}

/* SHORT marks a move whose place has not been reported yet. The rows may still be
 * shorter than they turn out to be, and then the move ends early. */
static void place_list(zx_value view, int again) {
  zx_value heights = u_get(view, "heights");
  double position = u_num(u_get(view, "state"), "value"),
         index = floor(position / ITEM_SPAN), top = position - index * ITEM_SPAN;
  for (size_t i = 0; i < index && i < u_length(heights); ++i) {
    top += u_at_number(heights, i);
  }
  top = round(top);
  if ((again || top != u_num(view, "top")) &&
      zxv_truth(zxv_call3(u_get(view, "move"), u_get(view, "id"), zxv_null(),
                          zxv_number(top)))) {
    u_number(view, "top", top);
    u_set(view, "short", zxv_boolean(1));
  }
}

static zx_value list_moved(zx_value view, zx_value args) {
  zx_value target = u_get(u_at(args, 0), "currentTarget");
  double top = u_num(target, "scrollTop"), asked = u_num(view, "top"),
         limit = u_num(target, "scrollHeight") - u_num(target, "clientHeight");
  if (!zxv_truth(u_get(view, "active"))) {
    return zxv_boolean(0);
  }
  /* A jump may stop early until the rows it passes have been measured. The report can
   * arrive after they were, so a short jump is tried again before it counts as a
   * scroll. */
  int early = asked > top && top >= limit;
  if (!early && asked > top && zxv_truth(u_get(view, "short"))) {
    u_set(view, "short", zxv_boolean(0));
    place_list(view, 1);
    return zxv_boolean(0);
  }
  u_set(view, "short", zxv_boolean(early));
  if (top == asked || early) {
    return zxv_boolean(0);
  }
  u_number(view, "top", top);
  zx_value heights = u_get(view, "heights");
  size_t index = 0, count = u_length(heights);
  while (index + 1 < count && top >= u_at_number(heights, index)) {
    top -= u_at_number(heights, index++);
  }
  write_state(u_get(view, "state"), list_position((double)index, top));
  return zxv_boolean(0);
}

static zx_value list_resized(zx_value view, zx_value args) {
  (void)args;
  if (zxv_truth(u_get(view, "active"))) {
    u_set(view, "laid", zxv_boolean(1));
    place_list(view, zxv_truth(u_get(view, "short")));
  }
  return zxv_boolean(0);
}

static zx_value scroll_list(zx_value state, zx_value index) {
  double at = zxv_is_number(index) ? zxv_as_number(index) : -1;
  if (!(at >= 0) || floor(at) != at) {
    zxv_throw(zxv_string("Expected a list item index"));
  }
  write_state(state, list_position(at, 0));
  zx_value view = u_get(state, "view");
  if (u_is_object(view) && zxv_truth(u_get(view, "active")) &&
      zxv_truth(u_get(view, "laid"))) {
    place_list(view, 0);
  }
  return zxv_undefined();
}

static zx_value list_start(zx_value capture, zx_value args) {
  (void)capture;
  (void)args;
  return mutable_state(zxv_number(0));
}

static zx_value measured_shell(zx_value options, zx_value args) {
  return u_suffix(lazy_viewport_style(options, args),
                  ";box-sizing:border-box;display:flex;flex-direction:column;"
                  "overflow:hidden");
}

static double list_edge(zx_value padding, const char *edge) {
  zx_value value = u_is_object(padding) ? u_get(padding, edge) : zxv_undefined();
  return zxv_is_number(value) ? zxv_as_number(value) : 0;
}

static void emit_measured_list(zx_value scope, zx_value site, zx_value options,
                               zx_value sections) {
  zx_value holder = u_get(options, "state"), padding = u_get(options, "contentPadding");
  zx_value state =
      u_is_object(holder)
          ? u_get(holder, "s")
          : remember_saveable_state(scope, u_suffix(site, ":position"), zxv_array(),
                                    zxv_bind(list_start, zxv_null()));
  zx_value view =
      remember(scope, u_suffix(site, ":list"), zxv_list(state),
               zxv_bind(viewport_init, scope), zxv_bind(viewport_dispose, zxv_null()));
  zx_value gap = u_get(options, "verticalArrangement");
  u_set(state, "view", view);
  u_set(view, "state", state);
  u_set(view, "move", u_get(options, "move"));
  u_number(view, "gap", zxv_is_number(gap) ? zxv_as_number(gap) : 0);
  if (!zxv_is_number(u_get(view, "top"))) {
    u_number(view, "top", 0);
    u_set(view, "short", zxv_boolean(0));
  }
  u_set(view, "rowStyle",
        zxv_concat(zxv_string("display:flex;flex-direction:column;width:100%;"
                              "align-items:"),
                   axis_alignment(u_get(options, "horizontalAlignment"), 0)));
  zx_value props = zxv_record("id", u_suffix(u_get(view, "id"), "-items"), "rowHeight",
                              zxv_bind(measured_heights, view), "measured", view);
  zx_value list = compose_lazy_list(scope, site, props, sections);
  zx_value style = zxv_string("box-sizing:border-box;width:100%;padding:");
  const char *edges[] = {"top", "right", "bottom", "left"};
  for (int i = 0; i < 4; ++i) {
    style = u_number_suffix(style, list_edge(padding, edges[i]), "px ");
  }
  u_attr(list, "style", style);
  u_attr(list, "onLayout", zxv_bind(list_resized, view));
  zx_value area = u_node("div", "", list);
  u_attr(area, "id", u_get(view, "id"));
  u_attr(area, "style",
         zxv_string("flex:1 1 auto;min-height:0;width:100%;overflow-x:hidden;"
                    "overflow-y:auto"));
  u_attr(area, "onScroll", zxv_bind(list_moved, view));
  u_attr(area, "onScrollLayout", zxv_bind(list_resized, view));
  zx_value shell = u_node("div", "", area);
  if (u_is_object(u_get(options, "scaffoldPadding"))) {
    u_attr(shell, "style", zxv_bind(measured_shell, options));
  } else {
    zx_value modifier = u_get(options, "modifier");
    u_attr(shell, "style",
           u_suffix(zxv_is_string(modifier) ? modifier : zxv_string(""),
                    ";display:flex;flex-direction:column;overflow:hidden"));
  }
  emit_node(scope, shell);
}

static zx_value emit_lazy_column(zx_value scope, zx_value site, zx_value options,
                                 zx_value sections) {
  check_active(scope);
  zx_value root = scope;
  while (zxv_truth(u_get(root, "parent"))) {
    root = u_get(root, "parent");
  }
  zx_value layout = u_get(root, "layout");
  if (u_is_undefined(layout)) {
    emit_measured_list(scope, site, options, sections);
    return zxv_undefined();
  }
  if (!u_is_function(layout)) {
    zxv_throw(zxv_string("Expected a list layout function"));
  }
  zx_value props = zxv_call3(layout, site, options, sections);
  if (!u_is_object(props) || !zxv_is_string(u_get(props, "id"))) {
    zxv_throw(zxv_string("Missing LazyColumn layout id"));
  }
  zx_value height = u_get(props, "rowHeight");
  if (!u_is_function(height) && !(zxv_is_number(height) && zxv_as_number(height) > 0)) {
    zxv_throw(zxv_string("Missing LazyColumn row geometry"));
  }
  zx_value node = compose_lazy_list(scope, site, props, sections);
  if (u_is_object(u_get(options, "scaffoldPadding"))) {
    u_attr(node, "style", zxv_bind(lazy_viewport_style, options));
  } else if (zxv_is_string(u_get(options, "modifier"))) {
    u_attr(node, "style", u_get(options, "modifier"));
  }
  emit_node(scope, node);
  return zxv_undefined();
}

/* Bar bounds become available during native layout. Expose live edges to
 * padding modifiers so a resize never needs a second composition pass. */
static zx_value bar_edge(zx_value id, zx_value args) {
  (void)args;
  zx_value box = zxv_bounds(id);
  return zxv_truth(box) ? u_get(box, "height") : zxv_number(0);
}

static zx_value snackbar_style(zx_value padding, zx_value args) {
  (void)args;
  return u_pixels("position:absolute;left:0;right:0;bottom:", u_num(padding, "bottom"),
                  "px");
}

static zx_value layout_slot(zx_value scope, zx_value site, zx_value name, zx_value fn,
                            zx_value value) {
  zx_value inputs = zxv_list(fn, value);
  return group_result(scope, site, name, inputs, zxv_bind(draw_item, inputs), COLLECT);
}

static void control_semantics(zx_value, zx_value);

static zx_value layout_modifier(zx_value style, zx_value options) {
  zx_value modifier = u_get(options, "modifier");
  if (!u_is_undefined(modifier)) {
    if (!zxv_is_string(modifier)) {
      zxv_throw(zxv_string("Expected resolved layout modifier"));
    }
    style = zxv_concat(u_suffix(style, ";"), modifier);
  }
  zx_value trailing = u_get(options, "afterSemantics");
  if (zxv_is_string(trailing) && zxv_length(trailing)) {
    style = zxv_concat(u_suffix(style, ";"), trailing);
  }
  return style;
}

/* Place each direct child in one grid cell. Keep sized elements as grid items
 * so percentages resolve against the Box. Never mutate retained child props. */
static int u_contains(zx_value style, const char *text) {
  return zxv_as_number(zxv_method1(style, "indexOf", zxv_string(text))) >= 0;
}

static void box_items(zx_value items, zx_value child) {
  if (zxv_is_array(child)) {
    for (size_t i = 0; i < u_length(child); i++) {
      box_items(items, u_at(child, i));
    }
    return;
  }
  if (u_is_undefined(child) || u_is_null(child)) {
    return;
  }
  /* Positioned siblings paint in order, so a child that matches the parent's size
   * stays below the children after it. */
  zx_value placement = zxv_string("position:relative;grid-column:1;grid-row:1");
  zx_value props = u_is_object(child) ? u_get(child, "props") : zxv_undefined();
  if (u_is_object(props)) {
    zx_value style = u_get(props, "style");
    if (u_is_undefined(style) || zxv_is_string(style)) {
      zx_value copy = zxv_object(), keys = zxv_keys(props);
      for (size_t i = 0; i < u_length(keys); i++) {
        zx_value key = u_at(keys, i);
        zxv_set(copy, key, zxv_get(props, key));
      }
      if (zxv_is_string(style)) {
        placement = zxv_concat(u_suffix(style, ";"),
                               u_contains(style, "position:absolute")
                                   ? zxv_string("grid-column:1;grid-row:1")
                                   : placement);
      }
      u_set(copy, "style", placement);
      u_push(items, u_element(u_get(child, "tag"), copy, u_get(child, "children")));
      return;
    }
  }
  zx_value item = u_node("div", "", child);
  u_attr(item, "style", placement);
  u_push(items, item);
}

static size_t alignment_index(zx_value alignment, size_t initial) {
  if (u_is_undefined(alignment)) {
    return initial;
  }
  const char *names[] = {"top-start",    "top-center",    "top-end",
                         "center-start", "center",        "center-end",
                         "bottom-start", "bottom-center", "bottom-end"};
  for (size_t i = 0; i < u_count(names); i++) {
    if (u_is(alignment, names[i])) {
      return i;
    }
  }
  zxv_throw(zxv_string("Invalid content alignment"));
  return initial;
}

static zx_value canvas_initial(zx_value, zx_value);
static zx_value canvas_resize(zx_value, zx_value);

/* Compose's linear gradient runs between opposite corners of the box. The CSS
 * corner keywords use another axis unless the box is square, so convert the
 * measured diagonal to an angle. Its CSS length is then exactly the diagonal. */
static void corner_gradient(zx_value scope, zx_value site, zx_value node,
                            zx_value options) {
  zx_value stops = u_get(options, "cornerGradient");
  if (u_is_undefined(stops)) {
    return;
  }
  zx_value state = remember(scope, u_suffix(site, "/gradient"), zxv_array(),
                            zxv_bind(canvas_initial, zxv_null()), zxv_undefined());
  zx_value size = read_state(scope, state);
  double angle = 135;
  if (u_is_object(size) && u_num(size, "width") > 0 && u_num(size, "height") > 0) {
    angle = atan2(u_num(size, "width"), -u_num(size, "height")) * 180 / acos(-1);
  }
  zx_value style =
      u_suffix(u_get(u_get(node, "props"), "style"), ";background:linear-gradient(");
  style = zxv_concat(u_number_suffix(style, angle, "deg,"), stops);
  u_attr(node, "style", u_suffix(style, ")"));
  u_attr(node, "onLayout", zxv_bind(canvas_resize, state));
}

static zx_value emit_box(zx_value scope, zx_value site, zx_value options) {
  check_active(scope);
  const char *positions[] = {"start", "center", "end"};
  size_t index = alignment_index(u_get(options, "contentAlignment"), 0);
  zx_value style = zxv_string("position:relative;display:grid;grid-template-columns:"
                              "1fr;grid-template-rows:1fr;align-items:");
  style = u_suffix(style, positions[index / 3]);
  style = u_suffix(u_suffix(style, ";justify-items:"), positions[index % 3]);
  style = layout_modifier(style, options);
  zx_value content = u_get(options, "content"), items = zxv_array();
  if (!u_is_undefined(content)) {
    if (!u_is_function(content)) {
      zxv_throw(zxv_string("Expected Box content function"));
    }
    zx_value receiver = u_get(scope, "boxReceiver");
    if (u_is_undefined(receiver)) {
      receiver = zxv_object();
      u_set(scope, "boxReceiver", receiver);
    }
    box_items(items, layout_slot(scope, site, zxv_string("box"), content, receiver));
  }
  zx_value node = u_element(zxv_string("div"), zxv_record("style", style), items);
  zx_value native_view = u_get(options, "nativeView");
  if (!u_is_undefined(native_view)) {
    if (!zxv_is_string(native_view)) {
      zxv_throw(zxv_string("Expected native view name"));
    }
    u_attr(node, "nativeView", native_view);
  }
  corner_gradient(scope, site, node, options);
  control_semantics(node, options);
  emit_node(scope, node);
  return zxv_undefined();
}

/* Foundation's Row and Column share a main axis arrangement. The host
 * resolves density before supplying lengths. A nested layout collects its
 * own emissions, so grandchildren never become siblings of their parent. */
static zx_value axis_alignment(zx_value value, int main_axis) {
  if (u_is_undefined(value) || u_is(value, "start")) {
    return zxv_string("flex-start");
  }
  if (u_is(value, "end")) {
    return zxv_string("flex-end");
  }
  if (u_is(value, "center")) {
    return value;
  }
  if (main_axis && (u_is(value, "space-between") || u_is(value, "space-around") ||
                    u_is(value, "space-evenly"))) {
    return value;
  }
  zxv_throw(zxv_string("Invalid linear layout alignment"));
  return zxv_undefined();
}

static double layout_gap(zx_value value) {
  double gap = zxv_as_number(value);
  if (!isfinite(gap) || gap < 0) {
    zxv_throw(zxv_string("Invalid linear layout spacing"));
  }
  return gap;
}

/* The scroll viewport owns the modifiers before the scroll operation. The
 * remaining modifiers belong to the content, so its padding moves with it. */
static zx_value viewport_init(zx_value scope, zx_value args) {
  (void)args;
  while (zxv_truth(u_get(scope, "parent"))) {
    scope = u_get(scope, "parent");
  }
  double next = u_num(scope, "viewportSerial") + 1;
  u_number(scope, "viewportSerial", next);
  return zxv_record("id", u_pixels("ziran-viewport-", next, ""), "active",
                    zxv_boolean(1));
}

static zx_value viewport_dispose(zx_value context, zx_value args) {
  (void)context;
  u_set(u_at(args, 0), "active", zxv_boolean(0));
  return zxv_undefined();
}

static zx_value viewport_moved(zx_value view, zx_value args) {
  if (!zxv_truth(u_get(view, "active"))) {
    return zxv_boolean(0);
  }
  zx_value target = u_get(u_at(args, 0), "currentTarget");
  zx_value offset = zxv_truth(u_get(view, "horizontal")) ? u_get(target, "scrollLeft")
                                                         : u_get(target, "scrollTop");
  write_state(u_get(view, "state"), offset);
  /* Only readers of the offset need another frame. */
  return zxv_boolean(0);
}

static zx_value viewport_layout(zx_value view, zx_value args) {
  if (!zxv_truth(u_get(view, "active"))) {
    return zxv_boolean(0);
  }
  if (zxv_truth(u_get(view, "placed"))) {
    return viewport_moved(view, args);
  }
  int horizontal = zxv_truth(u_get(view, "horizontal"));
  zx_value target = u_get(u_at(args, 0), "currentTarget"), state = u_get(view, "state");
  double limit = horizontal
                     ? u_num(target, "scrollWidth") - u_num(target, "clientWidth")
                     : u_num(target, "scrollHeight") - u_num(target, "clientHeight");
  double position = fmax(0, fmin(limit, zxv_as_number(read_state(zxv_null(), state))));
  zx_value offset = zxv_number(position);
  if (position !=
          (horizontal ? u_num(target, "scrollLeft") : u_num(target, "scrollTop")) &&
      !zxv_truth(zxv_call3(u_get(view, "move"), u_get(view, "id"),
                           horizontal ? offset : zxv_null(),
                           horizontal ? zxv_null() : offset))) {
    zxv_throw(zxv_string("Could not restore scroll position"));
  }
  u_set(view, "placed", zxv_boolean(1));
  write_state(state, offset);
  return zxv_boolean(0);
}

static zx_value scroll_viewport(zx_value scope, zx_value site, zx_value options,
                                zx_value child) {
  zx_value scroll = u_get(options, "scroll");
  if (u_is_undefined(scroll)) {
    return child;
  }
  zx_value state = u_get(scroll, "state"), horizontal = u_get(scroll, "horizontal"),
           move = u_get(scroll, "move");
  if (!u_is_object(state) || !zxv_is_number(u_get(state, "value")) ||
      !u_is_function(move)) {
    zxv_throw(zxv_string("Invalid scroll state"));
  }
  zx_value view =
      remember(scope, u_suffix(site, ":viewport"), zxv_list(state, horizontal),
               zxv_bind(viewport_init, scope), zxv_bind(viewport_dispose, zxv_null()));
  u_set(view, "state", state);
  u_set(view, "horizontal", horizontal);
  u_set(view, "move", move);
  zx_value node = u_node("div", zxv_truth(horizontal) ? "ziran-scroll-row" : "", child);
  u_attr(node, "id", u_get(view, "id"));
  u_attr(node, "style",
         u_suffix(u_get(scroll, "outer"),
                  zxv_truth(horizontal)
                      ? ";min-width:0;max-width:100%;overflow-x:auto;"
                        "overflow-y:hidden"
                      : ";min-height:0;display:flex;flex-direction:column;"
                        "overflow-y:auto;overflow-x:hidden"));
  u_attr(node, "onScroll", zxv_bind(viewport_moved, view));
  u_attr(node, "onScrollLayout", zxv_bind(viewport_layout, view));
  return node;
}

static int has_weight(zx_value child) {
  if (zxv_is_array(child)) {
    for (size_t i = 0; i < u_length(child); i++) {
      if (has_weight(u_at(child, i))) {
        return 1;
      }
    }
    return 0;
  }
  zx_value props = u_is_object(child) ? u_get(child, "props") : zxv_undefined();
  zx_value style = u_is_object(props) ? u_get(props, "style") : zxv_undefined();
  return zxv_is_string(style) && u_contains(style, "flex-grow:");
}

static zx_value emit_linear(zx_value scope, zx_value site, zx_value axis,
                            zx_value options) {
  check_active(scope);
  int column = u_is(axis, "column");
  if (!column && !u_is(axis, "row")) {
    zxv_throw(zxv_string("Invalid linear layout axis"));
  }
  zx_value content = u_get(options, "content");
  if (!u_is_function(content)) {
    zxv_throw(zxv_string("Linear layout requires content"));
  }
  zx_value arrangement = column ? u_get(options, "verticalArrangement")
                                : u_get(options, "horizontalArrangement");
  zx_value alignment = column ? u_get(options, "horizontalAlignment")
                              : u_get(options, "verticalAlignment");
  zx_value style = zxv_concat(zxv_string("display:flex;flex-direction:"), axis);
  style = zxv_concat(u_suffix(style, ";align-items:"), axis_alignment(alignment, 0));
  if (zxv_is_number(arrangement)) {
    style = u_number_suffix(u_suffix(style, ";gap:"), layout_gap(arrangement), "px");
  } else {
    style = zxv_concat(u_suffix(style, ";justify-content:"),
                       axis_alignment(arrangement, 1));
  }
  zx_value scroll = u_get(options, "scroll");
  /* Short content fills the viewport, so its arrangement can center it. */
  if (!u_is_undefined(scroll)) {
    style = zxv_concat(u_suffix(style, zxv_truth(u_get(scroll, "horizontal"))
                                           ? ";width:max-content;min-width:100%;"
                                           : ";flex:1 0 auto;"),
                       u_get(scroll, "inner"));
  }
  zx_value receiver =
      column ? u_get(scope, "columnReceiver") : u_get(scope, "rowReceiver");
  if (u_is_undefined(receiver)) {
    receiver = zxv_record("axis", axis);
    if (column) {
      u_set(scope, "columnReceiver", receiver);
    } else {
      u_set(scope, "rowReceiver", receiver);
    }
  }
  zx_value children = layout_slot(scope, site, axis, content, receiver);
  /* A weighted child divides the row's available width, so the row takes all of it. */
  if (!column && u_is_undefined(scroll) && has_weight(children)) {
    style = u_suffix(style, ";width:100%");
  }
  style = layout_modifier(style, options);
  zx_value node = u_node("div", "", children);
  u_attr(node, "style", style);
  corner_gradient(scope, site, node, options);
  node = scroll_viewport(scope, site, options, node);
  control_semantics(node, options);
  emit_node(scope, node);
  return zxv_undefined();
}

/* Keep the children in one flex container so the renderer can reflow them
 * at the measured width without changing their composition slots. */
static zx_value emit_flow_row(zx_value scope, zx_value site, zx_value options) {
  check_active(scope);
  zx_value content = u_get(options, "content");
  if (!u_is_function(content)) {
    zxv_throw(zxv_string("FlowRow requires content"));
  }
  zx_value horizontal = u_get(options, "horizontalArrangement");
  zx_value vertical = u_get(options, "verticalArrangement");
  zx_value alignment = u_get(options, "itemVerticalAlignment");
  zx_value style =
      zxv_string("display:flex;flex-direction:row;flex-wrap:wrap;align-items:");
  style = zxv_concat(style, axis_alignment(alignment, 0));
  if (zxv_is_number(horizontal)) {
    style =
        u_number_suffix(u_suffix(style, ";column-gap:"), layout_gap(horizontal), "px");
  } else {
    style =
        zxv_concat(u_suffix(style, ";justify-content:"), axis_alignment(horizontal, 1));
  }
  if (zxv_is_number(vertical)) {
    style = u_number_suffix(u_suffix(style, ";align-content:flex-start;row-gap:"),
                            layout_gap(vertical), "px");
  } else {
    style = zxv_concat(u_suffix(style, ";align-content:"), axis_alignment(vertical, 1));
  }
  style = layout_modifier(style, options);
  zx_value receiver = u_get(scope, "flowRowReceiver");
  if (u_is_undefined(receiver)) {
    receiver = zxv_record("axis", zxv_string("row"));
    u_set(scope, "flowRowReceiver", receiver);
  }
  zx_value children =
      layout_slot(scope, site, zxv_string("flowRow"), content, receiver);
  zx_value node = u_node("div", "", children);
  u_attr(node, "style", style);
  control_semantics(node, options);
  emit_node(scope, node);
  return zxv_undefined();
}

/* Compose colors arrive as 32-bit sRGB ARGB values. Keep all eight bits of
 * alpha, including transparent backgrounds for text and outlined buttons. */
static zx_value material_color(zx_value style, zx_value value) {
  if (!zxv_is_number(value)) {
    zxv_throw(zxv_string("Expected an ARGB material color"));
  }
  double raw = zxv_as_number(value);
  if (!isfinite(raw) || raw < 0 || raw > 4294967295.0 || raw != floor(raw)) {
    zxv_throw(zxv_string("Invalid ARGB material color"));
  }
  uint32_t color = (uint32_t)raw;
  style = u_number_suffix(u_suffix(style, "rgba("), (color >> 16) & 255, ",");
  style = u_number_suffix(style, (color >> 8) & 255, ",");
  style = u_number_suffix(style, color & 255, ",");
  return u_number_suffix(style, (color >> 24) / 255.0, ")");
}

static zx_value material_color_string(zx_value color) {
  return material_color(zxv_string(""), color);
}

static zx_value material_dimension(zx_value style, zx_value length) {
  if (!zxv_is_number(length) || !isfinite(zxv_as_number(length)) ||
      zxv_as_number(length) < 0) {
    zxv_throw(zxv_string("Invalid Material dimension"));
  }
  return u_number_suffix(style, zxv_as_number(length), "px");
}

/* The theme is scoped to a composition group, never a global. Updating a
 * provider invalidates retained descendants without discarding their slots. */
static void invalidate_theme(zx_value scope) {
  zx_value slots = u_get(scope, "slots");
  for (size_t i = 0; i < u_length(slots); i++) {
    zx_value child = u_at(slots, i);
    if (zxv_truth(child) && zxv_truth(u_get(child, "group"))) {
      u_set(child, "dirty", zxv_boolean(1));
      invalidate_theme(child);
    }
  }
}

static zx_value draw_theme(zx_value inputs, zx_value args) {
  zx_value scope = u_at(args, 0), previous = u_get(scope, "material");
  if (zxv_is_array(previous) && !same_inputs(previous, inputs)) {
    invalidate_theme(scope);
  }
  u_set(scope, "material", inputs);
  return zxv_call1(u_at(inputs, 3), scope);
}

static zx_value material_value(zx_value scope, zx_value name) {
  check_active(scope);
  size_t index = u_is(name, "colorScheme")  ? 0
                 : u_is(name, "shapes")     ? 1
                 : u_is(name, "typography") ? 2
                                            : 3;
  if (index == 3) {
    zxv_throw(zxv_string("Unknown Material theme property"));
  }
  while (zxv_truth(scope)) {
    zx_value theme = u_get(scope, "material");
    if (zxv_is_array(theme) && !u_is_undefined(u_at(theme, index))) {
      return u_at(theme, index);
    }
    scope = u_get(scope, "parent");
  }
  return zxv_undefined();
}

static zx_value material_role(zx_value scope, const char *role) {
  zx_value scheme = material_value(scope, zxv_string("colorScheme"));
  return u_is_object(scheme) ? zxv_get(scheme, zxv_string(role)) : zxv_undefined();
}

/* Material components set the default text style of their slots. */
static zx_value draw_styled(zx_value capture, zx_value args) {
  zx_value scope = u_at(args, 0), receiver = u_at(capture, 2);
  u_set(scope, "textStyle", u_at(capture, 1));
  return u_is_undefined(receiver) ? zxv_call1(u_at(capture, 0), scope)
                                  : zxv_call2(u_at(capture, 0), scope, receiver);
}

static zx_value styled_slot(zx_value scope, zx_value site, zx_value name, zx_value fn,
                            const char *text_style, zx_value receiver) {
  zx_value inputs =
      zxv_list(fn, text_style ? zxv_string(text_style) : zxv_undefined(), receiver);
  return group_result(scope, site, name, inputs, zxv_bind(draw_styled, inputs),
                      COLLECT);
}

static zx_value default_text_style(zx_value scope) {
  zx_value typography = material_value(scope, zxv_string("typography"));
  while (u_is_object(typography) && zxv_truth(scope)) {
    zx_value role = u_get(scope, "textStyle");
    if (zxv_is_string(role)) {
      return zxv_get(typography, role);
    }
    scope = u_get(scope, "parent");
  }
  return u_is_object(typography) ? u_get(typography, "bodyLarge") : zxv_undefined();
}

/* A color at Material's disabled emphasis. */
static zx_value faded(zx_value color, int alpha) {
  uint32_t value = (uint32_t)zxv_as_number(color);
  return zxv_number((double)((value & 0xffffffu) | ((uint32_t)alpha << 24)));
}

/* Material's contentColorFor. A color outside the scheme keeps the inherited one. */
static zx_value content_color_for(zx_value scope, zx_value background) {
  static const char *const pairs[][2] = {
      {"primary", "onPrimary"},
      {"secondary", "onSecondary"},
      {"tertiary", "onTertiary"},
      {"background", "onBackground"},
      {"error", "onError"},
      {"primaryContainer", "onPrimaryContainer"},
      {"secondaryContainer", "onSecondaryContainer"},
      {"tertiaryContainer", "onTertiaryContainer"},
      {"errorContainer", "onErrorContainer"},
      {"inverseSurface", "inverseOnSurface"},
      {"surface", "onSurface"},
      {"surfaceVariant", "onSurfaceVariant"},
      {"surfaceBright", "onSurface"},
      {"surfaceContainer", "onSurface"},
      {"surfaceContainerHigh", "onSurface"},
      {"surfaceContainerHighest", "onSurface"},
      {"surfaceContainerLow", "onSurface"},
      {"surfaceContainerLowest", "onSurface"},
      {"surfaceDim", "onSurface"},
  };
  for (size_t i = 0; i < u_count(pairs); i++) {
    zx_value role = material_role(scope, pairs[i][0]);
    if (!u_is_undefined(role) && zxv_equal(role, background)) {
      return material_role(scope, pairs[i][1]);
    }
  }
  return zxv_undefined();
}

static void list_content(zx_value scope, zx_value site, zx_value options,
                         const char *slot, const char *text_style, zx_value nodes) {
  zx_value key = zxv_string(slot), fn = zxv_get(options, key);
  if (!u_is_function(fn)) {
    if ((u_is_undefined(fn) || u_is_null(fn)) && strcmp(slot, "headlineContent")) {
      return;
    }
    zxv_throw(zxv_string("Expected composable ListItem slot"));
  }
  zx_value body = styled_slot(scope, site, key, fn, text_style, zxv_undefined());
  u_push(nodes, u_node("div", slot, body));
}

static zx_value outlined_id(zx_value, zx_value);
static zx_value outlined_slot(zx_value, zx_value, zx_value, zx_value, const char *);
static double text_lines(zx_value, double);

static void control_semantics(zx_value node, zx_value options) {
  zx_value label = u_get(options, "description"), live = u_get(options, "liveRegion");
  if (zxv_is_string(label)) {
    u_attr(node, "aria-label", label);
  }
  zx_value state = u_get(options, "stateDescription");
  if (zxv_is_string(state)) {
    u_attr(node, "aria-description", state);
  }
  if (zxv_is_string(live)) {
    u_attr(node, "aria-live", live);
  }
  zx_value action = u_get(options, "activate"),
           selected = u_get(options, "semanticSelected");
  zx_value checked = u_get(options, "semanticChecked");
  if (!u_is_undefined(checked)) {
    u_attr(node, "role", zxv_string("checkbox"));
    u_attr(node, "aria-checked", zxv_string(zxv_truth(checked) ? "true" : "false"));
    if (!u_is_function(action)) {
      u_attr(node, "aria-disabled", zxv_string("true"));
    }
  } else if (u_is_function(action)) {
    u_attr(node, "role", zxv_string("button"));
  }
  if (u_is_function(action)) {
    u_attr(node, "tabIndex", zxv_number(0));
    u_attr(node, "onClick", action);
  }
  if (!u_is_undefined(selected)) {
    zx_value flag = zxv_string(zxv_truth(selected) ? "true" : "false");
    if (u_is_function(action)) {
      u_attr(node, "aria-pressed", flag);
    } else {
      u_attr(node, "aria-selected", flag);
    }
  }
}

static zx_value role_style(zx_value scope, zx_value style, const char *property,
                           const char *role, double fallback) {
  zx_value color = material_role(scope, role);
  return material_color(u_suffix(style, property),
                        u_is_undefined(color) ? zxv_number(fallback) : color);
}

/* The theme's outline color, or the page's Material tokens without a theme. */
static zx_value outline_border(zx_value scope, zx_value style) {
  zx_value color = material_role(scope, "outline");
  style = u_suffix(style, ";border:1px solid ");
  return u_is_undefined(color) ? u_suffix(style, "var(--md-sys-color-outline,#79747e)")
                               : material_color(style, color);
}

/* Material draws its own track and thumb. The input above them stays invisible and
 * keeps focus, activation and accessibility. */
static zx_value switch_face(zx_value scope, zx_value options, zx_value input, int on,
                            int enabled) {
  zx_value track = zxv_string(
      "position:absolute;left:0;top:0;width:52px;height:32px;box-sizing:border-box;"
      "border-radius:16px;border:2px solid ");
  track = on ? role_style(scope, track, "", "primary", 0xff6750a4)
             : role_style(scope, track, "", "outline", 0xff79747e);
  track = on ? role_style(scope, track, ";background:", "primary", 0xff6750a4)
             : role_style(scope, track, ";background:", "surfaceContainerHighest",
                          0xffe6e0e9);
  zx_value thumb =
      zxv_string(on ? "position:absolute;left:24px;top:4px;width:24px;height:24px;"
                      "border-radius:12px"
                    : "position:absolute;left:8px;top:8px;width:16px;height:16px;"
                      "border-radius:8px");
  thumb = on ? role_style(scope, thumb, ";background:", "onPrimary", 0xffffffff)
             : role_style(scope, thumb, ";background:", "outline", 0xff79747e);
  zx_value back = u_node("div", "ziran-switch-track", zxv_undefined()),
           knob = u_node("div", "ziran-switch-thumb", zxv_undefined());
  u_attr(back, "style", track);
  u_attr(knob, "style", thumb);
  zx_value parts = zxv_array();
  u_push(parts, back);
  u_push(parts, knob);
  u_push(parts, input);
  zx_value face = u_node("div", "ziran-switch-face", parts);
  u_attr(
      face, "style",
      layout_modifier(
          zxv_string(enabled ? "position:relative;width:52px;height:32px;margin:8px 0;"
                               "flex-shrink:0"
                             : "position:relative;width:52px;height:32px;margin:8px 0;"
                               "flex-shrink:0;opacity:.38"),
          options));
  return face;
}

/* The left edge of a mark on the slider, at the fraction T of the way between its ends.
 * The handle moves within the box, so the ends lie INSET inside it. */
static zx_value slider_at(double t, double inset, double shift) {
  zx_value place = u_number_suffix(zxv_string(";left:"), t * 100, "%;margin-left:");
  return u_number_suffix(place, inset - 2 * inset * t + shift, "px");
}

static zx_value slider_width(double t, double shift) {
  zx_value width = u_number_suffix(zxv_string(";width:calc("), t * 100, "% + ");
  return u_number_suffix(width, shift, "px)");
}

static zx_value slider_part(zx_value scope, const char *name, const char *fixed,
                            zx_value place, const char *role, double fallback) {
  zx_value part = u_node("div", name, zxv_undefined());
  u_attr(part, "style",
         role_style(scope, zxv_concat(zxv_string(fixed), place), ";background:", role,
                    fallback));
  return part;
}

/* Material's slider: a thick track with a gap around an upright handle, a dot at the
 * end and one at every step. The input above stays invisible, as for a switch. */
static zx_value slider_face(zx_value scope, zx_value options, zx_value input, double t,
                            double steps, int enabled) {
  zx_value parts = zxv_array();
  u_push(parts, slider_part(scope, "ziran-slider-active",
                            "position:absolute;left:2px;top:16px;height:16px;"
                            "border-radius:8px 2px 2px 8px",
                            slider_width(t, -8 - 4 * t), "primary", 0xff6750a4));
  u_push(parts, slider_part(scope, "ziran-slider-rest",
                            "position:absolute;right:2px;top:16px;height:16px;"
                            "border-radius:2px 8px 8px 2px",
                            slider_width(1 - t, 4 * t - 12), "secondaryContainer",
                            0xffe8def8));
  /* More dots than this would touch each other. */
  int count = steps > 0 && steps <= 60 ? (int)steps + 1 : 1;
  for (int i = steps > 0 ? 0 : 1; i <= count; i++) {
    double at = (double)i / count;
    if (fabs(at - t) * count < .5 || (!(steps > 0) && t > .95)) {
      continue; /* under the handle or its gap */
    }
    u_push(parts,
           slider_part(scope, "ziran-slider-dot",
                       "position:absolute;top:22px;width:4px;height:4px;"
                       "border-radius:2px",
                       slider_at(at, 10, -2), at < t ? "secondaryContainer" : "primary",
                       at < t ? 0xffe8def8 : 0xff6750a4));
  }
  u_push(parts, slider_part(scope, "ziran-slider-handle",
                            "position:absolute;top:2px;width:4px;height:44px;"
                            "border-radius:2px",
                            slider_at(t, 2, -2), "primary", 0xff6750a4));
  u_push(parts, input);
  zx_value face = u_node("div", "ziran-slider-face", parts);
  u_attr(
      face, "style",
      layout_modifier(zxv_string(enabled ? "position:relative;width:100%;min-width:0;"
                                           "height:48px"
                                         : "position:relative;width:100%;min-width:0;"
                                           "height:48px;opacity:.38"),
                      options));
  return face;
}

static zx_value emit_control(zx_value scope, zx_value site, zx_value options,
                             zx_value variant) {
  double fraction = 0, count = 0;
  int slider = u_is(variant, "slider"), checkbox = u_is(variant, "checkbox");
  const char *name = slider     ? "ziran-slider"
                     : checkbox ? "ziran-checkbox"
                                : "ziran-switch";
  zx_value node = u_node("input", name, zxv_undefined());
  zx_value id =
      remember(scope, site, zxv_array(), zxv_bind(outlined_id, scope), zxv_undefined());
  u_attr(node, "id", id);
  int enabled = !zxv_equal(u_get(options, "enabled"), zxv_boolean(0));
  zx_value change =
      slider ? u_get(options, "onValueChange") : u_get(options, "onCheckedChange");
  if (!u_is_function(change) && !(u_is_null(change) && !slider)) {
    zxv_throw(zxv_string("Missing control change callback"));
  }
  control_semantics(node, options);
  if (slider) {
    zx_value range = u_get(options, "valueRange"), steps = u_get(options, "steps"),
             current = u_get(options, "value");
    double low = 0, high = 1;
    if (!u_is_undefined(range)) {
      if (!zxv_is_array(range) || u_length(range) != 2) {
        zxv_throw(zxv_string("Invalid Slider range"));
      }
      low = zxv_as_number(u_at(range, 0));
      high = zxv_as_number(u_at(range, 1));
    }
    count = u_is_undefined(steps) ? 0 : zxv_as_number(steps);
    if (!isfinite(low) || !isfinite(high) || high < low || !isfinite(count) ||
        count < 0 || floor(count) != count || !zxv_is_number(current)) {
      zxv_throw(zxv_string("Invalid Slider dimensions"));
    }
    double value = zxv_as_number(current);
    value = value < low ? low : value > high ? high : value;
    fraction = high > low ? (value - low) / (high - low) : 0;
    u_attr(node, "type", zxv_string("range"));
    u_attr(node, "min", zxv_to_string(zxv_number(low)));
    u_attr(node, "max", zxv_to_string(zxv_number(high)));
    u_attr(node, "value", zxv_to_string(zxv_number(value)));
    u_attr(node, "step",
           count && high > low ? zxv_to_string(zxv_number((high - low) / (count + 1)))
                               : zxv_string("any"));
    u_attr(
        node, "style",
        zxv_string("position:absolute;left:0;top:0;width:100%;min-width:0;height:48px;"
                   "margin:0;opacity:0"));
    if (enabled) {
      u_attr(node, "onInput", change);
      zx_value done = u_get(options, "onValueChangeFinished");
      if (u_is_function(done)) {
        u_attr(node, "onChange", done);
      }
    }
  } else {
    u_attr(node, "type", zxv_string("checkbox"));
    u_attr(node, "role", zxv_string(checkbox ? "checkbox" : "switch"));
    u_attr(node, "checked", u_get(options, "checked"));
    if (checkbox) {
      zx_value style = zxv_string("width:20px;height:20px;margin:14px");
      if (u_is_null(change)) {
        // The enclosing toggleable row owns focus and activation.
        u_attr(node, "aria-hidden", zxv_string("true"));
        style = zxv_string("width:20px;height:20px;margin:2px;pointer-events:none");
      }
      style = role_style(scope, style, ";accent-color:", "primary", 0xff6750a4);
      style = role_style(scope, style, ";color:", "onPrimary", 0xffffffff);
      style =
          role_style(scope, style, ";border-color:", "onSurfaceVariant", 0xff49454f);
      u_attr(node, "style", layout_modifier(style, options));
    } else {
      u_attr(
          node, "style",
          zxv_string("position:absolute;left:0;top:0;width:52px;height:32px;margin:0;"
                     "opacity:0"));
    }
    if (u_is_null(change)) {
      enabled = 0;
    }
    if (enabled) {
      u_attr(node, "onChange", change);
    }
  }
  u_attr(node, "disabled", zxv_boolean(!enabled));
  if (slider) {
    node = slider_face(scope, options, node, fraction, count, enabled);
  } else if (!checkbox) {
    node = switch_face(scope, options, node, zxv_truth(u_get(options, "checked")),
                       enabled);
  }
  emit_node(scope, node);
  return zxv_undefined();
}

static zx_value text_option(zx_value options, zx_value base, const char *name) {
  zx_value key = zxv_string(name), value = zxv_get(options, key);
  if ((u_is_undefined(value) || u_is_null(value)) && u_is_object(base)) {
    value = zxv_get(base, key);
  }
  return value;
}

static zx_value text_metric(zx_value style, zx_value value, const char *prop,
                            const char *unit) {
  if (u_is_undefined(value) || u_is_null(value)) {
    return style;
  }
  if (!zxv_is_number(value) || !isfinite(zxv_as_number(value))) {
    zxv_throw(zxv_string("Invalid text metric"));
  }
  return u_number_suffix(u_suffix(style, prop), zxv_as_number(value), unit);
}

static zx_value emit_text(zx_value scope, zx_value options) {
  zx_value text = u_get(options, "text");
  if (!zxv_is_string(text)) {
    zxv_throw(zxv_string("Expected a string for Text"));
  }
  zx_value base = u_get(options, "style");
  if (u_is_undefined(base)) {
    base = default_text_style(scope);
  }
  zx_value style = zxv_string("display:block;min-width:0");
  zx_value color = text_option(options, base, "color");
  if (!u_is_undefined(color)) {
    style = material_color(u_suffix(style, ";color:"), color);
  }
  double scale = font_scale(scope);
  zx_value size = text_option(options, base, "fontSize"),
           height = text_option(options, base, "lineHeight"),
           spacing = text_option(options, base, "letterSpacing");
  /* Compose trims the first and last line to the font, so a style's smaller line height
   * never cuts large text. */
  if (u_is_undefined(u_get(options, "lineHeight")) && zxv_is_number(height) &&
      zxv_is_number(size) && zxv_as_number(height) < zxv_as_number(size) * 1.2) {
    height = zxv_number(ceil(zxv_as_number(size) * 1.2));
  }
  /* Lines grow with their letters. */
  if (zxv_is_number(height)) {
    double line = zxv_as_number(height);
    double letters = zxv_is_number(size) ? zxv_as_number(size) : 0;
    height = zxv_number(
        letters > 0 ? round(line / letters * scaled_size(letters, scale) * 1e4) / 1e4
                    : scaled_size(line, scale));
  }
  if (zxv_is_number(size)) {
    size = zxv_number(scaled_size(zxv_as_number(size), scale));
  }
  if (zxv_is_number(spacing)) {
    spacing = zxv_number(scaled_size(zxv_as_number(spacing), scale));
  }
  style = text_metric(style, size, ";font-size:", "px");
  style =
      text_metric(style, text_option(options, base, "fontWeight"), ";font-weight:", "");
  style = text_metric(style, spacing, ";letter-spacing:", "px");
  style = text_metric(style, height, ";line-height:", "px");
  zx_value alignment = text_option(options, base, "textAlign");
  if (zxv_is_string(alignment)) {
    style = zxv_concat(u_suffix(style, ";text-align:"), alignment);
  }
  zx_value overflow = u_get(options, "overflow"), wrap = u_get(options, "softWrap");
  double min = text_lines(u_get(options, "minLines"), 1),
         max = text_lines(u_get(options, "maxLines"), 2147483647);
  if (min > max) {
    zxv_throw(zxv_string("Text minLines exceeds maxLines"));
  }
  if (min > 1) {
    if (!zxv_is_number(height)) {
      zxv_throw(zxv_string("Text minLines needs resolved line height"));
    }
    style = u_number_suffix(u_suffix(style, ";min-height:"),
                            min * zxv_as_number(height), "px");
  }
  if (max == 1 || (!u_is_undefined(wrap) && !zxv_truth(wrap))) {
    style = u_suffix(style, ";white-space:nowrap");
  } else {
    style = u_suffix(style, ";white-space:pre-wrap");
  }
  if (!u_is(overflow, "visible") &&
      (max < 2147483647 || (!u_is_undefined(wrap) && !zxv_truth(wrap)))) {
    style = u_suffix(style, ";overflow:hidden");
    if (u_is(overflow, "ellipsis")) {
      style = u_suffix(style, ";text-overflow:ellipsis");
    }
    if (max > 1 && max < 2147483647) {
      style = u_number_suffix(u_suffix(style, ";line-clamp:"), max, "");
    }
  }
  zx_value node = u_node("span", "ziran-material-text", text);
  u_attr(node, "style", layout_modifier(style, options));
  control_semantics(node, options);
  emit_node(scope, node);
  return zxv_undefined();
}

static zx_value selection_color(zx_value style, const char *property, zx_value colors,
                                const char *role, zx_value theme) {
  zx_value color =
      u_is_object(colors) ? zxv_get(colors, zxv_string(role)) : zxv_undefined();
  if (u_is_undefined(color)) {
    color = theme;
  }
  return u_is_undefined(color) ? style
                               : material_color(u_suffix(style, property), color);
}

static zx_value emit_navigation(zx_value scope, zx_value site, zx_value options) {
  zx_value content = u_get(options, "content");
  if (!u_is_function(content)) {
    zxv_throw(zxv_string("Navigation bar requires content"));
  }
  zx_value style =
      zxv_string("display:flex;align-items:center;width:100%;min-height:80px;gap:8px");
  style = selection_color(style, ";background:", options, "containerColor",
                          material_role(scope, "surfaceContainer"));
  style = selection_color(style, ";color:", options, "contentColor",
                          material_role(scope, "onSurface"));
  zx_value elevation = u_get(options, "tonalElevation");
  if (!u_is_undefined(elevation) && zxv_as_number(elevation) != 0) {
    zxv_throw(zxv_string("Unsupported navigation tonal elevation"));
  }
  zx_value receiver = u_get(scope, "rowReceiver");
  if (u_is_undefined(receiver)) {
    receiver = zxv_record("axis", zxv_string("row"));
    u_set(scope, "rowReceiver", receiver);
  }
  zx_value body = layout_slot(scope, site, zxv_string("navigation"), content, receiver);
  zx_value node = u_node("nav", "ziran-navigation", body);
  u_attr(node, "role", zxv_string("tablist"));
  u_attr(node, "style", layout_modifier(style, options));
  control_semantics(node, options);
  emit_node(scope, node);
  return zxv_undefined();
}

static zx_value emit_selection(zx_value scope, zx_value site, zx_value options,
                               int chip) {
  zx_value action = u_get(options, "onClick"), active = u_get(options, "enabled"),
           chosen = u_get(options, "selected");
  if (!u_is_function(action) ||
      (!zxv_equal(chosen, zxv_boolean(0)) && !zxv_equal(chosen, zxv_boolean(1)))) {
    zxv_throw(zxv_string("Expected selected and onClick"));
  }
  int enabled = u_is_undefined(active) || zxv_truth(active),
      selected = zxv_truth(chosen);
  zx_value colors = u_get(options, "colors"), body = zxv_array();
  zx_value style =
      zxv_string(chip ? "display:flex;align-items:center;gap:8px;min-height:32px;"
                        "margin:8px 0;box-sizing:border-box;padding:0 16px"
                      : "display:flex;flex-direction:column;align-items:center;justify-"
                        "content:center;flex:1;min-width:0;gap:4px;min-height:64px;"
                        "background:transparent;border:none");
  if (chip) {
    zx_value shapes = material_value(scope, zxv_string("shapes")),
             shape = u_is_object(shapes) ? u_get(shapes, "small") : zxv_undefined();
    style = material_dimension(u_suffix(style, ";border-radius:"),
                               u_is_undefined(shape) ? zxv_number(8) : shape);
    if (selected) {
      style = u_suffix(
          style,
          ";border:none;background:var(--md-sys-color-secondary-container,#e8def8)");
    } else {
      style = u_suffix(outline_border(scope, style), ";background:transparent");
    }
    if (selected) {
      style = selection_color(style, ";background:", colors, "containerColor",
                              material_role(scope, "secondaryContainer"));
    }
    zx_value leading =
        outlined_slot(scope, site, options, zxv_string("leadingIcon"), NULL);
    if (zxv_truth(leading)) {
      u_push(body, leading);
    }
  } else {
    zx_value icon = outlined_slot(scope, site, options, zxv_string("icon"), NULL);
    if (u_is_undefined(icon)) {
      zxv_throw(zxv_string("Navigation item requires icon"));
    }
    zx_value part = u_node("div", "ziran-navigation-icon", icon);
    zx_value pill = zxv_string("display:flex;align-items:center;justify-content:center;"
                               "width:64px;height:32px;border-radius:16px");
    if (selected) {
      pill =
          u_suffix(pill, ";background:var(--md-sys-color-secondary-container,#e8def8)");
      pill = selection_color(pill, ";background:", colors, "indicatorColor",
                             material_role(scope, "secondaryContainer"));
    }
    pill = selection_color(
        pill, ";color:", colors,
        !enabled   ? "disabledIconColor"
        : selected ? "selectedIconColor"
                   : "unselectedIconColor",
        material_role(scope, selected ? "onSecondaryContainer" : "onSurfaceVariant"));
    u_attr(part, "style", pill);
    u_push(body, part);
  }
  zx_value always = u_get(options, "alwaysShowLabel");
  if (chip || selected || u_is_undefined(always) || zxv_truth(always)) {
    zx_value label = outlined_slot(scope, site, options, zxv_string("label"),
                                   chip ? "labelLarge" : "labelMedium");
    if (!u_is_undefined(label)) {
      u_push(body, label);
    } else if (chip) {
      zxv_throw(zxv_string("FilterChip requires label"));
    }
  }
  if (chip) {
    zx_value trailing =
        outlined_slot(scope, site, options, zxv_string("trailingIcon"), NULL);
    if (zxv_truth(trailing)) {
      u_push(body, trailing);
    }
  }
  style = selection_color(
      style, ";color:", colors,
      !enabled   ? "disabledTextColor"
      : selected ? "selectedTextColor"
                 : "unselectedTextColor",
      material_role(scope, selected ? (chip ? "onSecondaryContainer" : "onSurface")
                                    : "onSurfaceVariant"));
  zx_value node =
      u_node("button", chip ? "ziran-filter-chip" : "ziran-destination", body);
  u_attr(node, "type", zxv_string("button"));
  if (chip) {
    u_attr(node, "aria-pressed", zxv_string(selected ? "true" : "false"));
  } else {
    u_attr(node, "role", zxv_string("tab"));
    u_attr(node, "aria-selected", zxv_string(selected ? "true" : "false"));
  }
  if (enabled) {
    u_attr(node, "onClick", action);
  } else {
    u_attr(node, "disabled", zxv_boolean(1));
    if (!u_is_object(colors) || u_is_undefined(u_get(colors, "disabledTextColor"))) {
      style = u_suffix(style, ";opacity:0.38");
    }
  }
  u_attr(node, "style", layout_modifier(style, options));
  control_semantics(node, options);
  emit_node(scope, node);
  return zxv_undefined();
}

/* Redraw after measurement and on state updates. Layout reports logical units
 * in the same coordinate space as the host vector renderer. */
static zx_value canvas_initial(zx_value unused, zx_value args) {
  (void)unused;
  (void)args;
  return mutable_state(zxv_null());
}

static zx_value canvas_resize(zx_value state, zx_value args) {
  zx_value box = u_at(args, 0), prev = read_state(zxv_null(), state);
  double width = u_num(box, "width"), height = u_num(box, "height");
  if (u_is_object(prev) && u_num(prev, "width") == width &&
      u_num(prev, "height") == height) {
    return zxv_boolean(0);
  }
  return write_state(state, zxv_record("width", zxv_number(width), "height",
                                       zxv_number(height), "minDimension",
                                       zxv_number(fmin(width, height)), "maxDimension",
                                       zxv_number(fmax(width, height))));
}

/* Premultiplied interpolation, as the renderer and Android's shaders use. */
static zx_value gradient_color(zx_value colors, double at) {
  size_t last = u_length(colors) - 1;
  double place = fmin(fmax(at, 0), 1) * (double)last;
  size_t i = (size_t)fmin(floor(place), (double)last - 1);
  double t = place - (double)i, sum[4] = {0};
  for (size_t k = 0; k < 2; k++) {
    uint32_t color = (uint32_t)zxv_as_number(u_at(colors, i + k));
    double weight = k ? t : 1 - t, alpha = color >> 24;
    sum[3] += weight * alpha;
    for (int c = 0; c < 3; c++) {
      sum[c] += weight * alpha * ((color >> (16 - 8 * c)) & 255);
    }
  }
  uint32_t mixed = (uint32_t)lround(sum[3]) << 24;
  for (int c = 0; c < 3 && sum[3] > 0; c++) {
    mixed |= (uint32_t)lround(sum[c] / sum[3]) << (16 - 8 * c);
  }
  return material_color(zxv_string(""), zxv_number(mixed));
}

static double brush_number(zx_value value, double initial) {
  double number = u_is_undefined(value) ? initial : zxv_as_number(value);
  if (!isfinite(number)) {
    zxv_throw(zxv_string("Invalid gradient dimension"));
  }
  return number;
}

/* Fill a circle with a CSS gradient layer. The box has whole edges around the
 * circle, while the gradient keeps its exact center and radius. One pixel of
 * falloff smooths the rim. Compose does not clip drawing to the canvas. */
static zx_value canvas_gradient(zx_value op, zx_value size) {
  zx_value brush = u_get(op, "color"), colors = u_get(brush, "colors"),
           center = u_get(op, "center"), origin = u_get(brush, "center");
  if (!u_is(u_get(op, "kind"), "circle") || !u_is_undefined(u_get(op, "style"))) {
    zxv_throw(zxv_string("Canvas brushes support filled circles"));
  }
  size_t count = zxv_is_array(colors) ? u_length(colors) : 0;
  if (count < 2) {
    zxv_throw(zxv_string("A gradient requires at least two colors"));
  }
  double middle_x = u_num(size, "width") / 2, middle_y = u_num(size, "height") / 2,
         half = u_num(size, "minDimension") / 2;
  double x = u_is_object(center) ? u_num(center, "x") : middle_x,
         y = u_is_object(center) ? u_num(center, "y") : middle_y;
  if (x != (u_is_object(origin) ? u_num(origin, "x") : middle_x) ||
      y != (u_is_object(origin) ? u_num(origin, "y") : middle_y)) {
    zxv_throw(zxv_string("Canvas brushes require the center of the circle"));
  }
  double radius = brush_number(u_get(op, "radius"), half),
         extent = brush_number(u_get(brush, "radius"), half);
  if (radius <= 0) {
    return zxv_undefined();
  }
  if (extent <= 0) {
    zxv_throw(zxv_string("A gradient radius must be positive"));
  }
  double rim = fmax(radius - 0.5, 0), left = floor(x - radius) - 1,
         top = floor(y - radius) - 1;
  zx_value style = u_number_suffix(zxv_string("position:absolute;left:"), left, "px;");
  style = u_number_suffix(u_suffix(style, "top:"), top, "px;");
  style =
      u_number_suffix(u_suffix(style, "width:"), ceil(x + radius) + 1 - left, "px;");
  style =
      u_number_suffix(u_suffix(style, "height:"), ceil(y + radius) + 1 - top, "px;");
  style = u_number_suffix(u_suffix(style, "background:radial-gradient(circle "),
                          radius + 1, "px at ");
  style = u_number_suffix(u_number_suffix(style, x - left, "px "), y - top, "px");
  for (size_t i = 0; i < count; i++) {
    double at = extent * (double)i / (double)(count - 1);
    if (at < rim) {
      style = material_color(u_suffix(style, ","), u_at(colors, i));
      style = u_number_suffix(u_suffix(style, " "), at, "px");
    }
  }
  style = zxv_concat(u_suffix(style, ","), gradient_color(colors, rim / extent));
  style = u_number_suffix(u_suffix(style, " "), rim, "px,transparent ");
  zx_value node = u_node("div", "", zxv_undefined());
  u_attr(node, "style", u_number_suffix(style, radius + 0.5, "px)"));
  return node;
}

static zx_value canvas_shape(zx_value op, zx_value size, zx_value paint) {
  zx_value kind = u_get(op, "kind");
  if (!u_is(kind, "line") && !u_is(kind, "circle") && !u_is(kind, "rect")) {
    zxv_throw(zxv_string("Unknown canvas command"));
  }
  zx_value node = u_node(u_is(kind, "line")     ? "line"
                         : u_is(kind, "circle") ? "circle"
                                                : "rect",
                         "", zxv_undefined());
  zx_value stroke = u_get(op, "style");
  if (u_is(kind, "line")) {
    zx_value a = u_get(op, "start"), b = u_get(op, "end"), cap = u_get(op, "cap");
    u_attr(node, "x1", u_get(a, "x"));
    u_attr(node, "y1", u_get(a, "y"));
    u_attr(node, "x2", u_get(b, "x"));
    u_attr(node, "y2", u_get(b, "y"));
    stroke = u_get(op, "strokeWidth");
    if (u_is_undefined(stroke)) {
      stroke = zxv_number(0);
    }
    if (zxv_is_string(cap)) {
      u_attr(node, "stroke-linecap", cap);
    }
  } else if (u_is(kind, "circle")) {
    zx_value center = u_get(op, "center"), radius = u_get(op, "radius");
    u_attr(node, "cx",
           u_is_object(center) ? u_get(center, "x")
                               : zxv_number(u_num(size, "width") / 2));
    u_attr(node, "cy",
           u_is_object(center) ? u_get(center, "y")
                               : zxv_number(u_num(size, "height") / 2));
    u_attr(node, "r",
           u_is_undefined(radius) ? zxv_number(u_num(size, "minDimension") / 2)
                                  : radius);
  } else {
    zx_value start = u_get(op, "topLeft"), extent = u_get(op, "size");
    double x = u_is_object(start) ? u_num(start, "x") : 0,
           y = u_is_object(start) ? u_num(start, "y") : 0;
    u_attr(node, "x", zxv_number(x));
    u_attr(node, "y", zxv_number(y));
    u_attr(node, "width",
           u_is_object(extent) ? u_get(extent, "width")
                               : zxv_number(u_num(size, "width") - x));
    u_attr(node, "height",
           u_is_object(extent) ? u_get(extent, "height")
                               : zxv_number(u_num(size, "height") - y));
  }
  if (zxv_is_number(stroke)) {
    u_attr(node, "fill", zxv_string("none"));
    u_attr(node, "stroke", paint);
    u_attr(node, "stroke-width", zxv_as_number(stroke) == 0 ? zxv_number(1) : stroke);
  } else {
    u_attr(node, "fill", paint);
  }
  return node;
}

/* A pointer sequence belongs to its input keys, even across chart redraws. */
static zx_value canvas_pointer_init(zx_value unused, zx_value args) {
  (void)unused;
  (void)args;
  return zxv_object();
}

static zx_value canvas_pointer_dispose(zx_value unused, zx_value args) {
  (void)unused;
  u_set(u_at(args, 0), "closed", zxv_boolean(1));
  return zxv_undefined();
}

static zx_value canvas_pointer(zx_value capture, zx_value args) {
  zx_value gesture = u_get(capture, "gesture"), phase = u_get(capture, "phase");
  if (zxv_truth(u_get(gesture, "closed"))) {
    return zxv_boolean(0);
  }
  if (u_is(phase, "cancel")) {
    u_set(gesture, "down", zxv_boolean(0));
    return zxv_boolean(0);
  }
  zx_value event = u_at(args, 0),
           size = read_state(zxv_null(), u_get(capture, "state"));
  if (!u_is_object(size) || u_num(size, "width") <= 0 || u_num(size, "height") <= 0) {
    return zxv_boolean(0);
  }
  double x = u_num(event, "offsetX"), y = u_num(event, "offsetY");
  if (u_is(phase, "down")) {
    u_set(gesture, "down", zxv_boolean(1));
    u_set(gesture, "dragging", zxv_boolean(0));
    u_set(gesture, "x", zxv_number(x));
    u_set(gesture, "y", zxv_number(y));
    return zxv_boolean(0);
  }
  if (!zxv_truth(u_get(gesture, "down"))) {
    return zxv_boolean(0);
  }
  zx_value options = u_get(capture, "options"), drag = u_get(options, "horizontalDrag"),
           tap = u_get(options, "tap");
  double dx = x - u_num(gesture, "x"), dy = y - u_num(gesture, "y");
  int dragging = zxv_truth(u_get(gesture, "dragging")), up = u_is(phase, "up");
  if (up) {
    u_set(gesture, "down", zxv_boolean(0));
  }
  if (!dragging && (fabs(dx) > 8 || fabs(dy) > 8)) {
    if (!u_is_function(drag) || fabs(dx) <= fabs(dy) || up) {
      u_set(gesture, "down", zxv_boolean(0));
      return zxv_boolean(0);
    }
    dragging = 1;
    u_set(gesture, "dragging", zxv_boolean(1));
    dx -= copysign(8, dx);
  }
  zx_value point = zxv_record("x", zxv_number(x), "y", zxv_number(y));
  if (dragging && !up && dx != 0) {
    u_set(gesture, "x", zxv_number(x));
    zxv_call2(drag, size, zxv_record("position", point, "delta", zxv_number(dx)));
    return zxv_boolean(1);
  } else if (up && !dragging && u_is_function(tap) && x >= 0 && y >= 0 &&
             x < u_num(size, "width") && y < u_num(size, "height")) {
    zxv_call2(tap, size, point);
    return zxv_boolean(1);
  }
  return zxv_boolean(0);
}

static void canvas_layer(zx_value children, zx_value size, zx_value shapes) {
  zx_value bounds =
      u_number_suffix(u_number_suffix(zxv_string("0 0 "), u_num(size, "width"), " "),
                      u_num(size, "height"), "");
  zx_value props = zxv_record("viewBox", bounds, "width", u_get(size, "width"),
                              "height", u_get(size, "height"), "style",
                              zxv_string("position:absolute;top:0;left:0"));
  u_push(children, u_element(zxv_string("svg"), props, shapes));
}

static zx_value emit_canvas(zx_value scope, zx_value site, zx_value options) {
  zx_value state = remember(scope, site, zxv_array(),
                            zxv_bind(canvas_initial, zxv_null()), zxv_undefined());
  zx_value size = read_state(scope, state), children = zxv_array();
  if (u_is_object(size) && u_num(size, "width") > 0 && u_num(size, "height") > 0) {
    zx_value commands = zxv_array(),
             center = zxv_record("x", zxv_number(u_num(size, "width") / 2), "y",
                                 zxv_number(u_num(size, "height") / 2));
    zxv_call1(u_get(options, "onDraw"),
              zxv_record("size", size, "center", center, "commands", commands));
    zx_value shapes = zxv_array();
    /* Later commands paint over earlier ones, across both kinds of layer. */
    for (size_t i = 0; i < u_length(commands); i++) {
      zx_value op = u_at(commands, i), color = u_get(op, "color");
      if (!u_is_object(color)) {
        u_push(shapes, canvas_shape(op, size, material_color(zxv_string(""), color)));
        continue;
      }
      zx_value circle = canvas_gradient(op, size);
      if (!u_is_undefined(circle)) {
        if (u_length(shapes)) {
          canvas_layer(children, size, shapes);
          shapes = zxv_array();
        }
        u_push(children, circle);
      }
    }
    if (u_length(shapes) || !u_length(children)) {
      canvas_layer(children, size, shapes);
    }
  }
  zx_value surface = u_element(
      zxv_string("div"),
      zxv_record("style", zxv_string("position:relative;width:100%;height:100%"),
                 "onLayout", zxv_bind(canvas_resize, state)),
      children);
  if (u_is_function(u_get(options, "tap")) ||
      u_is_function(u_get(options, "horizontalDrag"))) {
    zx_value keys = u_get(options, "pointerKeys");
    zx_value gesture = remember(scope, u_suffix(site, "/pointer"),
                                u_is_undefined(keys) ? zxv_array() : keys,
                                zxv_bind(canvas_pointer_init, zxv_null()),
                                zxv_bind(canvas_pointer_dispose, zxv_null()));
    const char *events[] = {"onPointerDown", "onPointerMove", "onPointerUp",
                            "onPointerCancel"};
    const char *phases[] = {"down", "move", "up", "cancel"};
    u_attr(surface, "pointerYields", zxv_boolean(1));
    for (int i = 0; i < 4; i++) {
      zx_value capture = zxv_record("state", state, "gesture", gesture, "options",
                                    options, "phase", zxv_string(phases[i]));
      u_attr(surface, events[i], zxv_bind(canvas_pointer, capture));
    }
  }
  zx_value node = u_node("div", "ziran-canvas", surface);
  control_semantics(node, options);
  u_attr(node, "style", layout_modifier(zxv_string("box-sizing:border-box"), options));
  emit_node(scope, node);
  return zxv_undefined();
}

/* Each path retains its own nonzero fill. Merging paths would erase overlapping
 * contours of separate shapes. All supported Material vectors use a 24-unit box. */
static zx_value emit_image(zx_value scope, zx_value options) {
  zx_value painter = u_get(options, "painter"), scale = u_get(options, "contentScale"),
           description = u_get(options, "contentDescription");
  if (!u_is_object(painter) || !zxv_is_number(u_get(painter, "__ziranResource")) ||
      (!u_is_null(description) && !zxv_is_string(description))) {
    zxv_throw(zxv_string("Image requires a resource and a nullable description"));
  }
  const char *fit = u_is_undefined(scale) || u_is(scale, "fit") ? "contain"
                    : u_is(scale, "crop")                       ? "cover"
                    : u_is(scale, "fill-bounds")                ? "fill"
                                                                : NULL;
  if (!fit) {
    zxv_throw(zxv_string("Unsupported image content scale"));
  }
  const char *horizontal[] = {"left", "center", "right"};
  const char *vertical[] = {" top", " center", " bottom"};
  size_t index = alignment_index(u_get(options, "alignment"), 4);
  zx_value style = u_suffix(zxv_string("display:block;object-fit:"), fit);
  style = u_suffix(u_suffix(style, ";object-position:"), horizontal[index % 3]);
  style = u_suffix(style, vertical[index / 3]);
  zx_value node = u_node("img", "", zxv_undefined());
  u_attr(node, "src", painter);
  u_attr(node, "style", layout_modifier(style, options));
  u_attr(node, "alt", u_is_null(description) ? zxv_string("") : description);
  if (u_is_null(description) && !zxv_is_string(u_get(options, "description"))) {
    u_attr(node, "aria-hidden", zxv_string("true"));
  }
  control_semantics(node, options);
  emit_node(scope, node);
  return zxv_undefined();
}

static zx_value emit_icon(zx_value scope, zx_value options) {
  zx_value paths = u_get(options, "imageVector"),
           description = u_get(options, "contentDescription"),
           tint = u_get(options, "tint");
  if (!zxv_is_array(paths) || !u_length(paths) ||
      (!u_is_null(description) && !zxv_is_string(description))) {
    zxv_throw(zxv_string("Icon requires vector paths and a nullable description"));
  }
  zx_value paint =
      u_is_undefined(tint) ? zxv_string("currentColor") : material_color_string(tint);
  zx_value children = zxv_array();
  for (size_t i = 0; i < u_length(paths); i++) {
    zx_value data = u_at(paths, i);
    if (!zxv_is_string(data)) {
      zxv_throw(zxv_string("Expected vector path data"));
    }
    zx_value path = u_node("path", "", zxv_undefined());
    u_attr(path, "d", data);
    u_attr(path, "fill", paint);
    u_push(children, path);
  }
  zx_value props = zxv_record(
      "viewBox", zxv_string("0 0 24 24"), "style",
      layout_modifier(zxv_string("width:24px;height:24px;flex-shrink:0"), options));
  zx_value icon = u_element(zxv_string("svg"), props, children);
  if (zxv_is_string(description)) {
    u_attr(icon, "role", zxv_string("img"));
    u_attr(icon, "aria-label", description);
  } else if (!zxv_is_string(u_get(options, "description"))) {
    u_attr(icon, "aria-hidden", zxv_string("true"));
  }
  control_semantics(icon, options);
  emit_node(scope, icon);
  return zxv_undefined();
}

static zx_value emit_linear_progress(zx_value scope, zx_value options) {
  zx_value progress = u_get(options, "progress");
  if (!u_is_function(progress)) {
    zxv_throw(zxv_string("LinearProgressIndicator requires progress"));
  }
  zx_value current = zxv_call0(progress);
  if (!zxv_is_number(current) || !isfinite(zxv_as_number(current))) {
    zxv_throw(zxv_string("Expected finite LinearProgressIndicator progress"));
  }
  double value = zxv_as_number(current);
  value = value < 0 ? 0 : value > 1 ? 1 : value;

  zx_value color = u_get(options, "color"), track = u_get(options, "trackColor");
  if (u_is_undefined(color)) {
    color = material_role(scope, "primary");
  }
  if (u_is_undefined(track)) {
    track = material_role(scope, "secondaryContainer");
  }
  zx_value fill = u_node("div", "ziran-linear-progress-fill", zxv_undefined());
  zx_value style = u_number_suffix(zxv_string("height:100%;border-radius:999px;width:"),
                                   value * 100, "%;background:");
  style = u_is_undefined(color) ? u_suffix(style, "var(--md-sys-color-primary,#6750a4)")
                                : material_color(style, color);
  u_attr(fill, "style", style);

  zx_value node = u_node("div", "ziran-linear-progress", fill);
  style = zxv_string("width:240px;max-width:100%;height:4px;border-radius:999px;"
                     "overflow:hidden;background:");
  style = u_is_undefined(track)
              ? u_suffix(style, "var(--md-sys-color-secondary-container,#e8def8)")
              : material_color(style, track);
  u_attr(node, "style", layout_modifier(style, options));
  control_semantics(node, options);
  u_attr(node, "role", zxv_string("progressbar"));
  u_attr(node, "aria-valuemin", zxv_string("0"));
  u_attr(node, "aria-valuemax", zxv_string("1"));
  u_attr(node, "aria-valuenow", zxv_to_string(zxv_number(value)));
  emit_node(scope, node);
  return zxv_undefined();
}

/* Material's single-line snackbar. The host's modifier surrounds its margin. */
static zx_value emit_snackbar(zx_value scope, zx_value site, zx_value options) {
  zx_value bg = material_role(scope, "inverseSurface"),
           fg = material_role(scope, "inverseOnSurface");
  zx_value style = zxv_string(
      "box-sizing:border-box;width:100%;max-width:600px;min-height:48px;padding:14px "
      "16px;border-radius:4px;letter-spacing:0.2px;"
      "box-shadow:0 3px 5px rgba(0,0,0,0.3);font-size:");
  double scale = font_scale(scope);
  style = u_number_suffix(style, scaled_size(14, scale), "px;line-height:");
  style = u_number_suffix(style, 20 / 14.0 * scaled_size(14, scale), "px;background:");
  style = material_color(style, u_is_undefined(bg) ? zxv_number(0xffe6e0e9) : bg);
  style = material_color(u_suffix(style, ";color:"),
                         u_is_undefined(fg) ? zxv_number(0xff322f35) : fg);
  zx_value body = u_get(options, "text"), trailing = u_get(options, "trailingContent");
  if (u_is_function(trailing)) {
    zx_value message = u_node("span", "", body);
    u_attr(message, "style", zxv_string("flex:1;min-width:0"));
    zx_value actions = styled_slot(scope, site, zxv_string("trailingContent"), trailing,
                                   "labelLarge", zxv_undefined());
    zx_value controls = u_node("div", "", actions);
    u_attr(controls, "style", zxv_string("display:flex;align-items:center"));
    body = zxv_list(message, controls);
    style = u_suffix(style,
                     ";display:flex;align-items:center;gap:8px;padding:0 8px 0 16px");
  }
  zx_value bar = u_element(zxv_string("div"),
                           zxv_record("className", zxv_string("ziran-snackbar")),
                           u_is_function(trailing) ? body : zxv_list(body));
  u_attr(bar, "style", style);
  u_attr(bar, "role", zxv_string("status"));
  u_attr(bar, "aria-live", zxv_string("polite"));
  zx_value node = u_node("div", "", bar);
  u_attr(node, "style",
         layout_modifier(zxv_string("box-sizing:border-box;width:100%;padding:12px;"
                                    "display:flex;justify-content:center"),
                         options));
  emit_node(scope, node);
  return zxv_undefined();
}

static zx_value emit_material(zx_value scope, zx_value site, zx_value variant,
                              zx_value options) {
  check_active(scope);
  if (u_is(variant, "image")) {
    return emit_image(scope, options);
  }
  if (u_is(variant, "icon")) {
    return emit_icon(scope, options);
  }
  if (u_is(variant, "linear-progress")) {
    return emit_linear_progress(scope, options);
  }
  if (u_is(variant, "snackbar")) {
    return emit_snackbar(scope, site, options);
  }
  if (u_is(variant, "divider")) {
    zx_value thickness = u_get(options, "thickness"), color = u_get(options, "color");
    if (u_is_undefined(color)) {
      color = material_role(scope, "outlineVariant");
    }
    if (u_is_undefined(thickness)) {
      thickness = zxv_number(1);
    }
    zx_value style =
        material_dimension(zxv_string("width:100%;flex-shrink:0;height:"), thickness);
    style = u_suffix(style, ";background:");
    style = u_is_undefined(color)
                ? u_suffix(style, "var(--md-sys-color-outline-variant,#cac4d0)")
                : material_color(style, color);
    zx_value line = u_node("div", "ziran-divider-line", zxv_undefined());
    u_attr(line, "style", style);
    zx_value node = u_node("div", "ziran-divider", line);
    u_attr(node, "style",
           layout_modifier(zxv_string("width:100%;box-sizing:border-box"), options));
    u_attr(node, "role", zxv_string("separator"));
    control_semantics(node, options);
    emit_node(scope, node);
    return zxv_undefined();
  }
  if (u_is(variant, "text")) {
    return emit_text(scope, options);
  }
  if (u_is(variant, "canvas")) {
    return emit_canvas(scope, site, options);
  }
  if (u_is(variant, "switch") || u_is(variant, "slider") || u_is(variant, "checkbox")) {
    return emit_control(scope, site, options, variant);
  }
  if (u_is(variant, "navigation")) {
    return emit_navigation(scope, site, options);
  }
  if (u_is(variant, "destination") || u_is(variant, "filter")) {
    return emit_selection(scope, site, options, u_is(variant, "filter"));
  }
  int list = u_is(variant, "list-item"), card = u_is(variant, "card"),
      theme = u_is(variant, "theme");
  if (!list && !card && !theme && !u_is(variant, "surface")) {
    zxv_throw(zxv_string("Unknown Material component"));
  }
  zx_value fn = u_get(options, "content");
  if (!list && !u_is_function(fn)) {
    zxv_throw(zxv_string("Material content required"));
  }
  if (theme) {
    zx_value inputs = zxv_list(u_get(options, "colorScheme"), u_get(options, "shapes"),
                               u_get(options, "typography"), fn);
    return group_result(scope, site, variant, inputs, zxv_bind(draw_theme, inputs),
                        ORDINARY);
  }
  zx_value style =
      zxv_string(list   ? "display:flex;align-items:center;gap:16px;padding:8px "
                          "16px;min-height:56px;width:100%"
                 : card ? "display:flex;flex-direction:column;overflow:hidden"
                        : "display:grid;overflow:hidden");
  zx_value colors = u_get(options, "colors"), bg = u_get(options, "color"),
           fg = u_get(options, "contentColor");
  if (card && u_is_object(colors)) {
    bg = u_get(colors, "containerColor");
    fg = u_get(colors, "contentColor");
  }
  if (u_is_undefined(bg)) {
    bg = material_role(scope, card ? "surfaceContainerHighest" : "surface");
  }
  if (u_is_undefined(fg)) {
    fg = content_color_for(scope, bg);
  }
  if (!u_is_undefined(bg)) {
    style = material_color(u_suffix(style, ";background:"), bg);
  }
  if (!u_is_undefined(fg)) {
    style = material_color(u_suffix(style, ";color:"), fg);
  }
  zx_value shape = u_get(options, "shape");
  if (card && u_is_undefined(shape)) {
    zx_value shapes = material_value(scope, zxv_string("shapes"));
    if (u_is_object(shapes)) {
      shape = u_get(shapes, "medium");
    }
    if (u_is_undefined(shape)) {
      shape = zxv_number(12);
    }
  }
  if (!u_is_undefined(shape)) {
    style = material_dimension(u_suffix(style, ";border-radius:"), shape);
  }
  zx_value body = zxv_array();
  if (list) {
    list_content(scope, site, options, "leadingContent", NULL, body);
    zx_value labels = zxv_array();
    list_content(scope, site, options, "overlineContent", "labelSmall", labels);
    list_content(scope, site, options, "headlineContent", "bodyLarge", labels);
    list_content(scope, site, options, "supportingContent", "bodyMedium", labels);
    zx_value text =
        u_element(zxv_string("div"),
                  zxv_record("className", zxv_string("ziran-list-labels")), labels);
    u_attr(text, "style",
           zxv_string("display:flex;flex-direction:column;flex:1;min-width:0"));
    u_push(body, text);
    list_content(scope, site, options, "trailingContent", NULL, body);
  } else if (card) {
    zx_value receiver = u_get(scope, "columnReceiver");
    if (u_is_undefined(receiver)) {
      receiver = zxv_record("axis", zxv_string("column"));
      u_set(scope, "columnReceiver", receiver);
    }
    body = layout_slot(scope, site, variant, fn, receiver);
  } else {
    box_items(body, group_result(scope, site, variant, zxv_list(fn), fn, COLLECT));
  }
  zx_value node = u_element(zxv_string("div"),
                            zxv_record("className", zxv_string("ziran-material")),
                            zxv_is_array(body) ? body : u_children(body));
  u_attr(node, "style", layout_modifier(style, options));
  control_semantics(node, options);
  emit_node(scope, node);
  return zxv_undefined();
}

static zx_value emit_button(zx_value scope, zx_value site, zx_value variant,
                            zx_value options) {
  check_active(scope);
  int text = u_is(variant, "text"), outlined = u_is(variant, "outlined");
  int filled = u_is(variant, "filled"), tonal = u_is(variant, "tonal");
  int icon = u_is(variant, "icon");
  if (!icon && !text && !outlined && !filled && !tonal) {
    zxv_throw(zxv_string("Unknown Material button variant"));
  }
  zx_value action = u_get(options, "onClick"), content = u_get(options, "content");
  if (!u_is_function(action) || !u_is_function(content)) {
    zxv_throw(zxv_string("Button requires onClick and content"));
  }
  zx_value active = u_get(options, "enabled");
  if (!u_is_undefined(active) && !zxv_equal(active, zxv_boolean(0)) &&
      !zxv_equal(active, zxv_boolean(1))) {
    zxv_throw(zxv_string("Expected boolean button state"));
  }
  int enabled = u_is_undefined(active) || zxv_truth(active);
  zx_value colors = u_get(options, "colors"), background = zxv_undefined(),
           foreground = zxv_undefined();
  if (!u_is_undefined(colors)) {
    if (!u_is_object(colors)) {
      zxv_throw(zxv_string("Expected ButtonColors"));
    }
    background = enabled ? u_get(colors, "containerColor")
                         : u_get(colors, "disabledContainerColor");
    foreground =
        enabled ? u_get(colors, "contentColor") : u_get(colors, "disabledContentColor");
  }
  if (enabled && u_is_undefined(background) && (filled || tonal)) {
    background = material_role(scope, filled ? "primary" : "secondaryContainer");
  }
  if (!icon && enabled && u_is_undefined(foreground)) {
    foreground = material_role(scope, filled  ? "onPrimary"
                                      : tonal ? "onSecondaryContainer"
                                              : "primary");
  }
  zx_value style =
      zxv_string(icon ? "display:flex;align-items:center;justify-content:center;width:"
                        "48px;height:48px;box-sizing:border-box"
                      : "display:flex;align-items:center;justify-content:center;min-"
                        "height:40px;font-size:14px;font-weight:500");
  /* A Row can assign less than the Material default width to a weighted key. */
  zx_value modifier = u_get(options, "modifier");
  if (!icon) {
    int weighted = zxv_is_string(modifier) && u_contains(modifier, "flex-grow:");
    style = u_suffix(style, weighted ? ";min-width:0" : ";min-width:58px");
  }
  style = outlined ? outline_border(scope, style) : u_suffix(style, ";border:none");
  zx_value shape = u_get(options, "shape"), padding = u_get(options, "contentPadding");
  style = u_suffix(style, ";border-radius:");
  style = u_is_undefined(shape) ? u_suffix(style, "999px")
                                : material_dimension(style, shape);
  style = u_suffix(style, ";padding:");
  style = u_is_undefined(padding) ? u_suffix(style, icon   ? "0"
                                                    : text ? "10px 12px"
                                                           : "10px 24px")
                                  : material_dimension(style, padding);
  style = u_suffix(style, ";background:");
  if (!u_is_undefined(background)) {
    style = material_color(style, background);
  } else if (text || outlined || icon) {
    style = u_suffix(style, "transparent");
  } else if (!enabled) {
    zx_value color = material_role(scope, "onSurface");
    style = u_is_undefined(color) ? u_suffix(style, "rgba(29,27,32,0.12)")
                                  : material_color(style, faded(color, 31));
  } else {
    style = u_suffix(style, filled ? "var(--md-sys-color-primary,#6750a4)"
                                   : "var(--md-sys-color-secondary-container,#e8def8)");
  }
  style = u_suffix(style, ";color:");
  if (!u_is_undefined(foreground)) {
    style = material_color(style, foreground);
  } else if (icon) {
    style = u_suffix(style, enabled ? "inherit" : "inherit;opacity:0.38");
  } else if (!enabled) {
    zx_value color = material_role(scope, "onSurface");
    style = u_is_undefined(color) ? u_suffix(style, "rgba(29,27,32,0.38)")
                                  : material_color(style, faded(color, 97));
  } else if (tonal) {
    style = u_suffix(style, "var(--md-sys-color-on-secondary-container,#1d192b)");
  } else {
    style = u_suffix(style, filled ? "var(--md-sys-color-on-primary,#ffffff)"
                                   : "var(--md-sys-color-primary,#6750a4)");
  }
  /* Material lays a button out at least 48 dp high, unless its modifier sizes it. */
  if (!icon && !(zxv_is_string(modifier) && u_contains(modifier, "height:"))) {
    double label = u_is_undefined(padding) ? 20 + 20 * font_scale(scope) : 0;
    double height = label > 40 ? label : 40;
    style = u_number_suffix(u_suffix(style, ";margin:"),
                            height < 48 ? (48 - height) / 2 : 0, "px 0");
  }
  style = layout_modifier(style, options);
  zx_value receiver = u_get(scope, "rowReceiver");
  if (u_is_undefined(receiver)) {
    receiver = zxv_record("axis", zxv_string("row"));
    u_set(scope, "rowReceiver", receiver);
  }
  zx_value body = styled_slot(scope, site, zxv_string("button"), content,
                              icon ? NULL : "labelLarge", receiver);
  zx_value node = u_node("button", "ziran-button", body);
  u_attr(node, "type", zxv_string("button"));
  u_attr(node, "style", style);
  if (enabled) {
    u_attr(node, "onClick", action);
  } else {
    u_attr(node, "disabled", zxv_boolean(1));
  }
  control_semantics(node, options);
  emit_node(scope, node);
  return zxv_undefined();
}

static zx_value emit_alert_dialog(zx_value scope, zx_value site, zx_value options) {
  check_active(scope);
  zx_value dismiss = u_get(options, "onDismissRequest");
  if (!u_is_function(dismiss) || !u_is_function(u_get(options, "confirmButton"))) {
    zxv_throw(zxv_string("AlertDialog requires onDismissRequest and confirmButton"));
  }
  const char *names[] = {"icon", "title", "text", "dismissButton", "confirmButton"};
  const char *styles[] = {NULL, "headlineSmall", "bodyMedium", NULL, NULL};
  zx_value body = zxv_array(), actions = zxv_array();
  for (size_t i = 0; i < u_count(names); i++) {
    zx_value name = zxv_string(names[i]);
    zx_value fn = zxv_get(options, name);
    if (u_is_null(fn) || u_is_undefined(fn)) {
      continue;
    }
    if (!u_is_function(fn)) {
      zxv_throw(zxv_concat(zxv_string("Expected AlertDialog slot "), name));
    }
    zx_value child = styled_slot(scope, site, name, fn, styles[i], zxv_undefined());
    if (!u_is_null(child) && !u_is_undefined(child)) {
      if (i < 3) {
        zx_value part = u_node("div", "", child);
        u_attr(part, "style",
               selection_color(zxv_string(i == 0 ? "display:flex;justify-content:center"
                                          : i == 1 ? "min-width:0"
                                                   : "display:flex;flex-direction:"
                                                     "column;min-width:0;min-height:0"),
                               ";color:", zxv_undefined(), "",
                               material_role(scope, i == 0   ? "secondary"
                                                    : i == 1 ? "onSurface"
                                                             : "onSurfaceVariant")));
        child = part;
      }
      u_push(i < 3 ? body : actions, child);
    }
  }
  if (u_length(actions)) {
    zx_value row = u_node("div", "ziran-dialog-actions", actions);
    u_attr(row, "style",
           zxv_string("display:flex;flex-wrap:wrap;justify-content:flex-end;"
                      "gap:12px 8px;margin-top:8px"));
    u_push(body, row);
  }
  /* The renderer sends Back, Escape and outside presses to onCancel. The
   * composition owns visibility, including after either button is pressed. */
  zx_value dialog = u_node("dialog", "ziran-dialog ziran-material-dialog", body);
  u_attr(dialog, "open", zxv_boolean(1));
  u_attr(dialog, "aria-modal", zxv_boolean(1));
  u_attr(dialog, "closedby", zxv_string("any"));
  /* Compose opens the keyboard only for a field that is tapped. */
  u_attr(dialog, "initialFocus", zxv_string("dialog"));
  u_attr(dialog, "onCancel", dismiss);
  zx_value style =
      zxv_string("display:flex;flex-direction:column;gap:16px;padding:24px;"
                 "box-sizing:border-box;border:none;border-radius:28px;"
                 "width:fit-content;min-width:min(280px,calc(100vw - "
                 "48px));max-height:100vh");
  style = selection_color(style, ";background:", zxv_undefined(), "",
                          material_role(scope, "surfaceContainerHigh"));
  u_attr(dialog, "style", style);
  emit_node(scope, dialog);
  return zxv_undefined();
}

static zx_value scaffold_bar(zx_value scope, zx_value site, zx_value fn,
                             zx_value padding, const char *edge) {
  if (!u_is_function(fn)) {
    return zxv_undefined();
  }
  zx_value name = zxv_string(edge), id = zxv_concat(u_suffix(site, "-"), name);
  zx_value child = layout_slot(scope, site, name, fn, zxv_undefined());
  if (u_is_undefined(child) || u_is_null(child)) {
    return zxv_undefined();
  }
  zx_value node = u_node("div", "", child);
  u_attr(node, "id", id);
  u_attr(node, "data-ziran-measure", zxv_string("retain"));
  u_attr(node, "style",
         zxv_concat(zxv_string("position:absolute;left:0;right:0;"),
                    u_suffix(name, ":0")));
  zxv_set(padding, name, zxv_bind(bar_edge, id));
  return node;
}

static zx_value emit_scaffold(zx_value scope, zx_value site, zx_value slots,
                              zx_value content) {
  check_active(scope);
  zx_value insets = u_get(slots, "contentWindowInsets"), padding = zxv_object();
  const char *edges[] = {"top", "bottom", "left", "right"};
  for (size_t i = 0; i < u_count(edges); i++) {
    zx_value edge = zxv_string(edges[i]);
    zxv_set(padding, edge, u_is_object(insets) ? zxv_get(insets, edge) : zxv_number(0));
  }
  zx_value top = scaffold_bar(scope, site, u_get(slots, "topBar"), padding, "top");
  zx_value bottom =
      scaffold_bar(scope, site, u_get(slots, "bottomBar"), padding, "bottom");
  zx_value host = u_get(slots, "snackbarHost"), snack = zxv_undefined();
  if (u_is_function(host)) {
    zx_value child =
        layout_slot(scope, site, zxv_string("snackbar"), host, zxv_undefined());
    if (!u_is_undefined(child) && !u_is_null(child)) {
      snack = u_node("div", "", child);
      u_attr(snack, "style", zxv_bind(snackbar_style, padding));
    }
  }
  zx_value body = layout_slot(scope, site, zxv_string("content"), content, padding);
  zx_value layers = zxv_list(body);
  if (zxv_truth(top)) {
    u_push(layers, top);
  }
  if (zxv_truth(bottom)) {
    u_push(layers, bottom);
  }
  if (zxv_truth(snack)) {
    u_push(layers, snack);
  }
  zx_value node = u_node("div", "", layers);
  zx_value style = zxv_string("position:relative;width:100%;height:100%"),
           background = material_role(scope, "background");
  if (!u_is_undefined(background)) {
    style = material_color(u_suffix(style, ";background:"), background);
    zx_value color = material_role(scope, "onBackground");
    if (!u_is_undefined(color)) {
      style = material_color(u_suffix(style, ";color:"), color);
    }
  }
  u_attr(node, "style", style);
  emit_node(scope, node);
  return zxv_undefined();
}

/* Reuse the native editor for selection, masking and string input. A retained
 * id keeps focus stable when icons or placeholders change the node order. */
static zx_value outlined_id(zx_value scope, zx_value args) {
  (void)args;
  while (zxv_truth(u_get(scope, "parent"))) {
    scope = u_get(scope, "parent");
  }
  double next = u_num(scope, "fieldSerial") + 1;
  u_number(scope, "fieldSerial", next);
  return u_pixels("ziran-outlined-", next, "");
}

static zx_value outlined_state(zx_value scope, zx_value args) {
  return zxv_record("id", outlined_id(scope, args), "focus",
                    mutable_state(zxv_boolean(0)));
}

static zx_value outlined_slot(zx_value scope, zx_value site, zx_value options,
                              zx_value name, const char *text_style) {
  zx_value fn = zxv_get(options, name);
  if (u_is_null(fn) || u_is_undefined(fn)) {
    return zxv_undefined();
  }
  if (!u_is_function(fn)) {
    zxv_throw(zxv_concat(zxv_string("Expected OutlinedTextField slot "), name));
  }
  return styled_slot(scope, site, name, fn, text_style, zxv_undefined());
}

static zx_value outlined_mode(zx_value keyboard) {
  if (u_is_undefined(keyboard) || u_is(keyboard, "text") || u_is(keyboard, "ascii") ||
      u_is(keyboard, "password")) {
    return zxv_string("text");
  }
  if (u_is(keyboard, "number") || u_is(keyboard, "number-password")) {
    return zxv_string("numeric");
  }
  if (u_is(keyboard, "uri")) {
    return zxv_string("url");
  }
  if (u_is(keyboard, "phone")) {
    return zxv_string("tel");
  }
  if (u_is(keyboard, "email") || u_is(keyboard, "decimal")) {
    return keyboard;
  }
  zxv_throw(zxv_string("Invalid OutlinedTextField keyboardOptions"));
  return zxv_undefined();
}

static double text_lines(zx_value count, double initial) {
  if (u_is_undefined(count)) {
    return initial;
  }
  double n = u_value_number(count);
  if (!zxv_is_number(count) || !(n >= 1 && n <= 2147483647 && n == floor(n))) {
    zxv_throw(zxv_string("Expected a positive text line count"));
  }
  return n;
}

/* The parts of a field that a role colors: what the theme says, else the usual color.
 */
static zx_value field_color(zx_value scope, zx_value style, const char *role,
                            const char *fallback) {
  zx_value color = material_role(scope, role);
  return u_is_undefined(color) ? u_suffix(style, fallback)
                               : material_color(style, color);
}

static zx_value field_focused(zx_value state, zx_value args) {
  (void)args;
  write_state(state, zxv_boolean(1));
  return zxv_undefined();
}

static zx_value field_blurred(zx_value state, zx_value args) {
  (void)args;
  write_state(state, zxv_boolean(0));
  return zxv_undefined();
}

/* The outline around a field. A raised label interrupts its top line. */
static zx_value field_outline(zx_value scope, zx_value label, int raised, int focused,
                              int error) {
  const char *role = error ? "error" : focused ? "primary" : "outline";
  const char *usual = error     ? "var(--md-sys-color-error,#b3261e)"
                      : focused ? "var(--md-sys-color-primary,#6750a4)"
                                : "var(--md-sys-color-outline,#79747e)";
  const char *parts[] = {"flex:none;width:12px;border-radius:4px 0 0 4px;",
                         "flex:none;max-width:calc(100% - 24px);padding:0 4px;",
                         "flex:1;min-width:0;border-radius:0 4px 4px 0;"};
  const char *open[] = {";border-right:none", ";border-left:none;border-right:none",
                        ";border-left:none"};
  zx_value pieces = zxv_array();
  for (int i = 0; i < 3; i++) {
    if (i == 1 && !zxv_truth(label)) {
      continue;
    }
    zx_value style = u_suffix(zxv_string("box-sizing:border-box;"), parts[i]);
    style = u_number_suffix(u_suffix(style, "border:"), focused ? 2 : 1, "px solid ");
    style = u_suffix(field_color(scope, style, role, usual), open[i]);
    if (i == 1 && raised) {
      style = u_suffix(style, ";border-top:none");
    }
    u_push(pieces, u_element(zxv_string("div"), zxv_record("style", style),
                             i == 1 ? zxv_list(label) : zxv_array()));
  }
  return u_element(
      zxv_string("div"),
      zxv_record("className", zxv_string("ziran-outlined-line"), "style",
                 zxv_string("position:absolute;left:0;right:0;top:0;bottom:0;"
                            "display:flex;pointer-events:none")),
      pieces);
}

static zx_value emit_outlined_field(zx_value scope, zx_value site, zx_value options) {
  check_active(scope);
  zx_value value = u_get(options, "value"), change = u_get(options, "onValueChange");
  if (!zxv_is_string(value) || !u_is_function(change)) {
    zxv_throw(zxv_string("OutlinedTextField requires string value and onValueChange"));
  }
  zx_value transform = u_get(options, "visualTransformation");
  int masked = u_is(transform, "password");
  if (!masked && !u_is_undefined(transform) && !u_is(transform, "none")) {
    zxv_throw(zxv_string("Invalid OutlinedTextField visualTransformation"));
  }
  int single = zxv_truth(u_get(options, "singleLine"));
  int enabled = !zxv_equal(u_get(options, "enabled"), zxv_boolean(0));
  int readonly = zxv_truth(u_get(options, "readOnly"));
  int error = zxv_truth(u_get(options, "isError"));
  zx_value mode = outlined_mode(u_get(options, "keyboardOptions"));
  zx_value kept = remember(scope, site, zxv_array(), zxv_bind(outlined_state, scope),
                           zxv_undefined());
  zx_value id = u_get(kept, "id"), focus = u_get(kept, "focus");
  int focused = enabled && zxv_truth(read_state(scope, focus));
  zx_value editor =
      u_node(single ? "input" : "textarea", "ziran-outlined-editor", zxv_undefined());
  control_semantics(editor, options);
  u_attr(editor, "id", id);
  u_attr(editor, "value", value);
  u_attr(editor, "type", masked ? zxv_string("password") : zxv_string("text"));
  u_attr(editor, "inputMode", mode);
  u_attr(editor, "aria-invalid", zxv_boolean(error));
  u_attr(editor, "disabled", zxv_boolean(!enabled));
  u_attr(editor, "readOnly", zxv_boolean(readonly));
  u_attr(editor, "onFocus", zxv_bind(field_focused, focus));
  u_attr(editor, "onBlur", zxv_bind(field_blurred, focus));
  if (enabled && !readonly) {
    u_attr(editor, "onInput", change);
  }
  /* The text looks like any other text here. Its padding belongs to the editor, so a
   * press anywhere between the lines of the outline starts editing. */
  double scale = font_scale(scope);
  zx_value base = default_text_style(scope);
  zx_value size = text_option(options, base, "fontSize"),
           height = text_option(options, base, "lineHeight");
  double letters = zxv_is_number(size) ? zxv_as_number(size) : 16;
  double line = zxv_is_number(height) ? zxv_as_number(height) : 1.5 * letters;
  line = line / letters * scaled_size(letters, scale);
  zx_value editor_style = zxv_string(
      "box-sizing:border-box;width:100%;min-width:0;padding:16px 0;border:none;"
      "background:transparent;font-size:");
  editor_style =
      u_number_suffix(editor_style, scaled_size(letters, scale), "px;line-height:");
  editor_style = u_number_suffix(editor_style, line, "px");
  editor_style = selection_color(editor_style, ";color:", zxv_undefined(), "",
                                 material_role(scope, "onSurface"));
  editor_style = field_color(scope, u_suffix(editor_style, ";caret-color:"),
                             error ? "error" : "primary",
                             error ? "var(--md-sys-color-error,#b3261e)"
                                   : "var(--md-sys-color-primary,#6750a4)");
  if (!single) {
    double min = text_lines(u_get(options, "minLines"), 1);
    double max = text_lines(u_get(options, "maxLines"), 2147483647);
    if (min > max) {
      zxv_throw(zxv_string("OutlinedTextField minLines exceeds maxLines"));
    }
    /* Native content sizing measures both explicit breaks and soft wraps. */
    u_attr(editor, "rows", zxv_number(min));
    editor_style =
        u_number_suffix(u_suffix(editor_style, ";field-sizing:content;min-height:"),
                        min * line + 32, "px");
    if (max < 2147483647) {
      editor_style = u_number_suffix(u_suffix(editor_style, ";max-height:"),
                                     max * line + 32, "px");
    }
  }
  u_attr(editor, "style", editor_style);
  zx_value body = zxv_array(), row = zxv_array(), center = zxv_array();
  /* The label rests where the text goes until there is some, or until it is edited. */
  int raised = focused || u_length(value) > 0;
  zx_value label = outlined_slot(scope, site, options, zxv_string("label"),
                                 raised ? "bodySmall" : "bodyLarge");
  int labelled = zxv_truth(label);
  if (labelled) {
    zx_value caption = u_node("label", "ziran-outlined-label", label);
    u_attr(caption, "htmlFor", id);
    zx_value style = zxv_string(raised ? "display:block;position:relative;top:-8px;"
                                         "white-space:nowrap;color:"
                                       : "display:block;position:relative;top:15px;"
                                         "white-space:nowrap;color:");
    style = field_color(scope, style,
                        error     ? "error"
                        : focused ? "primary"
                                  : "onSurfaceVariant",
                        error     ? "var(--md-sys-color-error,#b3261e)"
                        : focused ? "var(--md-sys-color-primary,#6750a4)"
                                  : "var(--md-sys-color-on-surface-variant,#49454f)");
    u_attr(caption, "style", style);
    label = caption;
  }
  zx_value leading =
      outlined_slot(scope, site, options, zxv_string("leadingIcon"), NULL);
  if (zxv_truth(leading)) {
    u_push(row, leading);
  }
  if (!u_length(value) && (raised || !labelled)) {
    zx_value hint =
        outlined_slot(scope, site, options, zxv_string("placeholder"), "bodyLarge");
    if (zxv_truth(hint)) {
      zx_value overlay = u_node("div", "ziran-outlined-placeholder", hint);
      zx_value style = zxv_string("position:absolute;left:0;top:16px;"
                                  "pointer-events:none;color:");
      u_attr(overlay, "style",
             field_color(scope, style, "onSurfaceVariant",
                         "var(--md-sys-color-on-surface-variant,#49454f)"));
      u_push(center, overlay);
    }
  }
  u_push(center, editor);
  u_push(row, u_element(zxv_string("div"),
                        zxv_record("style",
                                   zxv_string("position:relative;flex:1;min-width:0")),
                        center));
  zx_value trailing =
      outlined_slot(scope, site, options, zxv_string("trailingIcon"), NULL);
  if (zxv_truth(trailing)) {
    u_push(row, trailing);
  }
  u_push(row, field_outline(scope, label, raised, focused, error));
  u_push(body,
         u_element(
             zxv_string("div"),
             zxv_record("style",
                        zxv_string(labelled ? "position:relative;display:flex;"
                                              "align-items:center;gap:12px;margin-top:"
                                              "8px;min-height:56px;padding:0 16px;"
                                              "box-sizing:border-box"
                                            : "position:relative;display:flex;"
                                              "align-items:center;gap:12px;"
                                              "min-height:56px;padding:0 16px;"
                                              "box-sizing:border-box")),
             row));
  zx_value support =
      outlined_slot(scope, site, options, zxv_string("supportingText"), "bodySmall");
  if (zxv_truth(support)) {
    zx_value note = u_node("div", "ziran-outlined-support", support);
    u_attr(note, "id", u_suffix(id, "-support"));
    u_attr(editor, "aria-describedby", u_suffix(id, "-support"));
    u_attr(note, "style",
           field_color(scope, zxv_string("padding:4px 16px;font-size:12px;color:"),
                       error ? "error" : "onSurfaceVariant",
                       error ? "var(--md-sys-color-error,#b3261e)"
                             : "var(--md-sys-color-on-surface-variant,#49454f)"));
    u_push(body, note);
  }
  zx_value style = zxv_string(
      "display:flex;flex-direction:column;min-width:0;width:280px;max-width:100%");
  if (!enabled) {
    style = u_suffix(style, ";opacity:0.38;pointer-events:none");
  }
  zx_value props = zxv_record("className", zxv_string("ziran-outlined-field"), "style",
                              layout_modifier(style, options));
  emit_node(scope, u_element(zxv_string("div"), props, body));
  return zxv_undefined();
}

static void zx_module_init(void) {
  zxv_load("./composition.css");
  zxv_type_source(
      "export declare function "
      "observeResume(current:()=>string,listen:(change:(state:string)=>void)=>()=>void,"
      "start:()=>()=>void):()=>void;\n"
      "export interface Composition { readonly __composition: unique symbol }\n"
      "export interface Scope { readonly __scope: unique symbol }\n"
      "export declare function bindCompositionContext(scope:Scope,owner:object):void;\n"
      "export declare function compositionContext(scope:Scope):unknown;\n"
      "export declare function setFontScale(root:Composition,scale:number):void;\n"
      "export interface State<T> { readonly __state: T }\n"
      "export declare function "
      "createComposition(render:(scope:Scope)=>any,requestFrame:(drawing:boolean)=>"
      "void,"
      "layout?:(site:string,options:any,sections:LazySection[])=>LazyWindow):"
      "Composition;"
      "\n"
      "export declare function "
      "scrollList(state:State<any>,index:number):void;"
      "export declare function "
      "emitLazyColumn(scope:Scope,site:string,options:any,sections:LazySection[]):void;"
      "\n"
      "export interface BoxScope {readonly __boxScope: unique symbol}\n"
      "export interface BoxOptions "
      "{activate?:()=>void;semanticChecked?:boolean;semanticSelected?:boolean;"
      "afterSemantics?:string;cornerGradient?:string;"
      "description?:string;"
      "stateDescription?:string;liveRegion?:string;modifier?:string;contentAlignment?:"
      "string;nativeView?:string;"
      "content?:(scope:Scope,receiver:BoxScope)=>any;}\n"
      "export declare function "
      "emitBox(scope:Scope,site:string,options:BoxOptions):void;\n"
      "export interface LinearOptions "
      "{activate?:()=>void;semanticChecked?:boolean;semanticSelected?:boolean;"
      "afterSemantics?:string;cornerGradient?:string;scroll?:{"
      "state:State<number>;horizontal:boolean;outer:string;inner:string;move:"
      "(id:string,x:"
      "number|null,y:number|null)=>boolean};description?:string;"
      "stateDescription?:string;liveRegion?:string;"
      "modifier?:string;verticalArrangement?:"
      "number|string;"
      "horizontalArrangement?:number|string;horizontalAlignment?:string;"
      "verticalAlignment?:string;"
      "content:(scope:Scope,receiver:{axis:string})=>any;}\n"
      "export declare function "
      "emitLinear(scope:Scope,site:string,axis:string,options:LinearOptions):void;\n"
      "export interface FlowRowScope {readonly __flowRowScope: unique symbol}\n"
      "export interface FlowRowOptions "
      "{description?:string;"
      "stateDescription?:string;liveRegion?:string;modifier?:string;"
      "horizontalArrangement?:number|string;verticalArrangement?:number|string;"
      "itemVerticalAlignment?:string;content:(scope:Scope,receiver:FlowRowScope)=>any;}"
      "\n"
      "export declare function emitFlowRow(scope:Scope,site:string,"
      "options:FlowRowOptions):void;\n"
      "export interface NavigationColors "
      "{selectedIconColor?:number;selectedTextColor?:number;"
      "indicatorColor?:number;unselectedIconColor?:number;unselectedTextColor?:number;"
      "disabledIconColor?:number;disabledTextColor?:number;}\n"
      "export interface MaterialOptions "
      "{painter?:{readonly "
      "__ziranResource:number};alignment?:string;contentScale?:string;"
      "imageVector?:string[];contentDescription?:string|null;tint?:number;"
      "modifier?:string;thickness?:number;onDraw?:(draw:any)=>void;colorScheme?:any;"
      "pointerKeys?:any[];tap?:(size:any,point:any)=>void;horizontalDrag?:(size:any,"
      "change:any)=>void;"
      "shapes?:any;"
      "typography?:any;shape?:number;"
      "text?:string;style?:any;fontSize?:number;lineHeight?:number;fontWeight?:number;"
      "letterSpacing?:number;overflow?:string;textAlign?:string;softWrap?:boolean;"
      "minLines?:number;maxLines?:number;containerColor?:number;tonalElevation?:number;"
      "enabled?:boolean;selected?:boolean;onClick?:()=>void;alwaysShowLabel?:boolean;"
      "label?:(scope:Scope)=>any;icon?:(scope:Scope)=>any;leadingIcon?:(scope:Scope)=>"
      "any;"
      "trailingIcon?:(scope:Scope)=>any;description?:string;"
      "stateDescription?:string;liveRegion?:string;"
      "progress?:()=>number;trackColor?:number;"
      "value?:number;valueRange?:number[];steps?:number;onValueChange?:(v:string)=>"
      "void;"
      "onValueChangeFinished?:()=>void;checked?:boolean;onCheckedChange?:((v:boolean)=>"
      "void)|null;"
      "color?:number;contentColor?:number;colors?:ButtonColors|NavigationColors;"
      "content?:(scope:Scope,"
      "receiver:any)=>any;headlineContent?:(scope:Scope)=>any;supportingContent?:("
      "scope:Scope)=>any;trailingContent?:(scope:Scope)=>any;leadingContent?:(scope:"
      "Scope)=>any;overlineContent?:(scope:Scope)=>any;}\n"
      "export declare function "
      "emitMaterial(scope:Scope,site:string,variant:string,options:MaterialOptions):"
      "void;\n"
      "export declare function materialColor(color:number):string;\n"
      "export declare function materialValue(scope:Scope,name:string):any;\n"
      "export interface ButtonColors "
      "{containerColor?:number;contentColor?:number;disabledContainerColor?:number;"
      "disabledContentColor?:number;}\n"
      "export interface ButtonOptions "
      "{onClick:()=>void;description?:string;"
      "stateDescription?:string;liveRegion?:string;modifier?:string;"
      "enabled?:boolean;shape?:number;colors?:"
      "ButtonColors;contentPadding?:number;content:(scope:Scope,receiver:{axis:string})"
      "=>any;}\n"
      "export declare function "
      "emitButton(scope:Scope,site:string,variant:string,options:ButtonOptions):void;\n"
      "export interface OutlinedFieldOptions "
      "{value:string;onValueChange:(value:string)=>void;description?:string;"
      "stateDescription?:string;liveRegion?"
      ":string;modifier?:string;enabled?:"
      "boolean;readOnly?:boolean;isError?:boolean;singleLine?:boolean;minLines?:number;"
      "maxLines?:number;"
      "label?:((scope:Scope)=>any)|null;placeholder?:((scope:Scope)=>any)|null;"
      "leadingIcon?:((scope:Scope)=>any)|null;trailingIcon?:((scope:Scope)=>any)|null;"
      "supportingText?:((scope:Scope)=>any)|null;"
      "keyboardOptions?:'text'|'ascii'|'number'|'password'|'number-password'|'uri'|'"
      "email'|'phone'|'decimal';visualTransformation?:'none'|'password';}\n"
      "export declare function "
      "emitOutlinedField(scope:Scope,site:string,options:OutlinedFieldOptions):void;\n"
      "export interface AlertDialogOptions {onDismissRequest:()=>void;"
      "confirmButton:(scope:Scope)=>any;dismissButton?:(scope:Scope)=>any;"
      "icon?:(scope:Scope)=>any;title?:(scope:Scope)=>any;text?:(scope:Scope)=>any;}\n"
      "export declare function emitAlertDialog(scope:Scope,site:string,"
      "options:AlertDialogOptions):void;\n"
      "export interface ScaffoldSlots "
      "{topBar?:(scope:Scope)=>any;bottomBar?:(scope:Scope)=>any;"
      "snackbarHost?:(scope:Scope)=>any;contentWindowInsets?:ScaffoldPadding;}\n"
      "export interface ScaffoldPadding "
      "{top:number|(()=>number);bottom:number|(()=>number);"
      "left:number|(()=>number);right:number|(()=>number); }\n"
      "export declare function "
      "emitScaffold(scope:Scope,site:string,slots:ScaffoldSlots,"
      "content:(scope:Scope,padding:ScaffoldPadding)=>any):void;\n"
      "export interface LazySection {items:number|any[];key?:(item:any)=>string|number;"
      "contentType?:(item:any)=>any;render:(scope:Scope,item:any)=>any;}\n"
      "export interface LazyWindow {id:string;rowHeight:number|(()=>number[]);"
      "retain?:()=>number[];mountedRows?:()=>number[];version?:unknown;}\n"
      "export declare function composeLazyList(scope:Scope,site:string|number,"
      "props:LazyWindow,sections:LazySection[]):Element;\n"
      "export interface ListWindow "
      "{id:string;count:()=>number;rowHeight:number|(()=>number[]);"
      "rowKey?:(index:number)=>string;retain?:()=>number[];mountedRows?:()=>number[];"
      "version?:unknown;render:(scope:Scope,index:number)=>any;}\n"
      "export declare function "
      "composeList(scope:Scope,site:string|number,props:ListWindow):Element;\n"
      "export declare function composeView(root:Composition):()=>any;\n"
      "export declare function disposeComposition(root:Composition):void;\n"
      "export declare function "
      "composeKeyed<T>(scope:Scope,site:string|number,keys:unknown[],render:(child:"
      "Scope)=>T):T;\n"
      "export declare function "
      "composeGroup<T>(scope:Scope,site:string|number,key:unknown,inputs:unknown[],"
      "render:(child:Scope)=>T):T;\n"
      "export declare function "
      "composeEffect(scope:Scope,site:string|number,keys:unknown[],"
      "start:()=>()=>void):void;\n"
      "export declare function "
      "remember<T>(scope:Scope,site:string|number,keys:unknown[],init:()=>T,dispose?:("
      "value:T)=>void):T;\n"
      "export declare function saveComposition(root:Composition,"
      "encode?:(value:any)=>unknown):unknown[];\n"
      "export declare function "
      "restoreComposition(root:Composition,saved:unknown[],"
      "decode?:(value:any)=>unknown):void;\n"
      "export declare function rememberSaveableState<T>(scope:Scope,site:string|number,"
      "keys:unknown[],init:()=>State<T>):State<T>;\n"
      "export declare function mutableState<T>(initial:T):State<T>;\n"
      "export declare function readState<T>(scope:Scope|null,state:State<T>):T;\n"
      "export declare function writeState<T>(state:State<T>,value:T):boolean;\n");
  zxv_export("createComposition", zxv_callback(create_composition));
  zxv_export("bindCompositionContext", zxv_callback(bind_context));
  zxv_export("compositionContext", zxv_callback(current_context));
  zxv_export("setFontScale", zxv_callback(set_font_scale));
  zxv_export("emitBox", zxv_callback(emit_box));
  zxv_export("emitLinear", zxv_callback(emit_linear));
  zxv_export("emitFlowRow", zxv_callback(emit_flow_row));
  zxv_export("emitOutlinedField", zxv_callback(emit_outlined_field));
  zxv_export("emitMaterial", zxv_callback(emit_material));
  zxv_export("materialColor", zxv_callback(material_color_string));
  zxv_export("materialValue", zxv_callback(material_value));
  zxv_export("emitButton", zxv_callback(emit_button));
  zxv_export("emitAlertDialog", zxv_callback(emit_alert_dialog));
  zxv_export("emitScaffold", zxv_callback(emit_scaffold));
  zxv_export("scrollList", zxv_callback(scroll_list));
  zxv_export("emitLazyColumn", zxv_callback(emit_lazy_column));
  zxv_export("composeLazyList", zxv_callback(compose_lazy_list));
  zxv_export("composeList", zxv_callback(compose_list));
  zxv_export("composeView", zxv_callback(compose_view));
  zxv_export("disposeComposition", zxv_callback(dispose_composition));
  zxv_export("composeKeyed", zxv_callback(compose_keyed));
  zxv_export("composeGroup", zxv_callback(compose_group));
  zxv_export("observeResume", zxv_callback(observe_resume));
  zxv_export("composeEffect", zxv_callback(compose_effect));
  zxv_export("remember", zxv_callback(remember));
  zxv_export("saveComposition", zxv_callback(save_scope));
  zxv_export("restoreComposition", zxv_callback(restore_composition));
  zxv_export("rememberSaveableState", zxv_callback(remember_saveable_state));
  zxv_export("mutableState", zxv_callback(mutable_state));
  zxv_export("readState", zxv_callback(read_state));
  zxv_export("writeState", zxv_callback(write_state));
}
