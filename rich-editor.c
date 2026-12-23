#include "components.h"

/* Documents live in managed values captured by the component. A block retains
 * its original source until changed; marks are per UTF-16 unit, like selection. */
enum {
  RE_RENDER,
  RE_INPUT,
  RE_SELECT,
  RE_BLUR,
  RE_KEY,
  RE_MARK,
  RE_KIND,
  RE_CHECK,
  RE_UNDO,
  RE_ACTIVATE
};

enum { STRONG = 1, EMPHASIS = 2, CODE = 4, STRIKE = 8, LINK = 16 };

static zx_value render(zx_value);
static zx_value event(zx_value capture, zx_value arguments);
static size_t offset(zx_value c, const char *key, zx_value text);

static zx_value slice(zx_value text, size_t from, size_t end) {
  size_t length = u_length(text);
  if (end > length) {
    end = length;
  }
  if (from > end) {
    from = end;
  }
  if (from == end) {
    return __zxv_empty_string();
  }
  return zxv_method2(text, "slice", zxv_number(from), zxv_number(end));
}

static zx_value join(zx_value left, zx_value right) {
  if (!u_length(left)) {
    return u_length(right) ? right : __zxv_empty_string();
  }
  return u_length(right) ? zxv_concat(left, right) : left;
}

static int equal(zx_value left, zx_value right) {
  return zxv_is_string(left) && zxv_equal(left, right);
}

static zx_value block(const char *kind, zx_value text) {
  zx_value b = zxv_object(), marks = zxv_array(), links = zxv_array();
  u_set(b, "kind", zxv_string(kind));
  u_set(b, "text", text);
  u_set(b, "marks", marks);
  u_set(b, "links", links);
  u_set(b, "dirty", zxv_boolean(1));
  for (size_t i = 0; i < u_length(text); i++) {
    u_push(marks, zxv_number(0));
    u_push(links, zxv_string(""));
  }
  return b;
}

static int span_mark(zx_value kind) {
  return u_is(kind, "strong")            ? STRONG
         : u_is(kind, "emphasis")        ? EMPHASIS
         : u_is(kind, "strong-emphasis") ? STRONG | EMPHASIS
         : u_is(kind, "code")            ? CODE
         : u_is(kind, "strike")          ? STRIKE
         : u_is(kind, "link")            ? LINK
                                         : 0;
}

static int has_image(zx_value spans) {
  for (size_t i = 0; i < u_length(spans); i++) {
    if (zxv_truth(u_get(u_at(spans, i), "image"))) {
      return 1;
    }
  }
  return 0;
}

static zx_value parse(zx_value source, int single, int custom, zx_value fn) {
  zx_value input = single ? join(zxv_string("x "), source) : source;
  zx_value lines = zxv_call1(fn, input), blocks = zxv_array();
  int fence = 0;
  zx_value code = zxv_undefined();
  for (size_t i = 0; i < u_length(lines); i++) {
    zx_value line = u_at(lines, i), raw = u_get(line, "text");
    // The parser includes CR in line.text, but excludes it from the spans.
    // Keep CRLF on the boundary so it never enters the editable field. Fenced
    // code retains its internal line endings verbatim.
    int crlf = !single && i + 1 < u_length(lines) && u_length(raw) &&
               u_code(raw, u_length(raw) - 1) == '\r';
    if (single) {
      raw = slice(raw, 2, u_length(raw));
    }
    int delimiter =
        u_is(u_get(line, "kind"), "code") && u_length(u_get(line, "marker")) != 0;
    if (!single && delimiter) {
      if (!fence) {
        code = block("code", zxv_string(""));
        u_set(code, "raw", raw);
        u_set(code, "dirty", zxv_boolean(0));
        u_push(blocks, code);
      } else {
        if (crlf) {
          raw = slice(raw, 0, u_length(raw) - 1);
          u_set(code, "crlf", zxv_boolean(1));
        }
        u_set(code, "raw", join(u_suffix(u_get(code, "raw"), "\n"), raw));
        u_set(code, "dirty", zxv_boolean(0));
      }
      fence = !fence;
      continue;
    }
    if (!single && fence) {
      zx_value old = u_get(code, "text");
      int first = !zxv_truth(u_get(code, "hasLine"));
      u_set(code, "text", join(first ? old : u_suffix(old, "\n"), raw));
      u_set(code, "raw", join(u_suffix(u_get(code, "raw"), "\n"), raw));
      u_set(code, "hasLine", zxv_boolean(1));
      continue;
    }
    if (crlf) {
      raw = slice(raw, 0, u_length(raw) - 1);
    }
    zx_value kind = u_get(line, "kind"), spans = u_get(line, "spans");
    if (!single && custom && has_image(spans)) {
      zx_value image = block("literal", raw);
      u_set(image, "raw", raw);
      u_set(image, "crlf", zxv_boolean(crlf));
      u_set(image, "dirty", zxv_boolean(0));
      u_push(blocks, image);
      continue;
    }
    const char *name = !single && u_is(kind, "heading")   ? "heading"
                       : !single && u_is(kind, "bullet")  ? "bullet"
                       : !single && u_is(kind, "ordered") ? "ordered"
                       : !single && u_is(kind, "quote")   ? "quote"
                                                          : "paragraph";
    zx_value b = block(name, zxv_string("")), marks = u_get(b, "marks"),
             links = u_get(b, "links"), text = zxv_string("");
    u_set(b, "level", u_get(line, "level"));
    u_set(b, "marker", u_get(line, "marker"));
    /* A title is inline Markdown, including literal heading/list markers. */
    if (single && !u_is(kind, "paragraph") && !u_is(kind, "blank")) {
      text = raw;
      for (size_t j = 0; j < u_length(text); j++) {
        u_push(marks, zxv_number(0));
        u_push(links, zxv_string(""));
      }
    } else {
      size_t link_at = 0;
      for (size_t j = 0; j < u_length(spans); j++) {
        zx_value span = u_at(spans, j), part = u_get(span, "text");
        if (single && j == 0) {
          part = slice(part, 2, u_length(part));
        }
        int mark = span_mark(u_get(span, "style"));
        zx_value href = zxv_string("");
        if (mark == LINK) {
          /* Preserve each link destination when editing its label. */
          for (size_t k = link_at; k + 1 < u_length(raw); k++) {
            if (u_code(raw, k) == ']' && u_code(raw, k + 1) == '(') {
              size_t end = k + 2;
              while (end < u_length(raw) && u_code(raw, end) != ')') {
                end++;
              }
              href = slice(raw, k + 2, end);
              link_at = end + 1;
              break;
            }
          }
        }
        // Only a literal final run can shrink without shifting later styles.
        // Validate its source spelling before using display offsets in Markdown.
        if (!single && (j || mark) && j + 1 == u_length(spans) &&
            u_is(kind, "paragraph") && !zxv_is_array(u_get(line, "syntax")) &&
            mark != LINK) {
          size_t close = mark == STRONG || mark == STRIKE ? 2
                         : mark == (STRONG | EMPHASIS)    ? 3
                         : mark                           ? 1
                                                          : 0;
          size_t length = u_length(raw), units = u_length(part);
          unsigned delimiter = length ? u_code(raw, length - 1) : 0;
          int matches =
              !close || (mark == CODE     ? delimiter == '`'
                         : mark == STRIKE ? delimiter == '~'
                                          : delimiter == '*' || delimiter == '_');
          if (matches && length >= units + close && units &&
              equal(slice(raw, length - units - close, length - close), part)) {
            u_number(b, "tailStart", u_length(text));
            u_number(b, "tailClose", close);
          }
        }
        text = join(text, part);
        for (size_t k = 0; k < u_length(part); k++) {
          u_push(marks, zxv_number(mark));
          u_push(links, href);
        }
      }
      if (!u_length(spans)) {
        text = zxv_string("");
      }
    }
    if (!single && u_is(kind, "bullet") && u_length(text) >= 4 &&
        u_code(text, 0) == '[' && u_code(text, 2) == ']' && u_code(text, 3) == ' ' &&
        (u_code(text, 1) == ' ' || u_code(text, 1) == 'x' || u_code(text, 1) == 'X')) {
      u_set(b, "kind", zxv_string("check"));
      u_set(b, "checked", zxv_boolean(u_code(text, 1) != ' '));
      text = slice(text, 4, u_length(text));
      zx_value trimmed = zxv_array(), hrefs = zxv_array();
      for (size_t j = 4; j < u_length(marks); j++) {
        u_push(trimmed, u_at(marks, j));
        u_push(hrefs, u_at(links, j));
      }
      marks = trimmed;
      links = hrefs;
    }
    if (!single && zxv_is_array(u_get(line, "syntax")) && !u_is(kind, "code")) {
      if (u_is(kind, "blank") || u_is(kind, "rule")) {
        text = raw;
        for (size_t j = 0; j < u_length(text); j++) {
          u_push(marks, zxv_number(0));
          u_push(links, zxv_string(""));
        }
      }
      u_set(b, "syntax", u_get(line, "syntax"));
      u_number(b, "start",
               u_num(line, "contentStart") + (u_is(u_get(b, "kind"), "check") ? 4 : 0));
      u_set(b, "end", u_get(line, "contentEnd"));
    }
    u_set(b, "text", text);
    u_set(b, "marks", marks);
    u_set(b, "links", links);
    u_set(b, "raw", raw);
    if (crlf) {
      u_set(b, "crlf", zxv_boolean(1));
    }
    u_set(b, "dirty", zxv_boolean(0));
    u_push(blocks, b);
  }
  if (!u_length(blocks)) {
    u_push(blocks, block("paragraph", zxv_string("")));
  }
  return blocks;
}

