#include "components.h"

static zx_value inline_span(zx_value span) {
  static const char *styles[] = {"strong", "emphasis", "strong-emphasis",
                                 "code",   "strike",   "link"};
  static const char *tags[] = {"strong", "em", "strong", "code", "s", "span"};
  static const char *classes[] = {
      "ziran-markdown-strong",          "ziran-markdown-emphasis",
      "ziran-markdown-strong-emphasis", "ziran-markdown-code",
      "ziran-markdown-strike",          "ziran-markdown-link"};
  zx_value text = u_get(span, "text"), style = u_get(span, "style");
  for (size_t i = 0; i < 6; i++) {
    if (u_is(style, styles[i])) {
      return u_node(tags[i], classes[i], text);
    }
  }
  return text;
}

static zx_value inline_range(zx_value spans, size_t from, size_t end) {
  zx_value children = zxv_array();
  for (size_t i = from; i < end; i++) {
    u_push(children, inline_span(u_at(spans, i)));
  }
  return children;
}

zx_value ui_markdown_line(zx_value props) {
  zx_value line = u_get(props, "line"), kind = u_get(line, "kind");
  if (zxv_truth(u_get(props, "literal"))) {
    return u_node("p", "ziran-markdown-line", u_get(line, "text"));
  }
  if (u_is(kind, "blank") || u_is(kind, "rule")) {
    int rule = u_is(kind, "rule");
    zx_value node =
        u_node(rule ? "hr" : "div",
               rule ? "ziran-markdown-rule" : "ziran-markdown-line", zxv_undefined());
    u_attr(node, rule ? "role" : "aria-hidden",
           rule ? zxv_string("separator") : zxv_boolean(1));
    return node;
  }
  zx_value spans = u_get(line, "spans"), children = zxv_array();
  if (u_is(kind, "code")) {
    for (size_t i = 0; i < u_length(spans); i++) {
      u_push(children, u_get(u_at(spans, i), "text"));
    }
    return u_node("pre", "ziran-markdown-line ziran-markdown-code-block",
                  u_node("code", "", children));
  }
  if (u_length(spans) <= 64) {
    children = inline_range(spans, 0, u_length(spans));
  } else {
    for (size_t from = 0; from < u_length(spans); from += 64) {
      size_t end = from + 64 < u_length(spans) ? from + 64 : u_length(spans);
      u_push(children, u_node("span", "", inline_range(spans, from, end)));
    }
  }
  if (u_is(kind, "heading")) {
    int level = (int)u_num(line, "level");
    char tag[] = "h6";
    if (level >= 1 && level <= 5) {
      tag[1] = (char)('0' + level);
    }
    return u_node(tag, "ziran-markdown-line ziran-markdown-heading", children);
  }
  if (u_is(kind, "quote") || u_is(kind, "bullet") || u_is(kind, "ordered")) {
    zx_value marked = zxv_array();
    zx_value marker =
        u_node("span", "ziran-markdown-marker", u_suffix(u_get(line, "marker"), " "));
    u_attr(marker, "aria-hidden", zxv_boolean(1));
    u_push(marked, marker);
    u_push(marked, children);
    if (u_is(kind, "quote")) {
      return u_node("blockquote", "ziran-markdown-line ziran-markdown-quote", marked);
    }
    zx_value item = u_node("li", "ziran-markdown-line", marked);
    int ordered = u_is(kind, "ordered");
    zx_value list = u_node(ordered ? "ol" : "ul", "ziran-markdown-list", item);
    u_attr(list, "role", zxv_string("list"));
    if (ordered) {
      zx_value marker = u_get(line, "marker");
      double start = 0;
      for (size_t i = 0; i < u_length(marker); i++) {
        unsigned unit = u_code(marker, i);
        if (unit < '0' || unit > '9') {
          break;
        }
        start = start * 10 + (unit - '0');
      }
      u_attr(list, "start", zxv_number(start));
    }
    return list;
  }
  return u_node("p", "ziran-markdown-line", children);
}

static zx_value row_window(double count, double row_height, double top, double height,
                           double overscan) {
  double first = u_min(count, u_max(0, floor(-top / row_height) - overscan));
  double end = u_min(count, u_max(first, ceil((height - top) / row_height) + overscan));
  zx_value range = zxv_object();
  u_number(range, "first", first);
  u_number(range, "end", end);
  u_number(range, "before", first * row_height);
  u_number(range, "after", (count - end) * row_height);
  return range;
}

zx_value ui_row_window(zx_value count, zx_value row_height, zx_value top,
                       zx_value height, zx_value overscan) {
  return row_window(u_value_number(count), u_value_number(row_height),
                    u_value_number(top), u_value_number(height),
                    u_value_number(overscan));
}

