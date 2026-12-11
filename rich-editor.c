#include "native.h"

/* Documents live in managed values captured by the component. A block retains
 * its original source until changed; marks are per UTF-16 unit, like selection. */
enum {
  RE_RENDER,
  RE_INPUT,
  RE_SELECT,
  RE_KEY,
  RE_MARK,
  RE_KIND,
  RE_CHECK,
  RE_UNDO,
  RE_ACTIVATE
};

enum { STRONG = 1, EMPHASIS = 2, CODE = 4, STRIKE = 8, LINK = 16 };

static ZxValue render(UiScope *, ZxValue);
static UI_NATIVE(event);

static ZxValue slice(UiScope *s, ZxValue text, size_t from, size_t end) {
  size_t length = u_length(text);
  if (end > length) {
    end = length;
  }
  if (from > end) {
    from = end;
  }
  return u_keep(
      s, zx_string(s->runtime, text.heap ? text.heap->text + from : NULL, end - from));
}

static ZxValue join(UiScope *s, ZxValue left, ZxValue right) {
  size_t a = u_length(left), b = u_length(right);
  uint16_t *text = malloc((a + b + 1) * sizeof *text);
  if (!text) {
    zx_error("ui.RichEditor: out of memory");
  }
  if (a) {
    memcpy(text, left.heap->text, a * sizeof *text);
  }
  if (b) {
    memcpy(text + a, right.heap->text, b * sizeof *text);
  }
  ZxValue result = u_keep(s, zx_string(s->runtime, text, a + b));
  free(text);
  return result;
}

static int equal(ZxValue a, ZxValue b) {
  return a.type == ZX_STRING && b.type == ZX_STRING && u_length(a) == u_length(b) &&
         (!u_length(a) || !memcmp(a.heap->text, b.heap->text, u_length(a) * 2));
}

static ZxValue block(UiScope *s, const char *kind, ZxValue text) {
  ZxValue b = u_object(s), marks = u_array(s), links = u_array(s);
  u_set(s, b, "kind", u_text(s, kind));
  u_set(s, b, "text", text);
  u_set(s, b, "marks", marks);
  u_set(s, b, "links", links);
  u_set(s, b, "dirty", zx_boolean(1));
  for (size_t i = 0; i < u_length(text); i++) {
    u_push(s, marks, zx_number(0));
    u_push(s, links, u_text(s, ""));
  }
  return b;
}

static int span_mark(ZxValue kind) {
  return u_is(kind, "strong")            ? STRONG
         : u_is(kind, "emphasis")        ? EMPHASIS
         : u_is(kind, "strong-emphasis") ? STRONG | EMPHASIS
         : u_is(kind, "code")            ? CODE
         : u_is(kind, "strike")          ? STRIKE
         : u_is(kind, "link")            ? LINK
                                         : 0;
}

static int has_image(UiScope *s, ZxValue spans) {
  for (size_t i = 0; i < u_length(spans); i++) {
    if (zx_truth(u_get(s, u_at(s, spans, i), "image"))) {
      return 1;
    }
  }
  return 0;
}