static zx_value parse_document(zx_value c, zx_value markdown) {
  zx_value props = u_get(c, "props");
  int single = zxv_truth(u_read(props, "singleLine"));
  zx_value blocks = parse(markdown, single, u_is_function(u_get(props, "renderBlock")),
                          u_get(c, "parser"));
  /* Plain lines can use the native typing path without changing any visible
   * text on focus. Formatted lines keep their styled runs and block markers. */
  if (!single && zxv_truth(u_read(props, "deferNativeLayout")) &&
      !zxv_truth(u_read(props, "revealMarkdown"))) {
    for (size_t i = 0; i < u_length(blocks); i++) {
      zx_value b = u_at(blocks, i), raw = u_get(b, "raw");
      if (u_is(u_get(b, "kind"), "paragraph") && equal(raw, u_get(b, "text"))) {
        u_set(b, "syntax", zxv_array());
        u_number(b, "start", 0);
        u_number(b, "end", u_length(raw));
      }
    }
  }
  return blocks;
}

static zx_value joined_parts(zx_value parts, size_t first, size_t end) {
  if (first == end) {
    return __zxv_empty_string();
  }
  if (end - first == 1) {
    return u_at(parts, first);
  }
  size_t middle = first + (end - first) / 2;
  return zxv_concat(joined_parts(parts, first, middle),
                    joined_parts(parts, middle, end));
}

static zx_value escaped(zx_value text, int code) {
  size_t length = u_length(text), from = 0;
  zx_value parts = zxv_array();
  for (size_t i = 0; i < length; i++) {
    unsigned ch = u_code(text, i);
    int escape =
        ch == '\\' || ch == '`' ||
        (!code && (ch == '*' || ch == '_' || ch == '[' || ch == ']' || ch == '~'));
    if (ch == '\r' || escape) {
      u_push(parts, slice(text, from, i));
      if (escape) {
        u_push(parts, zxv_char('\\'));
      }
      from = i + (ch == '\r');
    }
  }
  u_push(parts, slice(text, from, length));
  return joined_parts(parts, 0, u_length(parts));
}

static zx_value ticks(zx_value text, size_t minimum) {
  size_t run = 0, width = minimum;
  for (size_t i = 0; i < u_length(text); i++) {
    run = u_code(text, i) == '`' ? run + 1 : 0;
    if (run >= width) {
      width = run + 1;
    }
  }
  zx_value result = __zxv_empty_string(), chunk = zxv_char('`');
  while (width) {
    if (width & 1) {
      result = zxv_concat(result, chunk);
    }
    width /= 2;
    if (width) {
      chunk = zxv_concat(chunk, chunk);
    }
  }
  return result;
}

static zx_value flatten_lines(zx_value text) {
  size_t from = 0, length = u_length(text);
  zx_value parts = zxv_array();
  for (size_t i = 0; i < length; i++) {
    unsigned ch = u_code(text, i);
    if (ch == '\n' || ch == '\r') {
      u_push(parts, slice(text, from, i));
      u_push(parts, zxv_char(' '));
      from = i + 1;
    }
  }
  u_push(parts, slice(text, from, length));
  return joined_parts(parts, 0, u_length(parts));
}

/* A plain paragraph must stay a paragraph when its typed text happens to look
 * like a heading, quote or list marker. Preserve soft line boundaries too. */
static zx_value paragraph(zx_value text) {
  zx_value out = zxv_string("");
  size_t from = 0;
  while (from < u_length(text)) {
    size_t end = from;
    while (end < u_length(text) && u_code(text, end) != '\n') {
      end++;
    }
    size_t at = from;
    while (at < end && u_code(text, at) == ' ') {
      at++;
    }
    size_t marker = at;
    while (marker < end && u_code(text, marker) >= '0' && u_code(text, marker) <= '9') {
      marker++;
    }
    int numeric = marker > at && marker < end &&
                  (u_code(text, marker) == '.' || u_code(text, marker) == ')');
    if (numeric) {
      at = marker;
    }
    int protect = at < end && (numeric || u_code(text, at) == '#' ||
                               u_code(text, at) == '>' || u_code(text, at) == '-' ||
                               u_code(text, at) == '+' || u_code(text, at) == '=');
    out = join(out, slice(text, from, protect ? at : end));
    if (protect) {
      out = join(u_suffix(out, "\\"), slice(text, at, end));
    }
    if (end < u_length(text)) {
      out = u_suffix(out, "\n");
    }
    from = end + 1;
  }
  return out;
}

static zx_value serialize_block(zx_value b) {
  if (!zxv_truth(u_get(b, "dirty"))) {
    return u_get(b, "raw");
  }
  zx_value text = u_get(b, "text"), marks = u_get(b, "marks"),
           links = u_get(b, "links"), kind = u_get(b, "kind"), out = zxv_string("");
  if (u_is(kind, "literal")) {
    return text;
  }
  if (u_is(kind, "code")) {
    zx_value fence = ticks(text, 3);
    return join(u_suffix(join(u_suffix(fence, "\n"), text), "\n"), fence);
  }
  if (u_is(kind, "heading")) {
    int level = (int)u_num(b, "level");
    for (int i = 0; i < (level > 0 && level < 7 ? level : 2); i++) {
      out = u_suffix(out, "#");
    }
    out = u_suffix(out, " ");
  } else if (u_is(kind, "check")) {
    out = zxv_string(zxv_truth(u_get(b, "checked")) ? "- [x] " : "- [ ] ");
  } else if (u_is(kind, "bullet")) {
    out = zxv_string("- ");
  } else if (u_is(kind, "ordered")) {
    out = u_suffix(u_get(b, "marker"), " ");
  } else if (u_is(kind, "quote")) {
    out = zxv_string("> ");
  }
  for (size_t from = 0; from < u_length(text);) {
    int mark = (int)u_at_number(marks, from);
    zx_value href = u_at(links, from);
    size_t end = from + 1;
    while (end < u_length(text) && (int)u_at_number(marks, end) == mark &&
           equal(href, u_at(links, end))) {
      end++;
    }
    /* Keep whitespace outside emphasis delimiters so Markdown stays valid. */
    size_t a = from, z = end;
    while (a < z && (u_code(text, a) == ' ' || u_code(text, a) == '\n')) {
      a++;
    }
    while (z > a && (u_code(text, z - 1) == ' ' || u_code(text, z - 1) == '\n')) {
      z--;
    }
    out = join(out, escaped(slice(text, from, a), 0));
    if (a < z) {
      if (mark & LINK) {
        out = u_suffix(out, "[");
      }
      if (mark & STRONG) {
        out = u_suffix(out, "**");
      }
      if (mark & EMPHASIS) {
        out = u_suffix(out, "_");
      }
      if (mark & STRIKE) {
        out = u_suffix(out, "~~");
      }
      zx_value part = slice(text, a, z), fence = ticks(part, 1);
      if (mark & CODE) {
        out = join(out, fence);
        int pad = u_code(part, 0) == '`' || u_code(part, u_length(part) - 1) == '`';
        if (pad) {
          out = u_suffix(out, " ");
        }
        out = join(out, part);
        if (pad) {
          out = u_suffix(out, " ");
        }
        out = join(out, fence);
      } else {
        out = join(out, escaped(part, 0));
      }
      if (mark & STRIKE) {
        out = u_suffix(out, "~~");
      }
      if (mark & EMPHASIS) {
        out = u_suffix(out, "_");
      }
      if (mark & STRONG) {
        out = u_suffix(out, "**");
      }
      if (mark & LINK) {
        out = u_suffix(join(u_suffix(out, "]("), href), ")");
      }
    }
    out = join(out, escaped(slice(text, z, end), 0));
    from = end;
  }
  return u_is(kind, "paragraph") ? paragraph(out) : out;
}

static zx_value source(zx_value context) {
  zx_value blocks = u_get(context, "blocks");
  if (u_length(blocks) == 1) {
    return serialize_block(u_at(blocks, 0));
  }
  zx_value lines = zxv_array();
  for (size_t i = 0; i < u_length(blocks); i++) {
    zx_value b = u_at(blocks, i), line = serialize_block(b);
    u_push(lines, zxv_truth(u_get(b, "crlf")) ? u_suffix(line, "\r") : line);
  }
  return zxv_method1(lines, "join", zxv_string("\n"));
}

static void clear_line_cache(zx_value c) {
  u_set(c, "editedBlock", zxv_undefined());
  u_set(c, "prefix", zxv_undefined());
  u_set(c, "suffix", zxv_undefined());
}