static zx_value spacer(double height) {
  zx_value blocks = zxv_array();
  for (size_t i = 0; height > 0; i++) {
    double part = u_min(32760, height);
    zx_value block = u_node("div", "", zxv_undefined());
    u_attr(block, "key", u_pixels("space-", (double)i, ""));
    u_attr(block, "height", zxv_number(part));
    /* The host can slide mounted rows, but must stop before this gap. */
    u_attr(block, "data-ziran-virtual-gap", zxv_boolean(1));
    u_push(blocks, block);
    height -= part;
  }
  zx_value node = u_node("div", "", blocks);
  u_attr(node, "aria-hidden", zxv_boolean(1));
  return node;
}

typedef struct {
  zx_value item, snapshot, previous, current, keyed;
} RowMemo;

/* Entries belong only to the current window. A changed leading gap needs a
 * new spacer, but the body can still reuse its native region. */
static void render_row(zx_value props, zx_value rows, size_t index, double offset,
                       double height, double *previous_end, const RowMemo *memo) {
  double gap = offset - *previous_end;
  *previous_end = offset + height;
  zx_value arg = zxv_number((double)index), render = u_get(props, "render");
  zx_value key_fn = u_get(props, "rowKey"), content = zxv_undefined();
  int caching = u_is_function(memo->item);
  if (!caching && !u_is_function(memo->keyed)) {
    content = zxv_call1(render, arg);
  }
  zx_value key =
      zxv_truth(key_fn) ? zxv_call1(key_fn, arg) : u_pixels("row-", index, "");
  if (u_is_function(memo->keyed)) {
    content = zxv_call2(memo->keyed, arg, key);
  }
  zx_value item = zxv_undefined(), body = zxv_undefined();
  int snapshot = caching && u_is_function(memo->snapshot);
  if (caching && zxv_is_string(key)) {
    zx_value entry = zxv_get(memo->previous, key);
    int valid = zxv_is_array(entry) && u_length(entry) == 8;
    item = snapshot ? zxv_call2(memo->snapshot, arg,
                                valid ? u_at(entry, 1) : zxv_undefined())
                    : zxv_call1(memo->item, arg);
    if (valid && u_is_object(item) && zxv_equal(u_at(entry, 0), arg) &&
        zxv_equal(u_at(entry, 1), item) && zxv_equal(u_at(entry, 2), render) &&
        zxv_truth(u_at(entry, 3)) == snapshot && u_at_number(entry, 4) == height) {
      if (u_at_number(entry, 5) == gap) {
        zxv_set(memo->current, key, entry);
        u_push(rows, u_at(entry, 7));
        return;
      }
      body = u_at(entry, 6);
    }
  }
  if (!u_is_object(body)) {
    if (caching) {
      content = zxv_call1(render, arg);
    }
    body = u_node("div", "", content);
    if (snapshot && u_is_object(item)) {
      zxv_set(body, zxv_string("nativeMemo"), zxv_array());
    }
    u_attr(body, "height", zxv_number(height));
  }
  zx_value children = zxv_array();
  u_push(children, spacer(gap));
  u_push(children, body);
  zx_value row = u_node("div", "", children);
  u_attr(row, "key", key);
  if (u_is_object(item)) {
    const zx_value fields[] = {
        arg,  item, render, zxv_boolean(snapshot), zxv_number(height), zxv_number(gap),
        body, row};
    zxv_set(memo->current, key, u_array(fields, 8));
  }
  u_push(rows, row);
}

static void sift_indices(zx_value indices, size_t at, size_t length) {
  double value = u_at_number(indices, at);
  while (at < length / 2) {
    size_t child = at * 2 + 1;
    double larger = u_at_number(indices, child);
    if (child + 1 < length) {
      double right = u_at_number(indices, child + 1);
      if (right > larger) {
        child++;
        larger = right;
      }
    }
    if (larger <= value) {
      break;
    }
    zxv_set(indices, zxv_number(at), zxv_number(larger));
    at = child;
  }
  zxv_set(indices, zxv_number(at), zxv_number(value));
}

/* Sort the visible and retained rows together in document order. */
static void sort_indices(zx_value indices, size_t length) {
  for (size_t i = length / 2; i > 0; i--) {
    sift_indices(indices, i - 1, length);
  }
  for (size_t i = length; i > 1; i--) {
    zx_value top = u_at(indices, 0);
    zxv_set(indices, zxv_number(0), u_at(indices, i - 1));
    zxv_set(indices, zxv_number(i - 1), top);
    sift_indices(indices, 0, i - 1);
  }
}