static ZxValue parse(UiScope *s, ZxValue source, int single, int custom, ZxValue fn) {
  ZxValue lines = u_call(
              s, fn, single ? (ZxValue[]){join(s, u_text(s, "x "), source)} : &source,
              1),
          blocks = u_array(s);
  int fence = 0;
  ZxValue code = zx_void();
  for (size_t i = 0; i < u_length(lines); i++) {
    ZxValue line = u_at(s, lines, i), raw = u_get(s, line, "text");
    if (single) {
      raw = slice(s, raw, 2, u_length(raw));
    }
    int delimiter =
        u_is(u_get(s, line, "kind"), "code") && u_length(u_get(s, line, "marker")) != 0;
    if (!single && delimiter) {
      if (!fence) {
        code = block(s, "code", u_text(s, ""));
        u_set(s, code, "raw", raw);
        u_set(s, code, "dirty", zx_boolean(0));
        u_push(s, blocks, code);
      } else {
        u_set(s, code, "raw", join(s, u_suffix(s, u_get(s, code, "raw"), "\n"), raw));
        u_set(s, code, "dirty", zx_boolean(0));
      }
      fence = !fence;
      continue;
    }
    if (!single && fence) {
      ZxValue old = u_get(s, code, "text");
      int first = !zx_truth(u_get(s, code, "hasLine"));
      u_set(s, code, "text", join(s, first ? old : u_suffix(s, old, "\n"), raw));
      u_set(s, code, "raw", join(s, u_suffix(s, u_get(s, code, "raw"), "\n"), raw));
      u_set(s, code, "hasLine", zx_boolean(1));
      continue;
    }
    ZxValue kind = u_get(s, line, "kind"), spans = u_get(s, line, "spans");
    if (!single && custom && has_image(s, spans)) {
      ZxValue image = block(s, "literal", raw);
      u_set(s, image, "raw", raw);
      u_set(s, image, "dirty", zx_boolean(0));
      u_push(s, blocks, image);
      continue;
    }
    const char *name = !single && u_is(kind, "heading")   ? "heading"
                       : !single && u_is(kind, "bullet")  ? "bullet"
                       : !single && u_is(kind, "ordered") ? "ordered"
                       : !single && u_is(kind, "quote")   ? "quote"
                                                          : "paragraph";
    ZxValue b = block(s, name, u_text(s, "")), marks = u_get(s, b, "marks"),
            links = u_get(s, b, "links"), text = u_text(s, "");
    u_set(s, b, "level", u_get(s, line, "level"));
    u_set(s, b, "marker", u_get(s, line, "marker"));
    /* A title is inline Markdown, including literal heading/list markers. */
    if (single && !u_is(kind, "paragraph") && !u_is(kind, "blank")) {
      text = raw;
      for (size_t j = 0; j < u_length(text); j++) {
        u_push(s, marks, zx_number(0));
        u_push(s, links, u_text(s, ""));
      }
    } else {
      size_t link_at = 0;
      for (size_t j = 0; j < u_length(spans); j++) {
        ZxValue span = u_at(s, spans, j), part = u_get(s, span, "text");
        if (single && j == 0) {
          part = slice(s, part, 2, u_length(part));
        }
        int mark = span_mark(u_get(s, span, "style"));
        ZxValue href = u_text(s, "");
        if (mark == LINK) {
          /* Preserve each link destination when editing its label. */
          for (size_t k = link_at; k + 1 < u_length(raw); k++) {
            if (raw.heap->text[k] == ']' && raw.heap->text[k + 1] == '(') {
              size_t end = k + 2;
              while (end < u_length(raw) && raw.heap->text[end] != ')') {
                end++;
              }
              href = slice(s, raw, k + 2, end);
              link_at = end + 1;
              break;
            }
          }
        }
        text = join(s, text, part);
        for (size_t k = 0; k < u_length(part); k++) {
          u_push(s, marks, zx_number(mark));
          u_push(s, links, href);
        }
      }
      if (!u_length(spans)) {
        text = u_text(s, "");
      }
    }
    if (!single && u_is(kind, "bullet") && u_length(text) >= 4 &&
        text.heap->text[0] == '[' && text.heap->text[2] == ']' &&
        text.heap->text[3] == ' ' &&
        (text.heap->text[1] == ' ' || text.heap->text[1] == 'x' ||
         text.heap->text[1] == 'X')) {
      u_set(s, b, "kind", u_text(s, "check"));
      u_set(s, b, "checked", zx_boolean(text.heap->text[1] != ' '));
      text = slice(s, text, 4, u_length(text));
      ZxValue trimmed = u_array(s), hrefs = u_array(s);
      for (size_t j = 4; j < u_length(marks); j++) {
        u_push(s, trimmed, u_at(s, marks, j));
        u_push(s, hrefs, u_at(s, links, j));
      }
      marks = trimmed;
      links = hrefs;
    }
    u_set(s, b, "text", text);
    u_set(s, b, "marks", marks);
    u_set(s, b, "links", links);
    u_set(s, b, "raw", raw);
    u_set(s, b, "dirty", zx_boolean(0));
    u_push(s, blocks, b);
  }
  if (!u_length(blocks)) {
    u_push(s, blocks, block(s, "paragraph", u_text(s, "")));
  }
  return blocks;
}

static ZxValue parse_document(UiScope *s, ZxValue c, ZxValue markdown) {
  ZxValue props = u_get(s, c, "props");
  return parse(s, markdown, zx_truth(u_read(s, props, "singleLine")),
               u_get(s, props, "renderBlock").type == ZX_FUNCTION,
               u_get(s, c, "parser"));
}

static ZxValue escaped(UiScope *s, ZxValue text, int code) {
  size_t length = u_length(text), written = 0;
  uint16_t *out = malloc((length * 2 + 1) * sizeof *out);
  if (!out) {
    zx_error("ui.RichEditor: out of memory");
  }
  for (size_t i = 0; i < length; i++) {
    uint16_t ch = text.heap->text[i];
    if (ch == '\r') {
      continue;
    }
    if (ch == '\\' || ch == '`' ||
        (!code && (ch == '*' || ch == '_' || ch == '[' || ch == ']' || ch == '~'))) {
      out[written++] = '\\';
    }
    out[written++] = ch;
  }
  ZxValue result = u_keep(s, zx_string(s->runtime, out, written));
  free(out);
  return result;
}

static ZxValue ticks(UiScope *s, ZxValue text, size_t minimum) {
  size_t run = 0, width = minimum;
  for (size_t i = 0; i < u_length(text); i++) {
    run = text.heap->text[i] == '`' ? run + 1 : 0;
    if (run >= width) {
      width = run + 1;
    }
  }
  uint16_t *buffer = malloc(width * sizeof *buffer);
  if (!buffer) {
    zx_error("ui.RichEditor: out of memory");
  }
  for (size_t i = 0; i < width; i++) {
    buffer[i] = '`';
  }
  ZxValue result = u_keep(s, zx_string(s->runtime, buffer, width));
  free(buffer);
  return result;
}

/* A plain paragraph must stay a paragraph when its typed text happens to look
 * like a heading, quote or list marker. Preserve soft line boundaries too. */
static ZxValue paragraph(UiScope *s, ZxValue text) {
  ZxValue out = u_text(s, "");
  size_t from = 0;
  while (from < u_length(text)) {
    size_t end = from;
    while (end < u_length(text) && text.heap->text[end] != '\n') {
      end++;
    }
    size_t at = from;
    while (at < end && text.heap->text[at] == ' ') {
      at++;
    }
    size_t marker = at;
    while (marker < end && text.heap->text[marker] >= '0' &&
           text.heap->text[marker] <= '9') {
      marker++;
    }
    int numeric = marker > at && marker < end &&
                  (text.heap->text[marker] == '.' || text.heap->text[marker] == ')');
    if (numeric) {
      at = marker;
    }
    int protect =
        at < end && (numeric || text.heap->text[at] == '#' ||
                     text.heap->text[at] == '>' || text.heap->text[at] == '-' ||
                     text.heap->text[at] == '+' || text.heap->text[at] == '=');
    out = join(s, out, slice(s, text, from, protect ? at : end));
    if (protect) {
      out = join(s, u_suffix(s, out, "\\"), slice(s, text, at, end));
    }
    if (end < u_length(text)) {
      out = u_suffix(s, out, "\n");
    }
    from = end + 1;
  }
  return out;
}