static void emit(zx_value c) {
  if (zxv_truth(u_read(u_get(c, "props"), "revealMarkdown")) ||
      zxv_truth(u_read(u_get(c, "props"), "deferNativeLayout"))) {
    /* Structural commands (join, checklist, image, toolbar) change block
     * objects directly. Refresh their source offsets before the next edit. */
    zx_value blocks = u_get(c, "blocks");
    for (size_t i = 0; i < u_length(blocks); i++) {
      zx_value b = u_at(blocks, i);
      if (zxv_truth(u_get(b, "dirty"))) {
        zx_value updated = parse_document(c, serialize_block(b));
        if (u_length(updated) == 1) {
          u_set(u_at(updated, 0), "crlf", u_get(b, "crlf"));
          zxv_set(blocks, zxv_number(i), u_at(updated, 0));
        }
      }
    }
  }
  clear_line_cache(c);
  zx_value text = source(c);
  u_set(c, "source", text);
  zxv_call1(u_get(u_get(c, "props"), "onInput"), text);
}

static size_t source_position(zx_value c, zx_value b, size_t pos);

static zx_value snapshot(zx_value c) {
  zx_value save = zxv_object(), blocks = u_get(c, "blocks");
  size_t active = (size_t)u_num(c, "active"), caret = (size_t)u_num(c, "caret");
  if (active >= u_length(blocks)) {
    active = 0;
  }
  zx_value b = u_at(blocks, active);
  if (zxv_is_array(u_get(b, "syntax"))) {
    caret = source_position(c, b, caret);
  }
  // The last emitted source is immutable. Reuse it instead of serializing
  // the entire journal entry a second time on every keystroke.
  u_set(save, "source", u_get(c, "source"));
  u_number(save, "active", active);
  u_number(save, "caret", caret);
  return save;
}

static void checkpoint(zx_value c) {
  zx_value history = u_get(c, "history");
  if (u_length(history) >= 100) {
    history = zxv_method1(history, "slice", zxv_number(u_length(history) - 99));
    u_set(c, "history", history);
  }
  u_push(history, snapshot(c));
  if (u_length(u_get(c, "redo"))) {
    u_set(c, "redo", zxv_array());
  }
}

static zx_value input_id(zx_value c, size_t index) {
  zx_value id = u_get(u_get(c, "props"), "id");
  return index == 0 ? id : join(u_suffix(id, "-block-"), u_pixels("", index, ""));
}

static void focus_block(zx_value c, size_t index, size_t caret) {
  u_number(c, "active", index);
  u_set(c, "visited", zxv_boolean(1));
  u_number(c, "anchor", caret);
  u_number(c, "caret", caret);
  if (zxv_truth(u_get(zxv_ui_capabilities(), "focus"))) {
    zxv_focus_caret(input_id(c, index), caret);
  }
}

static zx_value segment(zx_value b, size_t from, size_t end) {
  zx_value result = block("paragraph", slice(u_get(b, "text"), from, end));
  if (end == u_length(u_get(b, "text"))) {
    u_set(result, "crlf", u_get(b, "crlf"));
  }
  u_set(result, "kind", u_get(b, "kind"));
  u_set(result, "level", u_get(b, "level"));
  u_set(result, "marker", u_get(b, "marker"));
  u_set(result, "checked", u_get(b, "checked"));
  zx_value marks = zxv_array(), links = zxv_array();
  for (size_t i = from; i < end; i++) {
    u_push(marks, u_at(u_get(b, "marks"), i));
    u_push(links, u_at(u_get(b, "links"), i));
  }
  u_set(result, "marks", marks);
  u_set(result, "links", links);
  return result;
}

/* The parsed block always retains the exact source. Only the field under the
 * caret exposes its whole source line, including block and inline markers. */
static zx_value presented(zx_value c, zx_value b) {
  zx_value view = u_get(c, "presentation");
  return u_is_object(view) && zxv_equal(u_get(view, "block"), b) ? view : b;
}

static size_t hidden(size_t pos, size_t a, size_t z) {
  return pos <= a ? 0 : (pos < z ? pos : z) - a;
}

static size_t plain_position(zx_value b, size_t pos) {
  zx_value ranges = u_get(b, "syntax");
  size_t start = (size_t)u_num(b, "start"), end = (size_t)u_num(b, "end");
  if (pos <= start) {
    return 0;
  }
  if (pos >= end) {
    return u_length(u_get(b, "text"));
  }
  size_t value = pos - start;
  for (size_t i = 0; i < u_length(ranges); i += 4) {
    value -= hidden(pos, u_at_number(ranges, i), u_at_number(ranges, i + 1));
    value -= hidden(pos, u_at_number(ranges, i + 2), u_at_number(ranges, i + 3));
  }
  return value;
}

/* Positions immediately outside a styled span stay outside its delimiters.
 * This makes typing after a time insert ordinary text, including on mobile. */
static size_t source_position(zx_value c, zx_value b, size_t pos) {
  zx_value view = presented(c, b);
  if (!zxv_equal(view, b)) {
    return (size_t)u_min(pos, u_length(u_get(view, "text")));
  }
  size_t a = (size_t)u_num(b, "start"), z = (size_t)u_num(b, "end");
  zx_value ranges = u_get(b, "syntax");
  if (!u_length(ranges)) {
    return a + pos;
  }
  while (a < z) {
    size_t mid = a + (z - a) / 2;
    if (plain_position(b, mid) < pos) {
      a = mid + 1;
    } else {
      z = mid;
    }
  }
  for (size_t i = 0; i < u_length(ranges); i += 4) {
    size_t close = (size_t)u_at_number(ranges, i + 2),
           end = (size_t)u_at_number(ranges, i + 3);
    if (a == close && end > close) {
      a = end;
    }
  }
  return a;
}

static size_t reveal(zx_value c, zx_value b, size_t pos) {
  zx_value raw = u_get(b, "raw");
  if (zxv_equal(presented(c, b), b)) {
    zx_value view = zxv_object();
    u_set(view, "text", raw);
    u_set(view, "block", b);
    u_set(c, "presentation", view);
  }
  return (size_t)u_min(pos, u_length(raw));
}

/* While the source is visible the platform editor owns the text and selection.
 * Publish every edit immediately, but postpone parsing that one line until
 * formatting, a structural edit or a command actually needs its styled form. */
static void finish_line(zx_value c) {
  zx_value view = u_get(c, "presentation");
  if (!u_is_object(view) || !zxv_truth(u_get(view, "pending"))) {
    return;
  }
  zx_value parsed = parse_document(c, u_get(view, "text"));
  zx_value block = u_at(parsed, 0);
  u_set(block, "crlf", u_get(u_get(view, "block"), "crlf"));
  zxv_set(u_get(c, "blocks"), u_get(c, "active"), block);
  u_set(view, "block", block);
  u_set(view, "pending", zxv_boolean(0));
}

static void publish_line(zx_value c, zx_value b, zx_value next) {
  // Neighbouring lines are immutable until a structural edit calls emit().
  // Capture the two sides once, even when editing in a very long document.
  zx_value markdown = next, blocks = u_get(c, "blocks");
  if (u_length(blocks) > 1) {
    zx_value prefix = u_get(c, "prefix"), suffix = u_get(c, "suffix");
    if (!zxv_equal(u_get(c, "editedBlock"), b)) {
      zx_value previous = u_get(c, "source");
      size_t active = (size_t)u_num(c, "active"), start = 0;
      for (size_t i = 0; i < active; i++) {
        zx_value line = u_at(blocks, i);
        start += u_length(serialize_block(line)) + 1 + zxv_truth(u_get(line, "crlf"));
      }
      prefix = slice(previous, 0, start);
      suffix = slice(previous, start + u_length(u_get(b, "raw")), u_length(previous));
      u_set(c, "editedBlock", b);
      u_set(c, "prefix", prefix);
      u_set(c, "suffix", suffix);
    }
    markdown = join(join(prefix, next), suffix);
  }
  u_set(b, "raw", next);
  u_set(c, "source", markdown);
  zxv_call1(u_get(u_get(c, "props"), "onInput"), markdown);
}

static int edit_line(zx_value c, zx_value b, zx_value next) {
  zx_value view = presented(c, b);
  if (zxv_equal(view, b) || zxv_truth(u_get(c, "typingSet")) ||
      !zxv_is_array(u_get(b, "syntax")) ||
      zxv_as_number(zxv_method1(next, "indexOf", zxv_string("\n"))) >= 0 ||
      zxv_as_number(zxv_method1(next, "indexOf", zxv_string("\r"))) >= 0) {
    return 0;
  }
  zx_value old = u_get(view, "text");
  double caret =
      u_max(u_num(c, "anchor"), u_num(c, "caret")) + u_length(next) - u_length(old);
  caret = u_min(u_length(next), u_max(0, caret));
  u_number(c, "anchor", caret);
  u_number(c, "caret", caret);
  u_set(view, "text", next);
  u_set(view, "pending", zxv_boolean(1));
  publish_line(c, b, next);
  return 1;
}

/* Verify the native replacement against the selection. Composition, mark
 * boundaries and edits that could expose Markdown punctuation use replace_text. */