static zx_value list_window(zx_value capture, zx_value arguments) {
  zx_value context = u_at(capture, 0);
  (void)arguments;
  zx_value props = context, id = u_get(props, "id");
  zx_value mounted = u_get(props, "mountedRows");
  int controlled = u_is_function(mounted);
  zx_value box = controlled ? zxv_undefined() : zxv_bounds(id);
  double count_rows = u_num(props, "count"), top = zxv_truth(box) ? u_num(box, "y") : 0;
  double height = controlled ? 0 : u_num(zxv_viewport(), "height");
  zx_value retained = controlled ? u_eval(mounted) : u_read(props, "retain"),
           row_height = u_get(props, "rowHeight"), rows = zxv_array();
  zx_value cache = u_get(props, "rowMemo");
  RowMemo memo;
  memo.item = zxv_undefined();
  memo.keyed = u_get(props, "renderKeyed");
  if (u_is_object(cache)) {
    memo.item = u_get(cache, "item");
    memo.snapshot = u_get(cache, "snapshot");
    if (u_is_function(memo.item)) {
      /* Both hosts settle bounds before painting. Reserve the full scroll extent
       * on the measuring pass, so width-dependent snapshots are built only at
       * the measured size. Retained rows must stay mounted even on this pass. */
      if (!controlled && !zxv_truth(box) && zxv_length(id) &&
          zxv_is_number(row_height) && count_rows > 0 && u_is_function(memo.snapshot) &&
          !u_length(retained)) {
        u_push(rows, spacer(count_rows * u_value_number(row_height)));
        return rows;
      }
      memo.previous = u_get(cache, "entries");
      if (!u_is_object(memo.previous)) {
        memo.previous = zxv_object();
      }
      memo.current = zxv_object();
    }
  }
  double previous_end = 0, total = 0;
  if (zxv_is_number(row_height)) {
    double h = u_value_number(row_height);
    size_t first = 0, end = 0;
    if (!controlled) {
      zx_value range = row_window(count_rows, h, top, height, 2);
      first = (size_t)u_num(range, "first");
      end = (size_t)u_num(range, "end");
    }
    if (!u_length(retained)) {
      for (size_t i = first; i < end; i++) {
        render_row(props, rows, i, i * h, h, &previous_end, &memo);
      }
    } else {
      zx_value indices = zxv_array();
      for (size_t i = first; i < end; i++) {
        u_push(indices, zxv_number((double)i));
      }
      int sorted = 1;
      double last = end > first ? (double)(end - 1) : -1;
      for (size_t i = 0; i < u_length(retained); i++) {
        double index = u_at_number(retained, i);
        if (index >= 0 && index < count_rows && floor(index) == index) {
          sorted &= index >= last;
          last = index;
          u_push(indices, zxv_number(index));
        }
      }
      size_t length = u_length(indices);
      if (!sorted) {
        sort_indices(indices, length);
      }
      double previous_index = -1;
      for (size_t i = 0; i < length; i++) {
        double index = u_at_number(indices, i);
        if (index == previous_index) {
          continue;
        }
        previous_index = index;
        render_row(props, rows, (size_t)index, index * h, h, &previous_end, &memo);
      }
    }
    total = count_rows * h;
  } else if (controlled) {
    /* Walk measured heights once. Sort a private list of mounted indices so
     * duplicate and out-of-order requests cannot change the caller's array. */
    zx_value heights = u_eval(row_height), indices = zxv_array();
    if (u_length(heights) != count_rows) {
      zxv_throw(zxv_string("Missing row measurements"));
    }
    for (size_t i = 0; i < u_length(retained); ++i) {
      double index = u_at_number(retained, i);
      if (index >= 0 && index < count_rows && floor(index) == index) {
        u_push(indices, zxv_number(index));
      }
    }
    size_t length = u_length(indices), next = 0;
    sort_indices(indices, length);
    for (size_t i = 0; i < count_rows; ++i) {
      double h = u_at_number(heights, i);
      if (!(h > 0 && isfinite(h))) {
        zxv_throw(zxv_string("Invalid row measurement"));
      }
      if (next < length && u_at_number(indices, next) == i) {
        render_row(props, rows, i, total, h, &previous_end, &memo);
        do {
          ++next;
        } while (next < length && u_at_number(indices, next) == i);
      }
      total += h;
    }
  } else {
    zx_value heights = u_eval(row_height);
    double first = count_rows, end = count_rows;
    for (size_t i = 0; i < count_rows; i++) {
      double h = u_at_number(heights, i);
      if (first == count_rows && top + total + h > 0) {
        first = (double)i;
      }
      if (end == count_rows && top + total >= height) {
        end = (double)i;
      }
      total += h;
    }
    first = u_max(0, first - 2);
    end = u_min(count_rows, u_max(first, end + 2));
    double offset = 0;
    for (size_t i = 0; i < count_rows; i++) {
      int keep = i >= first && i < end;
      for (size_t j = 0; !keep && j < u_length(retained); j++) {
        keep = u_at_number(retained, j) == i;
      }
      double h = u_at_number(heights, i);
      if (keep) {
        render_row(props, rows, i, offset, h, &previous_end, &memo);
      }
      offset += h;
    }
  }
  u_push(rows, spacer(total - previous_end));
  if (u_is_function(memo.item)) {
    u_set(cache, "entries", memo.current);
  }
  return rows;
}

zx_value ui_virtual_list(zx_value props) {
  zx_value node = u_node("div", "", u_bind(list_window, props, 0, 0));
  u_attr(node, "id", u_get(props, "id"));
  u_attr(node, "data-ziran-measure", zxv_string("retain"));
  return node;
}