static ZxValue serialize_block(UiScope *s, ZxValue b) {
  if (!zx_truth(u_get(s, b, "dirty"))) {
    return u_get(s, b, "raw");
  }
  ZxValue text = u_get(s, b, "text"), marks = u_get(s, b, "marks"),
          links = u_get(s, b, "links"), kind = u_get(s, b, "kind"), out = u_text(s, "");
  if (u_is(kind, "literal")) {
    return text;
  }
  if (u_is(kind, "code")) {
    ZxValue fence = ticks(s, text, 3);
    return join(s, u_suffix(s, join(s, u_suffix(s, fence, "\n"), text), "\n"), fence);
  }
  if (u_is(kind, "heading")) {
    int level = (int)u_num(s, b, "level");
    for (int i = 0; i < (level > 0 && level < 7 ? level : 2); i++) {
      out = u_suffix(s, out, "#");
    }
    out = u_suffix(s, out, " ");
  } else if (u_is(kind, "check")) {
    out = u_text(s, zx_truth(u_get(s, b, "checked")) ? "- [x] " : "- [ ] ");
  } else if (u_is(kind, "bullet")) {
    out = u_text(s, "- ");
  } else if (u_is(kind, "ordered")) {
    out = u_text(s, "1. ");
  } else if (u_is(kind, "quote")) {
    out = u_text(s, "> ");
  }
  for (size_t from = 0; from < u_length(text);) {
    int mark = (int)u_at(s, marks, from).number;
    ZxValue href = u_at(s, links, from);
    size_t end = from + 1;
    while (end < u_length(text) && (int)u_at(s, marks, end).number == mark &&
           equal(href, u_at(s, links, end))) {
      end++;
    }
    /* Keep whitespace outside emphasis delimiters so Markdown stays valid. */
    size_t a = from, z = end;
    while (a < z && (text.heap->text[a] == ' ' || text.heap->text[a] == '\n')) {
      a++;
    }
    while (z > a && (text.heap->text[z - 1] == ' ' || text.heap->text[z - 1] == '\n')) {
      z--;
    }
    out = join(s, out, escaped(s, slice(s, text, from, a), 0));
    if (a < z) {
      if (mark & LINK) {
        out = u_suffix(s, out, "[");
      }
      if (mark & STRONG) {
        out = u_suffix(s, out, "**");
      }
      if (mark & EMPHASIS) {
        out = u_suffix(s, out, "_");
      }
      if (mark & STRIKE) {
        out = u_suffix(s, out, "~~");
      }
      ZxValue part = slice(s, text, a, z), fence = ticks(s, part, 1);
      if (mark & CODE) {
        out = join(s, out, fence);
        int pad =
            part.heap->text[0] == '`' || part.heap->text[u_length(part) - 1] == '`';
        if (pad) {
          out = u_suffix(s, out, " ");
        }
        out = join(s, out, part);
        if (pad) {
          out = u_suffix(s, out, " ");
        }
        out = join(s, out, fence);
      } else {
        out = join(s, out, escaped(s, part, 0));
      }
      if (mark & STRIKE) {
        out = u_suffix(s, out, "~~");
      }
      if (mark & EMPHASIS) {
        out = u_suffix(s, out, "_");
      }
      if (mark & STRONG) {
        out = u_suffix(s, out, "**");
      }
      if (mark & LINK) {
        out = u_suffix(s, join(s, u_suffix(s, out, "]("), href), ")");
      }
    }
    out = join(s, out, escaped(s, slice(s, text, z, end), 0));
    from = end;
  }
  return u_is(kind, "paragraph") ? paragraph(s, out) : out;
}

static ZxValue source(UiScope *s, ZxValue context) {
  ZxValue blocks = u_get(s, context, "blocks"), out = u_text(s, "");
  for (size_t i = 0; i < u_length(blocks); i++) {
    if (i) {
      out = u_suffix(s, out, "\n");
    }
    out = join(s, out, serialize_block(s, u_at(s, blocks, i)));
  }
  return out;
}

static void emit(UiScope *s, ZxValue c) {
  ZxValue text = source(s, c);
  u_set(s, c, "source", text);
  u_call(s, u_get(s, u_get(s, c, "props"), "onInput"), &text, 1);
}

static void checkpoint(UiScope *s, ZxValue c) {
  ZxValue history = u_get(s, c, "history");
  ZxValue retained = u_array(s);
  size_t from = u_length(history) > 99 ? u_length(history) - 99 : 0;
  for (size_t i = from; i < u_length(history); i++) {
    u_push(s, retained, u_at(s, history, i));
  }
  u_push(s, retained, source(s, c));
  u_set(s, c, "history", retained);
  u_set(s, c, "redo", u_array(s));
}

static ZxValue input_id(UiScope *s, ZxValue c, size_t index) {
  ZxValue id = u_get(s, u_get(s, c, "props"), "id");
  return index == 0 ? id
                    : join(s, u_suffix(s, id, "-block-"), u_pixels(s, "", index, ""));
}

static void focus_block(UiScope *s, ZxValue c, size_t index, size_t caret) {
  u_number(s, c, "active", index);
  u_number(s, c, "anchor", caret);
  u_number(s, c, "caret", caret);
  if (!s->runtime->focus) {
    return;
  }
  char *id = zx_to_utf8(s->runtime, input_id(s, c, index));
  s->runtime->focus(s->runtime, id, (int)caret, 1);
  free(id);
}