static int delete_tail(zx_value c, zx_value b, zx_value next) {
  if (!zxv_is_number(u_get(b, "tailStart")) || zxv_truth(u_get(b, "dirty")) ||
      zxv_truth(u_get(c, "typingSet")) || zxv_is_array(u_get(b, "syntax")) ||
      !zxv_truth(u_read(u_get(c, "props"), "deferNativeLayout"))) {
    return 0;
  }
  zx_value old = u_get(b, "text"), raw = u_get(b, "raw");
  size_t length = u_length(old), units = u_length(next);
  size_t end = (size_t)u_num(c, "caret");
  if (units >= length || end > length || end != u_num(c, "anchor") ||
      end < length - units) {
    return 0;
  }
  size_t count = length - units, start = end - count;
  if (start <= u_num(b, "tailStart") ||
      !equal(next, join(slice(old, 0, start), slice(old, end, length)))) {
    return 0;
  }
  // Keep emphasis delimiters adjacent to text, and avoid joining two markers.
  unsigned left = u_code(old, start - 1);
  unsigned right = end == length ? 0 : u_code(old, end);
  size_t close = (size_t)u_num(b, "tailClose");
  size_t padding = (size_t)u_num(b, "tailPadding");
  if ((!padding && close && end == length &&
       (left < ' ' || left == '\\' || left == u_code(raw, u_length(raw) - 1))) ||
      (end < length &&
       (left == '\\' || left == '*' || left == '_' || left == '`' || left == '~' ||
        left == '[' || left == ']' || right == '*' || right == '_' || right == '`' ||
        right == '~' || right == '[' || right == ']'))) {
    return 0;
  }
  zx_value markdown;
  if (padding) {
    if (end != length || count > padding) {
      return 0;
    }
    markdown = slice(raw, 0, u_length(raw) - count);
    u_number(b, "tailPadding", padding - count);
  } else {
    size_t to = u_length(raw) - close - (length - end);
    markdown = join(slice(raw, 0, to - count), slice(raw, to, u_length(raw)));
    // Keep trailing spaces outside the closing delimiter, just as serialize_block
    // does. Remember them so the next Backspace removes only the space.
    if (close && end == length && left == ' ') {
      size_t last = start;
      while (last && u_code(old, last - 1) == ' ') {
        last--;
      }
      if (last <= u_num(b, "tailStart") || u_code(old, last - 1) == '\\' ||
          u_code(old, last - 1) == u_code(raw, to)) {
        return 0;
      }
      padding = start - last;
      markdown =
          join(join(slice(raw, 0, to - count - padding), slice(raw, to, u_length(raw))),
               slice(old, last, start));
      u_number(b, "tailPadding", padding);
      for (size_t i = last; i < start; i++) {
        zxv_set(u_get(b, "marks"), zxv_number(i), zxv_number(0));
      }
    }
  }
  zxv_method2(u_get(b, "marks"), "splice", zxv_number(start), zxv_number(count));
  zxv_method2(u_get(b, "links"), "splice", zxv_number(start), zxv_number(count));
  u_set(b, "text", next);
  u_set(b, "formatted", zxv_undefined());
  u_number(c, "anchor", start);
  u_number(c, "caret", start);
  publish_line(c, b, markdown);
  return 1;
}

static void replace_source(zx_value c, size_t index, zx_value b, size_t start,
                           size_t end, zx_value inserted, zx_value native_text) {
  zx_value raw = u_get(b, "raw"), blocks = u_get(c, "blocks");
  size_t a = source_position(c, b, start), z = source_position(c, b, end);
  /* A partial deletion at the edge of a collapsed span removes letters,
   * not its invisible delimiters. Deleting the whole span removes both. */
  if (a < z && zxv_equal(presented(c, b), b)) {
    zx_value ranges = u_get(b, "syntax");
    for (size_t i = 0; i < u_length(ranges); i += 4) {
      size_t open = (size_t)u_at_number(ranges, i),
             from = (size_t)u_at_number(ranges, i + 1),
             to = (size_t)u_at_number(ranges, i + 2),
             close = (size_t)u_at_number(ranges, i + 3);
      if (a == open && z > from && z < close) {
        a = from;
      }
      if (a > open && a < to && z == close) {
        z = to;
      }
    }
  }
  zx_value prefix = join(slice(raw, 0, a), inserted);
  zx_value parsed = parse_document(c, join(prefix, slice(raw, z, u_length(raw))));
  u_set(u_at(parsed, u_length(parsed) - 1), "crlf", u_get(b, "crlf"));
  size_t line = 0, pos = a;
  for (size_t i = 0; i < u_length(inserted); i++) {
    if (u_code(inserted, i) == '\n') {
      line++;
      pos = 0;
    } else {
      pos++;
    }
  }
  if (u_length(parsed) == 1) {
    zxv_set(blocks, zxv_number(index), u_at(parsed, 0));
  } else {
    zx_value next = zxv_array();
    for (size_t i = 0; i < index; i++) {
      u_push(next, u_at(blocks, i));
    }
    for (size_t i = 0; i < u_length(parsed); i++) {
      u_push(next, u_at(parsed, i));
    }
    for (size_t i = index + 1; i < u_length(blocks); i++) {
      u_push(next, u_at(blocks, i));
    }
    u_set(c, "blocks", next);
  }
  if (line >= u_length(parsed)) {
    line = u_length(parsed) - 1;
  }
  zx_value current = u_at(parsed, line);
  u_set(c, "presentation", zxv_undefined());
  size_t caret = zxv_is_array(u_get(current, "syntax"))
                     ? reveal(c, current, pos)
                     : u_length(u_get(current, "text"));
  emit(c);
  if (line || !equal(native_text, u_get(presented(c, current), "text"))) {
    focus_block(c, index + line, caret);
  } else {
    u_number(c, "anchor", caret);
    u_number(c, "caret", caret);
  }
}

// Selections on a revealed line include its Markdown delimiters.
// Structural and toolbar operations work in the parsed text coordinate space.
static size_t styled_offset(zx_value c, zx_value b, size_t pos) {
  if (!zxv_equal(presented(c, b), b)) {
    pos = plain_position(b, source_position(c, b, pos));
  }
  return (size_t)u_min(pos, u_length(u_get(b, "text")));
}

static void split_block(zx_value c, zx_value b, size_t active, size_t anchor,
                        size_t caret, int crlf) {
  zx_value text = u_get(b, "text"), kind = u_get(b, "kind"),
           blocks = u_get(c, "blocks");
  size_t from = styled_offset(c, b, anchor < caret ? anchor : caret);
  size_t end = styled_offset(c, b, anchor < caret ? caret : anchor);
  u_set(c, "presentation", zxv_undefined());
  u_set(c, "typingSet", zxv_boolean(0));
  if (!u_length(text) && !u_is(kind, "paragraph")) {
    u_set(b, "kind", zxv_string("paragraph"));
    u_set(b, "dirty", zxv_boolean(1));
    emit(c);
    focus_block(c, active, 0);
    return;
  }
  zx_value tail = segment(b, end, u_length(text));
  if (u_is(kind, "heading")) {
    u_set(tail, "kind", zxv_string("paragraph"));
  } else if (u_is(kind, "check")) {
    u_set(tail, "checked", zxv_boolean(0));
  } else if (u_is(kind, "ordered")) {
    zx_value marker = u_get(b, "marker");
    int number = 0;
    for (size_t j = 0; j + 1 < u_length(marker); j++) {
      number = number * 10 + (int)u_code(marker, j) - '0';
    }
    u_set(tail, "marker",
          u_pixels("", number + 1,
                   u_code(marker, u_length(marker) - 1) == ')' ? ")" : "."));
  }
  zx_value next = zxv_array();
  for (size_t i = 0; i < u_length(blocks); i++) {
    if (i == active) {
      zx_value head = from == u_length(text) ? b : segment(b, 0, from);
      u_set(head, "crlf", zxv_boolean(crlf));
      u_push(next, head);
      u_push(next, tail);
    } else {
      u_push(next, u_at(blocks, i));
    }
  }
  u_set(c, "blocks", next);
  emit(c);
  focus_block(c, active + 1, 0);
}

static void replace_text(zx_value c, zx_value b, zx_value next) {
  zx_value old = u_get(presented(c, b), "text"), marks = u_get(b, "marks"),
           links = u_get(b, "links");
  size_t prefix = 0, suffix = 0, a = u_length(old), z = u_length(next);
  while (prefix < a && prefix < z && u_code(old, prefix) == u_code(next, prefix)) {
    prefix++;
  }
  while (suffix < a - prefix && suffix < z - prefix &&
         u_code(old, a - suffix - 1) == u_code(next, z - suffix - 1)) {
    suffix++;
  }
  // Native input methods can submit CRLF as one replacement. Route it
  // through the same structural edit as an Enter key, including selection.
  size_t inserted_length = z - prefix - suffix;
  int newline =
      (inserted_length == 1 && u_code(next, prefix) == '\n') ||
      ((inserted_length == 1 || inserted_length == 2) && u_code(next, prefix) == '\r' &&
       (inserted_length == 1 || u_code(next, prefix + 1) == '\n'));
  if (newline && !u_is(u_get(b, "kind"), "code") &&
      !zxv_truth(u_read(u_get(c, "props"), "singleLine"))) {
    split_block(c, b, (size_t)u_num(c, "active"), prefix, a - suffix,
                inserted_length == 2);
    return;
  }
  if (zxv_is_array(u_get(b, "syntax")) && !zxv_truth(u_get(c, "typingSet"))) {
    replace_source(c, (size_t)u_num(c, "active"), b, prefix, a - suffix,
                   slice(next, prefix, z - suffix), next);
    return;
  }
  if (!zxv_equal(presented(c, b), b)) {
    zx_value plain = u_get(b, "text"), inserted = slice(next, prefix, z - suffix);
    size_t from = styled_offset(c, b, prefix), end = styled_offset(c, b, a - suffix);
    next =
        join(join(slice(plain, 0, from), inserted), slice(plain, end, u_length(plain)));
    a = u_length(plain);
    z = u_length(next);
    prefix = from;
    suffix = a - end;
    u_set(c, "presentation", zxv_undefined());
  }
  zx_value updated = zxv_array(), hrefs = zxv_array();
  int mark = (int)u_num(c, "typing");
  if (!zxv_truth(u_get(c, "typingSet")) && prefix) {
    mark = (int)u_at_number(marks, prefix - 1);
  }
  for (size_t i = 0; i < z; i++) {
    size_t at = i < prefix ? i : i >= z - suffix ? a - (z - i) : a;
    u_push(updated, at < a ? u_at(marks, at) : zxv_number(mark));
    u_push(hrefs, at < a ? u_at(links, at) : zxv_string(""));
  }
  u_set(b, "text", next);
  u_set(b, "marks", updated);
  u_set(b, "links", hrefs);
  u_set(b, "dirty", zxv_boolean(1));
  emit(c);
  if (zxv_truth(u_get(c, "typingSet"))) {
    focus_block(c, (size_t)u_num(c, "active"), z - suffix);
  }
}

static void sync_editor(zx_value c) {
  zx_value external = u_read(u_get(c, "props"), "value");
  if (equal(external, u_get(c, "source"))) {
    return;
  }
  int revealing = u_is_object(u_get(c, "presentation"));
  zx_value blocks = parse_document(c, external);
  size_t active = (size_t)u_max(0, u_min(u_num(c, "active"), u_length(blocks) - 1));
  zx_value b = u_at(blocks, active);
  u_set(c, "presentation", zxv_undefined());
  clear_line_cache(c);
  u_set(c, "source", external);
  u_set(c, "blocks", blocks);
  u_number(c, "active", active);
  // A controlled update keeps the insertion point just like the native field.
  // Keep source coordinates while Markdown is revealed, and clamp each endpoint
  // independently so a selection survives shorter text and UTF-16 boundaries.
  if (revealing && zxv_is_array(u_get(b, "syntax"))) {
    reveal(c, b, (size_t)u_max(0, u_num(c, "caret")));
  }
  zx_value text = u_get(presented(c, b), "text");
  u_number(c, "anchor", offset(c, "anchor", text));
  u_number(c, "caret", offset(c, "caret", text));
  u_set(c, "typingSet", zxv_boolean(0));
  u_set(c, "history", zxv_array());
  u_set(c, "redo", zxv_array());
}

static int restore_document(zx_value c, zx_value save) {
  u_set(c, "presentation", zxv_undefined());
  zx_value blocks = parse_document(c, u_get(save, "source"));
  size_t active = (size_t)u_min(u_num(save, "active"), u_length(blocks) - 1);
  zx_value b = u_at(blocks, active);
  size_t caret = (size_t)u_num(save, "caret");
  u_set(c, "blocks", blocks);
  u_set(c, "typingSet", zxv_boolean(0));
  if (zxv_is_array(u_get(b, "syntax"))) {
    caret = reveal(c, b, caret);
  }
  emit(c);
  focus_block(c, active,
              (size_t)u_min(caret, u_length(u_get(presented(c, b), "text"))));
  return 1;
}

static int restore_history(zx_value c, int redo) {
  const char *key = redo ? "redo" : "history";
  zx_value history = u_get(c, key);
  size_t length = u_length(history);
  if (!length) {
    return 0;
  }
  u_push(u_get(c, redo ? "history" : "redo"), snapshot(c));
  zx_value save = zxv_method0(history, "pop");
  return restore_document(c, save);
}

static size_t offset(zx_value c, const char *key, zx_value text) {
  double value = u_num(c, key);
  size_t position = (size_t)u_max(0, u_min(value, u_length(text)));
  if (position > 0 && position < u_length(text) && u_code(text, position) >= 0xdc00 &&
      u_code(text, position) <= 0xdfff && u_code(text, position - 1) >= 0xd800 &&
      u_code(text, position - 1) <= 0xdbff) {
    position--;
  }
  return position;
}

static int insert_inline(zx_value c, size_t active, zx_value b, zx_value markdown) {
  zx_value text = u_get(presented(c, b), "text"), kind = u_get(b, "kind");
  size_t anchor = offset(c, "anchor", text), caret = offset(c, "caret", text);
  size_t start = anchor < caret ? anchor : caret, end = anchor < caret ? caret : anchor;
  if (zxv_is_array(u_get(b, "syntax"))) {
    checkpoint(c);
    replace_source(c, active, b, start, end, markdown, zxv_undefined());
    return 1;
  }
  zx_value fragment = u_is(kind, "literal") || u_is(kind, "code")
                          ? block("paragraph", markdown)
                          : u_at(parse(markdown, 1, 0, u_get(c, "parser")), 0);
  zx_value inserted = u_get(fragment, "text");
  if (!u_length(inserted) && start == end) {
    return 0;
  }
  checkpoint(c);
  zx_value parts[] = {segment(b, 0, start), fragment, segment(b, end, u_length(text))};
  zx_value next = zxv_string(""), marks = zxv_array(), links = zxv_array();
  for (size_t i = 0; i < sizeof parts / sizeof parts[0]; i++) {
    zx_value part = u_get(parts[i], "text");
    zx_value part_marks = u_get(parts[i], "marks");
    zx_value part_links = u_get(parts[i], "links");
    next = join(next, part);
    for (size_t j = 0; j < u_length(part); j++) {
      u_push(marks, u_at(part_marks, j));
      u_push(links, u_at(part_links, j));
    }
  }
  u_set(b, "text", next);
  u_set(b, "marks", marks);
  u_set(b, "links", links);
  u_set(b, "dirty", zxv_boolean(1));
  emit(c);
  focus_block(c, active, start + u_length(inserted));
  return 1;
}

static int insert_block(zx_value c, zx_value blocks, size_t active, zx_value b,
                        zx_value markdown) {
  zx_value text = u_get(b, "text"), next = zxv_array();
  size_t length = u_length(text), caret = offset(c, "caret", text);
  if (zxv_is_array(u_get(b, "syntax"))) {
    caret = plain_position(
        b, source_position(c, b, offset(c, "caret", u_get(presented(c, b), "text"))));
  }
  int code = u_is(u_get(b, "kind"), "code");
  if (code) {
    caret = length;
  }
  checkpoint(c);
  for (size_t i = 0; i < active; i++) {
    u_push(next, u_at(blocks, i));
  }
  if (caret || (!length && u_length(serialize_block(b)))) {
    u_push(next, caret == length ? b : segment(b, 0, caret));
  }
  u_push(next, u_at(parse_document(c, markdown), 0));
  size_t following = u_length(next);
  if (caret < length) {
    u_push(next, caret == 0 ? b : segment(b, caret, length));
  } else if (active + 1 == u_length(blocks)) {
    u_push(next, block("paragraph", zxv_string("")));
  }
  for (size_t i = active + 1; i < u_length(blocks); i++) {
    u_push(next, u_at(blocks, i));
  }
  u_set(c, "blocks", next);
  emit(c);
  focus_block(c, following, 0);
  return 1;
}

static double field_width(zx_value props, double unmeasured) {
  zx_value box = zxv_truth(u_get(zxv_ui_capabilities(), "bounds"))
                     ? zxv_bounds(u_get(props, "id"))
                     : zxv_undefined();
  return zxv_truth(box) ? u_num(box, "width") : unmeasured;
}