static ZxValue segment(UiScope *s, ZxValue b, size_t from, size_t end) {
  ZxValue result = block(s, "paragraph", slice(s, u_get(s, b, "text"), from, end));
  u_set(s, result, "kind", u_get(s, b, "kind"));
  u_set(s, result, "level", u_get(s, b, "level"));
  u_set(s, result, "checked", u_get(s, b, "checked"));
  ZxValue marks = u_array(s), links = u_array(s);
  for (size_t i = from; i < end; i++) {
    u_push(s, marks, u_at(s, u_get(s, b, "marks"), i));
    u_push(s, links, u_at(s, u_get(s, b, "links"), i));
  }
  u_set(s, result, "marks", marks);
  u_set(s, result, "links", links);
  return result;
}

static void replace_text(UiScope *s, ZxValue c, ZxValue b, ZxValue next) {
  ZxValue old = u_get(s, b, "text"), marks = u_get(s, b, "marks"),
          links = u_get(s, b, "links");
  size_t prefix = 0, suffix = 0, a = u_length(old), z = u_length(next);
  while (prefix < a && prefix < z &&
         old.heap->text[prefix] == next.heap->text[prefix]) {
    prefix++;
  }
  while (suffix < a - prefix && suffix < z - prefix &&
         old.heap->text[a - suffix - 1] == next.heap->text[z - suffix - 1]) {
    suffix++;
  }
  ZxValue updated = u_array(s), hrefs = u_array(s);
  int mark = (int)u_num(s, c, "typing");
  if (!zx_truth(u_get(s, c, "typingSet")) && prefix) {
    mark = (int)u_at(s, marks, prefix - 1).number;
  }
  for (size_t i = 0; i < z; i++) {
    size_t at = i < prefix ? i : i >= z - suffix ? a - (z - i) : a;
    u_push(s, updated, at < a ? u_at(s, marks, at) : zx_number(mark));
    u_push(s, hrefs, at < a ? u_at(s, links, at) : u_text(s, ""));
  }
  u_set(s, b, "text", next);
  u_set(s, b, "marks", updated);
  u_set(s, b, "links", hrefs);
  u_set(s, b, "dirty", zx_boolean(1));
}

static void sync_editor(UiScope *s, ZxValue c) {
  ZxValue external = u_read(s, u_get(s, c, "props"), "value");
  if (equal(external, u_get(s, c, "source"))) {
    return;
  }
  u_set(s, c, "source", external);
  u_set(s, c, "blocks", parse_document(s, c, external));
  u_number(s, c, "active", 0);
  u_number(s, c, "anchor", 0);
  u_number(s, c, "caret", 0);
  u_set(s, c, "typingSet", zx_boolean(0));
  u_set(s, c, "history", u_array(s));
  u_set(s, c, "redo", u_array(s));
}

static int restore_history(UiScope *s, ZxValue c, int redo) {
  const char *key = redo ? "redo" : "history";
  ZxValue history = u_get(s, c, key);
  size_t length = u_length(history);
  if (!length) {
    return 0;
  }
  u_push(s, u_get(s, c, redo ? "history" : "redo"), source(s, c));
  ZxValue remaining = u_array(s);
  for (size_t i = 0; i + 1 < length; i++) {
    u_push(s, remaining, u_at(s, history, i));
  }
  u_set(s, c, key, remaining);
  u_set(s, c, "blocks", parse_document(s, c, u_at(s, history, length - 1)));
  u_set(s, c, "typingSet", zx_boolean(0));
  emit(s, c);
  focus_block(s, c, 0, 0);
  return 1;
}

static size_t offset(UiScope *s, ZxValue c, const char *key, ZxValue text) {
  double value = u_num(s, c, key);
  size_t position = (size_t)fmax(0, fmin(value, u_length(text)));
  if (position > 0 && position < u_length(text) &&
      text.heap->text[position] >= 0xdc00 && text.heap->text[position] <= 0xdfff &&
      text.heap->text[position - 1] >= 0xd800 &&
      text.heap->text[position - 1] <= 0xdbff) {
    position--;
  }
  return position;
}

static int insert_inline(UiScope *s, ZxValue c, size_t active, ZxValue b,
                         ZxValue markdown) {
  ZxValue text = u_get(s, b, "text"), kind = u_get(s, b, "kind");
  size_t anchor = offset(s, c, "anchor", text), caret = offset(s, c, "caret", text);
  size_t start = anchor < caret ? anchor : caret, end = anchor < caret ? caret : anchor;
  ZxValue fragment = u_is(kind, "literal") || u_is(kind, "code")
                         ? block(s, "paragraph", markdown)
                         : u_at(s, parse(s, markdown, 1, 0, u_get(s, c, "parser")), 0);
  ZxValue inserted = u_get(s, fragment, "text");
  if (!u_length(inserted) && start == end) {
    return 0;
  }
  checkpoint(s, c);
  ZxValue parts[] = {segment(s, b, 0, start), fragment,
                     segment(s, b, end, u_length(text))};
  ZxValue next = u_text(s, ""), marks = u_array(s), links = u_array(s);
  for (size_t i = 0; i < sizeof parts / sizeof parts[0]; i++) {
    ZxValue part = u_get(s, parts[i], "text");
    ZxValue part_marks = u_get(s, parts[i], "marks");
    ZxValue part_links = u_get(s, parts[i], "links");
    next = join(s, next, part);
    for (size_t j = 0; j < u_length(part); j++) {
      u_push(s, marks, u_at(s, part_marks, j));
      u_push(s, links, u_at(s, part_links, j));
    }
  }
  u_set(s, b, "text", next);
  u_set(s, b, "marks", marks);
  u_set(s, b, "links", links);
  u_set(s, b, "dirty", zx_boolean(1));
  emit(s, c);
  focus_block(s, c, active, start + u_length(inserted));
  return 1;
}