static zx_value event(zx_value capture, zx_value arguments) {
  zx_value context = u_at(capture, 0);
  int op = u_int(capture, 1);
  int index = u_int(capture, 2);
  int keyboard = op == RE_KEY;
  if (op == RE_RENDER) {
    return render(context);
  }
  zx_value props = u_get(context, "props"), blocks = u_get(context, "blocks");
  if (op == RE_KEY) {
    zx_value key = u_at(arguments, 0);
    // Inside a line the native control owns deletion, including composition
    // and selected ranges. Only a collapsed caret at zero can join blocks.
    if (u_is(u_get(key, "key"), "Backspace") &&
        (size_t)index == (size_t)u_num(context, "active") &&
        (u_num(context, "anchor") || u_num(context, "caret"))) {
      return zxv_boolean(0);
    }
    if (!zxv_truth(u_get(key, "ctrlKey")) && u_length(u_get(key, "key")) == 1) {
      return zxv_boolean(0);
    }
  }
  zx_value press = u_get(props, "onBlockPress");
  if (op == RE_ACTIVATE && u_is_function(press) &&
      (size_t)index < u_length(u_get(context, "blocks")) &&
      zxv_truth(zxv_call2(
          press, serialize_block(u_at(u_get(context, "blocks"), (size_t)index)),
          zxv_number(index)))) {
    return zxv_undefined();
  }
  if (op != RE_BLUR) {
    u_set(context, "visited", zxv_boolean(1));
  }
  size_t active = (size_t)u_num(context, "active");
  if ((op != RE_INPUT && op != RE_SELECT) || active != (size_t)index) {
    finish_line(context);
  }
  if (active >= u_length(blocks)) {
    active = 0;
  }
  if (op == RE_INPUT || op == RE_SELECT || op == RE_KEY || op == RE_CHECK) {
    active = (size_t)index;
  }
  zx_value b = u_at(blocks, active), text = u_get(b, "text");
  if (op == RE_BLUR) {
    // Preserve the insertion point for journal commands in the formatted text.
    if ((size_t)index == active && !zxv_equal(presented(context, b), b)) {
      u_number(context, "anchor",
               styled_offset(context, b, (size_t)u_num(context, "anchor")));
      u_number(context, "caret",
               styled_offset(context, b, (size_t)u_num(context, "caret")));
      u_set(context, "presentation", zxv_undefined());
    }
    return zxv_undefined();
  }
  if (op == RE_SELECT) {
    zx_value selection = u_at(arguments, 0);
    // Native focus restoration echoes the caret. Keep a pending toolbar
    // mark until the user actually moves away from the typing position.
    if (zxv_truth(u_get(context, "typingSet")) && active == u_num(context, "active") &&
        u_num(selection, "anchor") == u_num(context, "anchor") &&
        u_num(selection, "caret") == u_num(context, "caret")) {
      return zxv_undefined();
    }
    u_number(context, "active", active);
    u_set(context, "anchor", u_get(u_at(arguments, 0), "anchor"));
    u_set(context, "caret", u_get(u_at(arguments, 0), "caret"));
    u_set(context, "typingSet", zxv_boolean(0));
    if (zxv_is_array(u_get(b, "syntax")) && zxv_equal(presented(context, b), b) &&
        !zxv_truth(u_read(props, "readOnly"))) {
      size_t position = offset(context, "caret", u_get(presented(context, b), "text"));
      size_t at = reveal(context, b, source_position(context, b, position));
      if (at != position) {
        focus_block(context, active, at);
      }
    } else if (!zxv_is_array(u_get(b, "syntax"))) {
      u_set(context, "presentation", zxv_undefined());
    }
    return zxv_undefined();
  }
  if (zxv_truth(u_read(props, "readOnly"))) {
    return zxv_boolean(0);
  }
  if (op == RE_ACTIVATE) {
    focus_block(context, (size_t)index, 0);
    return zxv_undefined();
  }
  if (op == RE_INPUT) {
    if (active != u_num(context, "active")) {
      u_set(context, "typingSet", zxv_boolean(0));
    }
    u_number(context, "active", active);
    zx_value next = u_at(arguments, 0);
    if (zxv_truth(u_get(props, "singleLine"))) {
      next = flatten_lines(next);
    }
    if (!equal(next, u_get(presented(context, b), "text"))) {
      int steady =
          u_length(u_get(context, "history")) && !u_length(u_get(context, "redo"));
      size_t before = u_length(u_get(presented(context, b), "text"));
      checkpoint(context);
      if (!edit_line(context, b, next) && !delete_tail(context, b, next)) {
        finish_line(context);
        replace_text(context, u_at(blocks, active), next);
      } else if (steady && before && u_length(next) &&
                 zxv_truth(u_read(props, "deferNativeLayout"))) {
        // A native text control already paints its caret and composing text.
        // Refresh immediately at a wrap boundary or when undo/redo changes.
        double width = field_width(props, u_num(context, "fieldWidth"));
        if (width > 40 && (size_t)(before * 9 / (width - 40)) ==
                              (size_t)(u_length(next) * 9 / (width - 40))) {
          zx_value hint = zxv_object();
          u_set(hint, "nativeTextOnly", zxv_boolean(1));
          return hint;
        }
      }
    }
    return zxv_undefined();
  }
  if (op == RE_KEY) {
    zx_value e = u_at(arguments, 0), key = u_get(e, "key");
    int ctrl = zxv_truth(u_get(e, "ctrlKey")), shift = zxv_truth(u_get(e, "shiftKey"));
    if (ctrl &&
        (u_is(key, "b") || u_is(key, "B") || u_is(key, "i") || u_is(key, "I"))) {
      op = RE_MARK;
      index = u_is(key, "b") || u_is(key, "B") ? STRONG : EMPHASIS;
    } else if (ctrl &&
               (u_is(key, "z") || u_is(key, "Z") || u_is(key, "y") || u_is(key, "Y"))) {
      op = RE_UNDO;
      index = shift || u_is(key, "y") || u_is(key, "Y");
    } else if (u_is(key, "Enter") && zxv_truth(u_get(props, "singleLine"))) {
      zx_value submit = u_get(props, "onSubmit");
      if (u_is_function(submit)) {
        zxv_call0(submit);
      }
      return zxv_boolean(1);
    } else if (u_is(key, "Enter") && !shift && !u_is(u_get(b, "kind"), "code")) {
      checkpoint(context);
      split_block(context, b, active, (size_t)u_num(context, "anchor"),
                  (size_t)u_num(context, "caret"), 0);
      return zxv_boolean(1);
    } else if (u_is(key, "Backspace") && !u_num(context, "anchor") &&
               !u_num(context, "caret") && !u_is(u_get(b, "kind"), "paragraph") &&
               !u_is(u_get(b, "kind"), "literal")) {
      checkpoint(context);
      u_set(b, "kind", zxv_string("paragraph"));
      u_set(b, "dirty", zxv_boolean(1));
      emit(context);
      focus_block(context, active, 0);
      return zxv_boolean(1);
    } else if (u_num(context, "anchor") == u_num(context, "caret") &&
               ((u_is(key, "Backspace") && active && u_num(context, "caret") == 0) ||
                (u_is(key, "Delete") && active + 1 < u_length(blocks) &&
                 u_num(context, "caret") ==
                     u_length(u_get(presented(context, b), "text"))))) {
      checkpoint(context);
      if (u_is(key, "Delete")) {
        b = u_at(blocks, ++active);
        text = u_get(b, "text");
      }
      u_set(context, "presentation", zxv_undefined());
      zx_value previous = u_at(blocks, active - 1), old = u_get(previous, "text");
      size_t position = u_length(old);
      // Removing an empty final field only drops its separator. In particular,
      // do not reserialize or normalize a long styled paragraph above it.
      zx_value document = u_get(context, "source");
      if (active + 1 == u_length(blocks) && !u_length(text) &&
          u_is(u_get(b, "raw"), "") && !zxv_truth(u_get(b, "dirty")) &&
          u_length(document) && u_code(document, u_length(document) - 1) == '\n') {
        zxv_method0(blocks, "pop");
        clear_line_cache(context);
        size_t separator = zxv_truth(u_get(previous, "crlf")) ? 2 : 1;
        u_set(previous, "crlf", zxv_boolean(0));
        zx_value shortened = slice(document, 0, u_length(document) - separator);
        u_set(context, "source", shortened);
        zxv_call1(u_get(props, "onInput"), shortened);
        focus_block(context, active - 1, position);
        return zxv_boolean(1);
      }
      // Joining a blank paragraph only removes its boundary. Keep the
      // surviving block's exact source, including noncanonical inline marks.
      u_set(previous, "crlf", u_get(b, "crlf"));
      if (!position && u_is(u_get(previous, "kind"), "paragraph") &&
          u_is(u_get(previous, "raw"), "") && !zxv_truth(u_get(previous, "dirty"))) {
        zxv_set(blocks, zxv_number(active - 1), b);
      } else if (u_length(text) || !u_is(u_get(b, "raw"), "") ||
                 zxv_truth(u_get(b, "dirty"))) {
        u_set(previous, "text", join(old, text));
        zx_value marks = u_get(previous, "marks"), links = u_get(previous, "links");
        for (size_t i = 0; i < u_length(text); i++) {
          u_push(marks, u_at(u_get(b, "marks"), i));
          u_push(links, u_at(u_get(b, "links"), i));
        }
        u_set(previous, "dirty", zxv_boolean(1));
      }
      zxv_method2(blocks, "splice", zxv_number(active), zxv_number(1));
      emit(context);
      focus_block(context, active - 1, position);
      return zxv_boolean(1);
    } else if (!shift && !ctrl && u_num(context, "anchor") == u_num(context, "caret") &&
               (((u_is(key, "ArrowUp") || u_is(key, "ArrowLeft")) &&
                 !u_num(context, "caret") && active) ||
                ((u_is(key, "ArrowDown") || u_is(key, "ArrowRight")) &&
                 u_num(context, "caret") ==
                     u_length(u_get(presented(context, b), "text")) &&
                 active + 1 < u_length(blocks)))) {
      int up = u_is(key, "ArrowUp") || u_is(key, "ArrowLeft");
      u_set(context, "presentation", zxv_undefined());
      size_t next = up ? active - 1 : active + 1;
      focus_block(context, next, up ? u_length(u_get(u_at(blocks, next), "text")) : 0);
      return zxv_boolean(1);
    } else {
      return zxv_boolean(0);
    }
  }
  if (op == RE_UNDO) {
    restore_history(context, index);
    return zxv_boolean(1);
  }
  if (op != RE_MARK || u_num(context, "anchor") != u_num(context, "caret")) {
    checkpoint(context);
  }
  if (op == RE_MARK) {
    size_t a = styled_offset(context, b, (size_t)u_num(context, "anchor"));
    size_t z = styled_offset(context, b, (size_t)u_num(context, "caret"));
    size_t from = a < z ? a : z, end = a < z ? z : a;
    u_set(context, "presentation", zxv_undefined());
    zx_value marks = u_get(b, "marks");
    if (from == end) {
      int mark = zxv_truth(u_get(context, "typingSet")) ? (int)u_num(context, "typing")
                 : from ? (int)u_at_number(marks, from - 1)
                        : 0;
      u_number(context, "typing", mark ^ index);
      u_set(context, "typingSet", zxv_boolean(1));
    } else {
      int all = 1;
      for (size_t i = from; i < end && i < u_length(marks); i++) {
        all &= ((int)u_at_number(marks, i) & index) != 0;
      }
      for (size_t i = from; i < end && i < u_length(marks); i++) {
        int mark = (int)u_at_number(marks, i);
        zxv_set(marks, zxv_number(i), zxv_number(all ? mark & ~index : mark | index));
      }
      u_set(b, "dirty", zxv_boolean(1));
      emit(context);
    }
    /* Return focus to the text after a toolbar click. */
    if (!keyboard || from == end || zxv_is_array(u_get(b, "syntax"))) {
      focus_block(context, active, end);
    }
  } else if (op == RE_KIND) {
    static const char *names[] = {"paragraph", "heading", "bullet", "check",
                                  "quote",     "code",    "ordered"};
    size_t caret = styled_offset(context, b, (size_t)u_num(context, "caret"));
    u_set(context, "typingSet", zxv_boolean(0));
    u_set(context, "presentation", zxv_undefined());
    u_set(
        b, "kind",
        zxv_string(u_is(u_get(b, "kind"), names[index]) ? "paragraph" : names[index]));
    if (index == 6) {
      u_set(b, "marker", zxv_string("1."));
    }
    u_number(b, "level", 2);
    u_set(b, "dirty", zxv_boolean(1));
    emit(context);
    focus_block(context, active, caret);
  } else if (op == RE_CHECK) {
    u_set(b, "checked", zxv_boolean(!zxv_truth(u_get(b, "checked"))));
    u_set(b, "dirty", zxv_boolean(1));
    emit(context);
  }
  return zxv_boolean(1);
}