static int insert_block(UiScope *s, ZxValue c, ZxValue blocks, size_t active, ZxValue b,
                        ZxValue markdown) {
  ZxValue text = u_get(s, b, "text"), next = u_array(s);
  size_t length = u_length(text), caret = offset(s, c, "caret", text);
  int code = u_is(u_get(s, b, "kind"), "code");
  if (code) {
    caret = length;
  }
  checkpoint(s, c);
  for (size_t i = 0; i < active; i++) {
    u_push(s, next, u_at(s, blocks, i));
  }
  if (caret || (!length && u_length(serialize_block(s, b)))) {
    u_push(s, next, caret == length ? b : segment(s, b, 0, caret));
  }
  u_push(s, next, u_at(s, parse_document(s, c, markdown), 0));
  size_t following = u_length(next);
  if (caret < length) {
    u_push(s, next, caret == 0 ? b : segment(s, b, caret, length));
  } else if (active + 1 == u_length(blocks)) {
    u_push(s, next, block(s, "paragraph", u_text(s, "")));
  }
  for (size_t i = active + 1; i < u_length(blocks); i++) {
    u_push(s, next, u_at(s, blocks, i));
  }
  u_set(s, c, "blocks", next);
  emit(s, c);
  focus_block(s, c, following, 0);
  return 1;
}

static UI_NATIVE(event) {
  UI_SCOPE;
  UI_CONTEXT;
  int keyboard = op == RE_KEY;
  if (op == RE_RENDER) {
    UI_RETURN(render(s, context));
  }
  ZxValue props = u_get(s, context, "props"), blocks = u_get(s, context, "blocks");
  size_t active = (size_t)u_num(s, context, "active");
  if (active >= u_length(blocks)) {
    active = 0;
  }
  if (op == RE_INPUT || op == RE_SELECT || op == RE_KEY || op == RE_CHECK) {
    active = (size_t)index;
  }
  ZxValue b = u_at(s, blocks, active), text = u_get(s, b, "text");
  if (op == RE_SELECT) {
    u_number(s, context, "active", active);
    u_set(s, context, "anchor", u_get(s, args[0], "anchor"));
    u_set(s, context, "caret", u_get(s, args[0], "caret"));
    u_set(s, context, "typingSet", zx_boolean(0));
    UI_RETURN(zx_void());
  }
  if (zx_truth(u_read(s, props, "readOnly"))) {
    UI_RETURN(zx_boolean(0));
  }
  if (op == RE_ACTIVATE) {
    focus_block(s, context, (size_t)index, 0);
    UI_RETURN(zx_void());
  }
  if (op == RE_INPUT) {
    u_number(s, context, "active", active);
    checkpoint(s, context);
    ZxValue next = args[0];
    if (zx_truth(u_get(s, props, "singleLine"))) {
      uint16_t *flat = malloc((u_length(next) + 1) * 2);
      if (!flat) {
        zx_error("ui.RichEditor: out of memory");
      }
      for (size_t i = 0; i < u_length(next); i++) {
        flat[i] = next.heap->text[i] == '\n' || next.heap->text[i] == '\r'
                      ? ' '
                      : next.heap->text[i];
      }
      next = u_keep(s, zx_string(r, flat, u_length(next)));
      free(flat);
    }
    replace_text(s, context, b, next);
    emit(s, context);
    UI_RETURN(zx_void());
  }
  if (op == RE_KEY) {
    ZxValue e = args[0], key = u_get(s, e, "key");
    int ctrl = zx_truth(u_get(s, e, "ctrlKey")),
        shift = zx_truth(u_get(s, e, "shiftKey"));
    if (ctrl &&
        (u_is(key, "b") || u_is(key, "B") || u_is(key, "i") || u_is(key, "I"))) {
      op = RE_MARK;
      index = u_is(key, "b") || u_is(key, "B") ? STRONG : EMPHASIS;
    } else if (ctrl &&
               (u_is(key, "z") || u_is(key, "Z") || u_is(key, "y") || u_is(key, "Y"))) {
      op = RE_UNDO;
      index = shift || u_is(key, "y") || u_is(key, "Y");
    } else if (u_is(key, "Enter") && zx_truth(u_get(s, props, "singleLine"))) {
      ZxValue submit = u_get(s, props, "onSubmit");
      if (submit.type == ZX_FUNCTION) {
        u_call(s, submit, NULL, 0);
      }
      UI_RETURN(zx_boolean(1));
    } else if (u_is(key, "Enter") && !shift && !u_is(u_get(s, b, "kind"), "code")) {
      checkpoint(s, context);
      size_t from = (size_t)u_num(s, context, "anchor"),
             end = (size_t)u_num(s, context, "caret");
      if (!u_length(text) && !u_is(u_get(s, b, "kind"), "paragraph")) {
        u_set(s, b, "kind", u_text(s, "paragraph"));
        u_set(s, b, "dirty", zx_boolean(1));
        emit(s, context);
        UI_RETURN(zx_boolean(1));
      }
      ZxValue next = u_array(s);
      for (size_t i = 0; i < u_length(blocks); i++) {
        if (i == active) {
          u_push(s, next, segment(s, b, 0, from));
          ZxValue tail = segment(s, b, end, u_length(text));
          if (u_is(u_get(s, tail, "kind"), "heading")) {
            u_set(s, tail, "kind", u_text(s, "paragraph"));
          }
          u_push(s, next, tail);
        } else {
          u_push(s, next, u_at(s, blocks, i));
        }
      }
      u_set(s, context, "blocks", next);
      emit(s, context);
      focus_block(s, context, active + 1, 0);
      UI_RETURN(zx_boolean(1));
    } else if (u_is(key, "Backspace") && active > 0 &&
               u_num(s, context, "anchor") == 0 && u_num(s, context, "caret") == 0) {
      checkpoint(s, context);
      ZxValue previous = u_at(s, blocks, active - 1), old = u_get(s, previous, "text");
      size_t position = u_length(old);
      u_set(s, previous, "text", join(s, old, text));
      ZxValue marks = u_get(s, previous, "marks"), links = u_get(s, previous, "links");
      for (size_t i = 0; i < u_length(text); i++) {
        u_push(s, marks, u_at(s, u_get(s, b, "marks"), i));
        u_push(s, links, u_at(s, u_get(s, b, "links"), i));
      }
      u_set(s, previous, "dirty", zx_boolean(1));
      ZxValue next = u_array(s);
      for (size_t i = 0; i < u_length(blocks); i++) {
        if (i != active) {
          u_push(s, next, u_at(s, blocks, i));
        }
      }
      u_set(s, context, "blocks", next);
      emit(s, context);
      focus_block(s, context, active - 1, position);
      UI_RETURN(zx_boolean(1));
    } else if ((u_is(key, "ArrowUp") && u_num(s, context, "caret") == 0 &&
                active > 0) ||
               (u_is(key, "ArrowDown") &&
                u_num(s, context, "caret") == u_length(text) &&
                active + 1 < u_length(blocks))) {
      int up = u_is(key, "ArrowUp");
      size_t next = up ? active - 1 : active + 1;
      focus_block(s, context, next,
                  up ? u_length(u_get(s, u_at(s, blocks, next), "text")) : 0);
      UI_RETURN(zx_boolean(1));
    } else {
      UI_RETURN(zx_boolean(0));
    }
  }
  if (op == RE_UNDO) {
    restore_history(s, context, index);
    UI_RETURN(zx_boolean(1));
  }
  checkpoint(s, context);
  if (op == RE_MARK) {
    size_t from = (size_t)u_num(s, context, "anchor"),
           end = (size_t)u_num(s, context, "caret");
    ZxValue marks = u_get(s, b, "marks");
    if (from == end) {
      int mark = zx_truth(u_get(s, context, "typingSet"))
                     ? (int)u_num(s, context, "typing")
                 : from ? (int)u_at(s, marks, from - 1).number
                        : 0;
      u_number(s, context, "typing", mark ^ index);
      u_set(s, context, "typingSet", zx_boolean(1));
    } else {
      int all = 1;
      for (size_t i = from; i < end && i < u_length(marks); i++) {
        all &= ((int)u_at(s, marks, i).number & index) != 0;
      }
      for (size_t i = from; i < end && i < u_length(marks); i++) {
        int mark = (int)u_at(s, marks, i).number;
        zx_set(r, marks, zx_number(i), zx_number(all ? mark & ~index : mark | index));
      }
      u_set(s, b, "dirty", zx_boolean(1));
      emit(s, context);
    }
    /* Toolbar clicks must preserve the formatting range, not select all. */
    if (!keyboard) {
      focus_block(s, context, active, end);
    }
  } else if (op == RE_KIND) {
    static const char *names[] = {"paragraph", "heading", "bullet",
                                  "check",     "quote",   "code"};
    u_set(s, b, "kind", u_text(s, names[index]));
    u_number(s, b, "level", 2);
    u_set(s, b, "dirty", zx_boolean(1));
    emit(s, context);
    focus_block(s, context, active, u_length(text));
  } else if (op == RE_CHECK) {
    u_set(s, b, "checked", zx_boolean(!zx_truth(u_get(s, b, "checked"))));
    u_set(s, b, "dirty", zx_boolean(1));
    emit(s, context);
  }
  UI_RETURN(zx_boolean(1));
}

static ZxValue formatted(UiScope *s, ZxValue b) {
  ZxValue text = u_get(s, b, "text"), marks = u_get(s, b, "marks"), nodes = u_array(s);
  for (size_t from = 0; from < u_length(text);) {
    int mark = (int)u_at(s, marks, from).number;
    size_t end = from + 1;
    while (end < u_length(text) && (int)u_at(s, marks, end).number == mark) {
      end++;
    }
    ZxValue node = u_node(s,
                          mark & STRIKE ? "s"
                          : mark & LINK ? "u"
                                        : "span",
                          "", slice(s, text, from, end));
    char css[200] = "";
    if (mark & STRONG) {
      strcat(css, "font-weight:700;");
    }
    if (mark & EMPHASIS) {
      strcat(css, "font-style:italic;");
    }
    if (mark & CODE) {
      strcat(css, "font-family:monospace;");
    }
    if (mark & STRIKE) {
      strcat(css, "text-decoration:line-through;");
    }
    if (mark & LINK) {
      strcat(css, "text-decoration:underline;color:var(--mui-primary-main,#1976d2);");
    }
    u_attr(s, node, "style", u_text(s, css));
    u_push(s, nodes, node);
    from = end;
  }
  while (u_length(nodes) > 48) {
    ZxValue grouped = u_array(s);
    for (size_t i = 0; i < u_length(nodes); i += 48) {
      ZxValue children = u_array(s);
      for (size_t j = i; j < u_length(nodes) && j < i + 48; j++) {
        u_push(s, children, u_at(s, nodes, j));
      }
      u_push(s, grouped, u_node(s, "span", "", children));
    }
    nodes = grouped;
  }
  return nodes;
}