static zx_value formatted(zx_value b) {
  zx_value cached = u_get(b, "formatted");
  if (zxv_is_array(cached) && !zxv_truth(u_get(b, "dirty"))) {
    return cached;
  }
  zx_value text = u_get(b, "text"), marks = u_get(b, "marks"), nodes = zxv_array();
  for (size_t from = 0; from < u_length(text);) {
    int mark = (int)u_at_number(marks, from);
    size_t end = from + 1;
    while (end < u_length(text) && (int)u_at_number(marks, end) == mark) {
      end++;
    }
    zx_value node = u_node(mark & STRIKE ? "s"
                           : mark & LINK ? "u"
                                         : "span",
                           "", slice(text, from, end));
    zx_value css = __zxv_empty_string();
    if (mark & STRONG) {
      css = u_suffix(css, "font-weight:700;");
    }
    if (mark & EMPHASIS) {
      css = u_suffix(css, "font-style:italic;");
    }
    if (mark & CODE) {
      css = u_suffix(css, "font-family:monospace;");
    }
    if (mark & STRIKE) {
      css = u_suffix(css, "text-decoration:line-through;");
    }
    if (mark & LINK) {
      css = u_suffix(css,
                     "text-decoration:underline;"
                     "color:var(--mui-primary-ink,var(--mui-primary-main,#1976d2));");
    }
    u_attr(node, "style", css);
    u_push(nodes, node);
    from = end;
  }
  while (u_length(nodes) > 48) {
    zx_value grouped = zxv_array();
    for (size_t i = 0; i < u_length(nodes); i += 48) {
      zx_value children = zxv_array();
      for (size_t j = i; j < u_length(nodes) && j < i + 48; j++) {
        u_push(children, u_at(nodes, j));
      }
      u_push(grouped, u_node("span", "", children));
    }
    nodes = grouped;
  }
  if (!zxv_truth(u_get(b, "dirty"))) {
    u_set(b, "formatted", nodes);
  }
  return nodes;
}

static zx_value render_toolbar(zx_value c, zx_value props, zx_value blocks,
                               size_t active, int read_only) {
  zx_value tools = zxv_array();
  zx_value current = u_at(blocks, active), marks = u_get(current, "marks");
  size_t a = styled_offset(c, current, (size_t)u_num(c, "anchor"));
  size_t z = styled_offset(c, current, (size_t)u_num(c, "caret"));
  size_t from = a < z ? a : z, end = a < z ? z : a;
  int pressed = zxv_truth(u_get(c, "typingSet"))  ? (int)u_num(c, "typing")
                : from && from <= u_length(marks) ? (int)u_at_number(marks, from - 1)
                                                  : 0;
  if (from < end) {
    pressed = STRONG | EMPHASIS | CODE | STRIKE;
    for (size_t i = from; i < end && i < u_length(marks); i++) {
      pressed &= (int)u_at_number(marks, i);
    }
  }
  static const char *labels[] = {"Bold", "Italic", "Code", "Strike"};
  const int bits[] = {STRONG, EMPHASIS, CODE, STRIKE};
  for (int i = 0; i < 4; i++) {
    zx_value button = u_node("button", "", zxv_string(labels[i]));
    u_attr(button, "onClick", u_bind(event, c, RE_MARK, bits[i]));
    u_attr(button, "aria-label", zxv_string(labels[i]));
    u_attr(button, "disabled", zxv_boolean(read_only));
    u_attr(button, "aria-pressed", zxv_string(pressed & bits[i] ? "true" : "false"));
    u_attr(button, "id", u_suffix(u_get(props, "id"), labels[i]));
    u_push(tools, button);
  }
  if (!zxv_truth(u_get(props, "singleLine"))) {
    static const char *labels[] = {"Text",  "Heading",    "Bullets",      "Checklist",
                                   "Quote", "Code block", "Numbered list"};
    static const char *kinds[] = {"paragraph", "heading", "bullet", "check",
                                  "quote",     "code",    "ordered"};
    for (int i = 0; i < 7; i++) {
      zx_value button = u_node("button", "", zxv_string(labels[i]));
      u_attr(button, "aria-pressed",
             zxv_string(u_is(u_get(current, "kind"), kinds[i]) ? "true" : "false"));
      u_attr(button, "onClick", u_bind(event, c, RE_KIND, i));
      u_attr(button, "aria-label", zxv_string(labels[i]));
      u_attr(button, "disabled", zxv_boolean(read_only));
      u_attr(button, "id", u_suffix(u_get(props, "id"), labels[i]));
      u_push(tools, button);
    }
  }
  zx_value toolbar = u_node("div", "ziran-rich-toolbar", tools);
  u_attr(toolbar, "role", zxv_string("toolbar"));
  u_attr(toolbar, "aria-label", u_suffix(u_get(props, "label"), " formatting"));
  return toolbar;
}