static ZxValue render_toolbar(UiScope *s, ZxValue c, ZxValue props, ZxValue blocks,
                              size_t active, int read_only) {
  ZxValue tools = u_array(s);
  ZxValue current = u_at(s, blocks, active), marks = u_get(s, current, "marks");
  size_t from = (size_t)u_num(s, c, "anchor"), end = (size_t)u_num(s, c, "caret");
  int pressed = zx_truth(u_get(s, c, "typingSet")) ? (int)u_num(s, c, "typing")
                : from && from <= u_length(marks) ? (int)u_at(s, marks, from - 1).number
                                                  : 0;
  if (from < end) {
    pressed = STRONG | EMPHASIS | CODE | STRIKE;
    for (size_t i = from; i < end && i < u_length(marks); i++) {
      pressed &= (int)u_at(s, marks, i).number;
    }
  }
  static const char *labels[] = {"Bold", "Italic", "Code", "Strike"};
  const int bits[] = {STRONG, EMPHASIS, CODE, STRIKE};
  for (int i = 0; i < 4; i++) {
    ZxValue button = u_node(s, "button", "", u_text(s, labels[i]));
    u_attr(s, button, "onClick", u_bind(s, event, c, RE_MARK, bits[i]));
    u_attr(s, button, "aria-label", u_text(s, labels[i]));
    u_attr(s, button, "disabled", zx_boolean(read_only));
    u_attr(s, button, "aria-pressed", u_text(s, pressed & bits[i] ? "true" : "false"));
    u_attr(s, button, "id", u_suffix(s, u_get(s, props, "id"), labels[i]));
    u_push(s, tools, button);
  }
  if (!zx_truth(u_get(s, props, "singleLine"))) {
    static const char *labels[] = {"Text",      "Heading", "Bullets",
                                   "Checklist", "Quote",   "Code block"};
    for (int i = 0; i < 6; i++) {
      ZxValue button = u_node(s, "button", "", u_text(s, labels[i]));
      u_attr(s, button, "onClick", u_bind(s, event, c, RE_KIND, i));
      u_attr(s, button, "aria-label", u_text(s, labels[i]));
      u_attr(s, button, "disabled", zx_boolean(read_only));
      u_attr(s, button, "id", u_suffix(s, u_get(s, props, "id"), labels[i]));
      u_push(s, tools, button);
    }
  }
  ZxValue toolbar = u_node(s, "div", "ziran-rich-toolbar", tools);
  u_attr(s, toolbar, "role", u_text(s, "toolbar"));
  u_attr(s, toolbar, "aria-label",
         u_suffix(s, u_get(s, props, "label"), " formatting"));
  return toolbar;
}

static ZxValue render(UiScope *s, ZxValue c) {
  sync_editor(s, c);
  ZxValue props = u_get(s, c, "props"), blocks = u_get(s, c, "blocks");
  ZxValue children = u_array(s), rows = u_array(s);
  ZxValue toolbar = u_read(s, props, "toolbar"),
          custom = u_get(s, props, "renderBlock");
  int read_only = zx_truth(u_read(s, props, "readOnly"));
  int fill = zx_truth(u_read(s, props, "fill"));
  size_t active = (size_t)u_num(s, c, "active");
  if (active >= u_length(blocks)) {
    active = 0;
  }
  if (toolbar.type == ZX_VOID || zx_truth(toolbar)) {
    u_push(s, children, render_toolbar(s, c, props, blocks, active, read_only));
  }
  for (size_t i = 0; i < u_length(blocks); i++) {
    ZxValue b = u_at(s, blocks, i), kind = u_get(s, b, "kind"),
            text = u_get(s, b, "text"), row = u_array(s);
    ZxValue preview =
        custom.type == ZX_FUNCTION
            ? u_call(s, custom, (ZxValue[]){serialize_block(s, b), zx_number(i)}, 2)
            : zx_void();
    if (zx_truth(preview) && (read_only || i != active)) {
      ZxValue wrapper =
          u_node(s, read_only ? "div" : "button", "ziran-rich-preview", preview);
      if (!read_only) {
        u_attr(s, wrapper, "onClick", u_bind(s, event, c, RE_ACTIVATE, (int)i));
      }
      u_push(s, rows, wrapper);
      continue;
    }
    if (u_is(kind, "check")) {
      ZxValue check = u_node(s, "input", "ziran-rich-check", zx_void());
      u_attr(s, check, "type", u_text(s, "checkbox"));
      u_attr(s, check, "checked", u_get(s, b, "checked"));
      u_attr(s, check, "disabled", zx_boolean(read_only));
      u_attr(s, check, "aria-label", u_suffix(s, text, " completed"));
      u_attr(s, check, "id", u_suffix(s, input_id(s, c, i), "-check"));
      u_attr(s, check, "onChange", u_bind(s, event, c, RE_CHECK, (int)i));
      u_push(s, row, check);
    } else if (u_is(kind, "bullet") || u_is(kind, "ordered")) {
      u_push(s, row,
             u_node(s, "span", "ziran-rich-marker",
                    u_text(s, u_is(kind, "ordered") ? "1." : "•")));
    }
    const char *class_name = u_is(kind, "heading")
                                 ? "ziran-rich-field ziran-rich-heading"
                             : u_is(kind, "code")  ? "ziran-rich-field ziran-rich-code"
                             : u_is(kind, "quote") ? "ziran-rich-field ziran-rich-quote"
                                                   : "ziran-rich-field";
    ZxValue input = u_node(s, "textarea", class_name, formatted(s, b));
    u_attr(s, input, "id", input_id(s, c, i));
    u_attr(s, input, "value", text);
    u_attr(s, input, "richText", zx_boolean(1));
    u_attr(s, input, "readOnly", zx_boolean(read_only));
    u_attr(s, input, "aria-label", u_get(s, props, "label"));
    u_attr(s, input, "placeholder", u_get(s, props, "placeholder"));
    size_t line_count = 1;
    for (size_t j = 0; j < u_length(text); j++) {
      if (text.heap->text[j] == '\n') {
        line_count++;
      }
    }
    /* Grow wrapped blocks from the actual field width, using conservative rows.
     * The native input scrolls if a paragraph exceeds the visible editor. */
    ZxValue box = u_bounds(s, u_get(s, props, "id"));
    double width = zx_truth(box) ? u_num(s, box, "width") : 600;
    size_t wraps = width > 40 ? (size_t)(u_length(text) * 9 / (width - 40)) : 0;
    double row_height = u_is(kind, "heading") ? 32 : 26;
    double height = fmin(320, (line_count + wraps) * row_height + 8);
    int last = fill && i + 1 == u_length(blocks) && !zx_truth(preview);
    u_attr(s, input, "style",
           u_pixels(s, last ? "min-height:" : "height:", height, "px"));
    u_attr(s, input, "onInput", u_bind(s, event, c, RE_INPUT, (int)i));
    u_attr(s, input, "onSelectionChange", u_bind(s, event, c, RE_SELECT, (int)i));
    u_attr(s, input, "onKeyDown", u_bind(s, event, c, RE_KEY, (int)i));
    u_push(s, row, input);
    u_push(s, rows,
           u_node(s, "div",
                  last ? "ziran-rich-row ziran-rich-last-row" : "ziran-rich-row", row));
    if (zx_truth(preview)) {
      u_push(s, rows, u_node(s, "div", "ziran-rich-preview", preview));
    }
  }
  u_push(s, children, u_node(s, "div", "ziran-rich-blocks", rows));
  return u_node(s, "div",
                fill ? "ziran-rich-editor ziran-rich-fill" : "ziran-rich-editor",
                children);
}

static ZxValue editor_state(UiScope *s) {
  ZxValue c = u_object(s);
  u_set(s, c, "editor", zx_boolean(1));
  u_set(s, c, "source", zx_void());
  u_set(s, c, "history", u_array(s));
  u_set(s, c, "redo", u_array(s));
  return c;
}

static UI_NATIVE(rich_editor_state) {
  UI_SCOPE;
  UI_RETURN(editor_state(s));
}

static UI_NATIVE(rich_editor_command) {
  UI_SCOPE;
  ZxValue c = args[0], props = u_get(s, c, "props"), command = args[1];
  if (props.type != ZX_OBJECT || zx_truth(u_read(s, props, "readOnly"))) {
    UI_RETURN(zx_boolean(0));
  }
  sync_editor(s, c);
  if (u_is(command, "undo") || u_is(command, "redo")) {
    UI_RETURN(zx_boolean(restore_history(s, c, u_is(command, "redo"))));
  }
  ZxValue markdown = count > 2 ? args[2] : zx_void();
  if (markdown.type != ZX_STRING || !u_length(markdown)) {
    UI_RETURN(zx_boolean(0));
  }
  for (size_t i = 0; i < u_length(markdown); i++) {
    if (markdown.heap->text[i] == '\n' || markdown.heap->text[i] == '\r') {
      UI_RETURN(zx_boolean(0));
    }
  }
  ZxValue blocks = u_get(s, c, "blocks");
  size_t active = (size_t)u_num(s, c, "active");
  if (active >= u_length(blocks)) {
    active = 0;
  }
  ZxValue b = u_at(s, blocks, active);
  if (u_is(command, "insert")) {
    UI_RETURN(zx_boolean(insert_inline(s, c, active, b, markdown)));
  }
  if (u_is(command, "insertBlock") && !zx_truth(u_read(s, props, "singleLine"))) {
    UI_RETURN(zx_boolean(insert_block(s, c, blocks, active, b, markdown)));
  }
  UI_RETURN(zx_boolean(0));
}

static UI_NATIVE(rich_editor_history) {
  UI_SCOPE;
  ZxValue result = u_object(s);
  u_set(s, result, "canUndo", zx_boolean(u_length(u_get(s, args[0], "history")) != 0));
  u_set(s, result, "canRedo", zx_boolean(u_length(u_get(s, args[0], "redo")) != 0));
  UI_RETURN(result);
}

static UI_NATIVE(rich_editor) {
  UI_SCOPE;
  ZxValue c = u_read(s, args[0], "state");
  if (c.type != ZX_OBJECT) {
    c = editor_state(s);
  }
  u_set(s, c, "props", args[0]);
  u_set(s, c, "parser", args[1]);
  UI_RETURN(u_bind(s, event, c, RE_RENDER, 0));
}

void ui_rich_editor_register(ZxRuntime *r) {
  zx_register_native(r, "ui.RichEditor", rich_editor);
  zx_register_native(r, "ui.richEditorState", rich_editor_state);
  zx_register_native(r, "ui.richEditorCommand", rich_editor_command);
  zx_register_native(r, "ui.richEditorHistory", rich_editor_history);
}