static zx_value render(zx_value c) {
  sync_editor(c);
  zx_value props = u_get(c, "props"), blocks = u_get(c, "blocks");
  zx_value children = zxv_array(), rows = zxv_array();
  zx_value toolbar = u_read(props, "toolbar"), custom = u_get(props, "renderBlock");
  int read_only = zxv_truth(u_read(props, "readOnly"));
  if (read_only || u_is_undefined(toolbar) || zxv_truth(toolbar)) {
    finish_line(c);
  }
  int fill = zxv_truth(u_read(props, "fill"));
  size_t active = (size_t)u_num(c, "active");
  if (active >= u_length(blocks)) {
    active = 0;
  }
  if (u_is_undefined(toolbar) || zxv_truth(toolbar)) {
    u_push(children, render_toolbar(c, props, blocks, active, read_only));
  }
  /* A full-document editor lays out its rows without a width. Reading one here
   * would build the page again whenever the editor appears or resizes. */
  double width = fill ? 600 : field_width(props, 600);
  u_number(c, "fieldWidth", width);
  for (size_t i = 0; i < u_length(blocks); i++) {
    zx_value b = u_at(blocks, i);
    zx_value preview = u_is_function(custom)
                           ? zxv_call2(custom, serialize_block(b), zxv_number(i))
                           : zxv_undefined();
    /* The first line is active before anybody went there. Its source belongs to
     * editing, so a rendered block keeps its look until then. */
    if (zxv_truth(preview) &&
        (read_only || i != active || !zxv_truth(u_get(c, "visited")))) {
      zx_value wrapper =
          u_node(read_only ? "div" : "button", "ziran-rich-preview", preview);
      if (!read_only) {
        u_attr(wrapper, "onClick", u_bind(event, c, RE_ACTIVATE, (int)i));
      }
      u_push(rows, wrapper);
      continue;
    }
    // A clean inactive row has immutable content. Its callbacks capture the
    // index, so a split or join invalidates every shifted row automatically.
    int cacheable = fill && !read_only && i != active && i + 1 < u_length(blocks) &&
                    !zxv_truth(u_get(b, "dirty"));
    zx_value cached = u_get(b, "row");
    if (cacheable && u_is_object(cached) && u_num(b, "rowIndex") == i &&
        zxv_equal(u_get(b, "rowId"), u_get(props, "id")) &&
        zxv_equal(u_get(b, "rowLabel"), u_get(props, "label")) &&
        zxv_equal(u_get(b, "rowSource"), u_get(b, "raw"))) {
      u_push(rows, cached);
      continue;
    }
    zx_value kind = u_get(b, "kind"), text = u_get(b, "text"), row = zxv_array();
    zx_value view = i == active && !read_only ? presented(c, b) : b;
    int revealing = !zxv_equal(view, b);
    if (revealing) {
      kind = zxv_string("paragraph");
    }
    if (u_is(kind, "check")) {
      zx_value check = u_node("input", "ziran-rich-check", zxv_undefined());
      u_attr(check, "type", zxv_string("checkbox"));
      u_attr(check, "checked", u_get(b, "checked"));
      u_attr(check, "disabled", zxv_boolean(read_only));
      u_attr(check, "aria-label", u_suffix(text, " completed"));
      u_attr(check, "id", u_suffix(input_id(c, i), "-check"));
      u_attr(check, "onChange", u_bind(event, c, RE_CHECK, (int)i));
      u_push(row, check);
    } else if (u_is(kind, "bullet") || u_is(kind, "ordered")) {
      u_push(row, u_node("span", "ziran-rich-marker",
                         u_is(kind, "ordered") ? u_get(b, "marker") : zxv_string("•")));
    }
    const char *class_name = u_is(kind, "heading")
                                 ? "ziran-rich-field ziran-rich-heading"
                             : u_is(kind, "code") ? "ziran-rich-field ziran-rich-code"
                                                  : "ziran-rich-field";
    text = u_get(view, "text");
    zx_value input = u_node("textarea", class_name, revealing ? text : formatted(b));
    u_attr(input, "id", input_id(c, i));
    u_attr(input, "value", text);
    u_attr(input, "richText", zxv_boolean(!revealing));
    u_attr(input, "readOnly", zxv_boolean(read_only));
    u_attr(input, "aria-label", u_get(props, "label"));
    if (i == 0 && u_length(blocks) == 1) {
      u_attr(input, "placeholder", u_get(props, "placeholder"));
    }
    /* Full-document fields share the host's wrap measurement with the caret.
     * Estimating a row per N letters inserts phantom lines for narrow glyphs. */
    double height = 0;
    if (!fill) {
      size_t line_count = 1;
      double newline = zxv_as_number(zxv_method1(text, "indexOf", zxv_string("\n")));
      while (newline >= 0) {
        line_count++;
        newline = zxv_as_number(
            zxv_method2(text, "indexOf", zxv_string("\n"), zxv_number(newline + 1)));
      }
      size_t wraps = width > 40 ? (size_t)(u_length(text) * 9 / (width - 40)) : 0;
      double row_height = u_is(kind, "heading") ? 32 : 26;
      height = u_min(320, (line_count + wraps) * row_height + 8);
    }
    if (u_is(kind, "quote")) {
      // The final field fills the blank writing area. Keep the rule alongside
      // the quoted text without reducing the field's touch target.
      zx_value rule = u_node("span", "ziran-rich-quote", zxv_undefined());
      u_attr(rule, "aria-hidden", zxv_boolean(1));
      u_attr(rule, "style",
             fill ? zxv_string("align-self:stretch;")
                  : u_pixels("height:", height, "px;"));
      u_push(row, rule);
    }
    int last = fill && i + 1 == u_length(blocks) && !zxv_truth(preview);
    zx_value style =
        fill ? zxv_string("field-sizing:content;") : u_pixels("height:", height, "px;");
    if (u_is(kind, "heading")) {
      double level = u_num(b, "level");
      style = join(style, u_pixels("font-size:",
                                   level == 1   ? 26
                                   : level == 2 ? 22
                                                : 19,
                                   "px;line-height:32px;"));
    }
    u_attr(input, "style", style);
    u_attr(input, "onInput", u_bind(event, c, RE_INPUT, (int)i));
    u_attr(input, "onSelectionChange", u_bind(event, c, RE_SELECT, (int)i));
    if (zxv_is_array(u_get(b, "syntax"))) {
      u_attr(input, "onBlur", u_bind(event, c, RE_BLUR, (int)i));
    }
    u_attr(input, "onKeyDown", u_bind(event, c, RE_KEY, (int)i));
    u_push(row, input);
    zx_value wrapper = u_node(
        "div", last ? "ziran-rich-row ziran-rich-last-row" : "ziran-rich-row", row);
    u_push(rows, wrapper);
    if (cacheable) {
      u_set(b, "row", wrapper);
      u_number(b, "rowIndex", i);
      u_set(b, "rowId", u_get(props, "id"));
      u_set(b, "rowLabel", u_get(props, "label"));
      u_set(b, "rowSource", u_get(b, "raw"));
    }
    if (zxv_truth(preview)) {
      u_push(rows, u_node("div", "ziran-rich-preview", preview));
    }
  }
  u_push(children, u_node("div", "ziran-rich-blocks", rows));
  return u_node("div", fill ? "ziran-rich-editor ziran-rich-fill" : "ziran-rich-editor",
                children);
}

static zx_value editor_state(void) {
  zx_value c = zxv_object();
  u_set(c, "editor", zxv_boolean(1));
  u_set(c, "source", zxv_undefined());
  u_set(c, "history", zxv_array());
  u_set(c, "redo", zxv_array());
  return c;
}

zx_value ui_rich_editor_state(void) {
  return editor_state();
}

zx_value ui_rich_editor_command(zx_value c, zx_value command, zx_value markdown) {
  zx_value props = u_get(c, "props");
  if (!u_is_object(props) || zxv_truth(u_read(props, "readOnly"))) {
    return zxv_boolean(0);
  }
  sync_editor(c);
  finish_line(c);
  if (u_is(command, "undo") || u_is(command, "redo")) {
    return zxv_boolean(restore_history(c, u_is(command, "redo")));
  }
  if (u_is(command, "leave")) {
    u_set(c, "visited", zxv_boolean(0));
    return zxv_boolean(1);
  }
  if (!zxv_is_string(markdown) || !u_length(markdown)) {
    return zxv_boolean(0);
  }
  if (u_is(command, "replaceAll") && !zxv_truth(u_read(props, "singleLine"))) {
    if (equal(markdown, u_get(c, "source"))) {
      return zxv_boolean(0);
    }
    checkpoint(c);
    zx_value replacement = snapshot(c);
    u_set(replacement, "source", markdown);
    return zxv_boolean(restore_document(c, replacement));
  }
  for (size_t i = 0; i < u_length(markdown); i++) {
    if (u_code(markdown, i) == '\n' || u_code(markdown, i) == '\r') {
      return zxv_boolean(0);
    }
  }
  zx_value blocks = u_get(c, "blocks");
  size_t active = (size_t)u_num(c, "active");
  if (active >= u_length(blocks)) {
    active = 0;
  }
  zx_value b = u_at(blocks, active);
  if (u_is(command, "insert")) {
    return zxv_boolean(insert_inline(c, active, b, markdown));
  }
  if (u_is(command, "insertBlock") && !zxv_truth(u_read(props, "singleLine"))) {
    /* Without a place chosen by the reader a new block follows the document. */
    if (!zxv_truth(u_get(c, "visited"))) {
      active = u_length(blocks) - 1;
      b = u_at(blocks, active);
      u_number(c, "active", active);
      u_number(c, "caret", u_length(u_get(presented(c, b), "text")));
    }
    return zxv_boolean(insert_block(c, blocks, active, b, markdown));
  }
  return zxv_boolean(0);
}

zx_value ui_rich_editor_history(zx_value state) {
  zx_value result = zxv_object();
  u_set(result, "canUndo", zxv_boolean(u_length(u_get(state, "history")) != 0));
  u_set(result, "canRedo", zxv_boolean(u_length(u_get(state, "redo")) != 0));
  return result;
}

zx_value ui_rich_editor(zx_value props, zx_value parser) {
  zx_value c = u_read(props, "state");
  if (!u_is_object(c)) {
    c = editor_state();
  }
  u_set(c, "props", props);
  u_set(c, "parser", parser);
  return u_bind(event, c, RE_RENDER, 0);
}
