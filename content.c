#include "native.h"

static ZxValue inline_span(UiScope *s, ZxValue span) {
  static const char *styles[] = {"strong", "emphasis", "strong-emphasis",
                                 "code",   "strike",   "link"};
  static const char *tags[] = {"strong", "em", "strong", "code", "s", "span"};
  ZxValue text = u_get(s, span, "text"), style = u_get(s, span, "style");
  for (size_t i = 0; i < 6; i++) {
    if (u_is(style, styles[i])) {
      char name[64];
      snprintf(name, sizeof name, "ziran-markdown-%s", styles[i]);
      return u_node(s, tags[i], name, text);
    }
  }
  return text;
}

static ZxValue inline_range(UiScope *s, ZxValue spans, size_t from, size_t end) {
  ZxValue children = u_array(s);
  for (size_t i = from; i < end; i++) {
    u_push(s, children, inline_span(s, u_at(s, spans, i)));
  }
  return children;
}

static UI_NATIVE(markdown_line) {
  UI_SCOPE;
  ZxValue props = args[0], line = u_get(s, props, "line"),
          kind = u_get(s, line, "kind");
  if (zx_truth(u_get(s, props, "literal"))) {
    UI_RETURN(u_node(s, "p", "ziran-markdown-line", u_get(s, line, "text")));
  }
  if (u_is(kind, "blank") || u_is(kind, "rule")) {
    int rule = u_is(kind, "rule");
    ZxValue node =
        u_node(s, rule ? "hr" : "div",
               rule ? "ziran-markdown-rule" : "ziran-markdown-line", zx_void());
    u_attr(s, node, rule ? "role" : "aria-hidden",
           rule ? u_text(s, "separator") : zx_boolean(1));
    UI_RETURN(node);
  }
  ZxValue spans = u_get(s, line, "spans"), children = u_array(s);
  if (u_is(kind, "code")) {
    for (size_t i = 0; i < u_length(spans); i++) {
      u_push(s, children, u_get(s, u_at(s, spans, i), "text"));
    }
    UI_RETURN(u_node(s, "pre", "ziran-markdown-line ziran-markdown-code-block",
                     u_node(s, "code", "", children)));
  }
  if (u_length(spans) <= 64) {
    children = inline_range(s, spans, 0, u_length(spans));
  } else {
    for (size_t from = 0; from < u_length(spans); from += 64) {
      size_t end = from + 64 < u_length(spans) ? from + 64 : u_length(spans);
      u_push(s, children, u_node(s, "span", "", inline_range(s, spans, from, end)));
    }
  }
  if (u_is(kind, "heading")) {
    int level = (int)u_num(s, line, "level");
    char tag[] = "h6";
    if (level >= 1 && level <= 5) {
      tag[1] = (char)('0' + level);
    }
    UI_RETURN(u_node(s, tag, "ziran-markdown-line ziran-markdown-heading", children));
  }
  if (u_is(kind, "quote") || u_is(kind, "bullet") || u_is(kind, "ordered")) {
    ZxValue marked = u_array(s);
    ZxValue marker = u_node(s, "span", "ziran-markdown-marker",
                            u_suffix(s, u_get(s, line, "marker"), " "));
    u_attr(s, marker, "aria-hidden", zx_boolean(1));
    u_push(s, marked, marker);
    u_push(s, marked, children);
    if (u_is(kind, "quote")) {
      UI_RETURN(
          u_node(s, "blockquote", "ziran-markdown-line ziran-markdown-quote", marked));
    }
    ZxValue item = u_node(s, "li", "ziran-markdown-line", marked);
    int ordered = u_is(kind, "ordered");
    ZxValue list = u_node(s, ordered ? "ol" : "ul", "ziran-markdown-list", item);
    u_attr(s, list, "role", u_text(s, "list"));
    if (ordered) {
      char *text = zx_to_utf8(r, u_get(s, line, "marker"));
      double start = strtod(text, NULL);
      free(text);
      u_attr(s, list, "start", zx_number(start));
    }
    UI_RETURN(list);
  }
  UI_RETURN(u_node(s, "p", "ziran-markdown-line", children));
}

static ZxValue row_window(UiScope *s, double count, double row_height, double top,
                          double height, double overscan) {
  double first = fmin(count, fmax(0, floor(-top / row_height) - overscan));
  double end = fmin(count, fmax(first, ceil((height - top) / row_height) + overscan));
  ZxValue range = u_object(s);
  u_number(s, range, "first", first);
  u_number(s, range, "end", end);
  u_number(s, range, "before", first * row_height);
  u_number(s, range, "after", (count - end) * row_height);
  return range;
}

static UI_NATIVE(row_window_native) {
  UI_SCOPE;
  UI_RETURN(row_window(s, args[0].number, args[1].number, args[2].number,
                       args[3].number, count > 4 ? args[4].number : 2));
}

static ZxValue spacer(UiScope *s, double height) {
  ZxValue blocks = u_array(s);
  for (size_t i = 0; height > 0; i++) {
    double part = fmin(32760, height);
    ZxValue block = u_node(s, "div", "", zx_void());
    u_attr(s, block, "key", u_pixels(s, "space-", (double)i, ""));
    u_attr(s, block, "height", zx_number(part));
    u_push(s, blocks, block);
    height -= part;
  }
  ZxValue node = u_node(s, "div", "", blocks);
  u_attr(s, node, "aria-hidden", zx_boolean(1));
  return node;
}

static void render_row(UiScope *s, ZxValue props, ZxValue rows, size_t index,
                       double offset, double height, double *previous_end) {
  ZxValue children = u_array(s), arg = zx_number((double)index);
  u_push(s, children, spacer(s, offset - *previous_end));
  ZxValue content = u_call(s, u_get(s, props, "render"), &arg, 1);
  ZxValue body = u_node(s, "div", "", content);
  u_attr(s, body, "height", zx_number(height));
  u_push(s, children, body);
  ZxValue row = u_node(s, "div", "", children), key = u_get(s, props, "rowKey");
  u_attr(s, row, "key",
         zx_truth(key) ? u_call(s, key, &arg, 1) : u_pixels(s, "row-", index, ""));
  u_push(s, rows, row);
  *previous_end = offset + height;
}

static int compare_index(const void *a, const void *b) {
  double x = ((const ZxValue *)a)->number, y = ((const ZxValue *)b)->number;
  return (x > y) - (x < y);
}

static UI_NATIVE(list_window) {
  UI_SCOPE;
  UI_CONTEXT;
  ZxValue props = context, box = u_bounds(s, u_get(s, props, "id"));
  double count_rows = u_num(s, props, "count"),
         top = zx_truth(box) ? u_num(s, box, "y") : 0;
  double height = u_num(s, u_viewport(s), "height");
  ZxValue retained = u_read(s, props, "retain"),
          row_height = u_get(s, props, "rowHeight"), rows = u_array(s);
  double previous_end = 0, total = 0;
  if (row_height.type == ZX_NUMBER) {
    double h = row_height.number;
    ZxValue range = row_window(s, count_rows, h, top, height, 2);
    size_t first = (size_t)u_num(s, range, "first"),
           end = (size_t)u_num(s, range, "end");
    ZxValue indices = u_array(s);
    for (size_t i = first; i < end; i++) {
      u_push(s, indices, zx_number((double)i));
    }
    for (size_t i = 0; i < u_length(retained); i++) {
      double index = u_at(s, retained, i).number;
      if (index >= 0 && index < count_rows && floor(index) == index) {
        u_push(s, indices, zx_number(index));
      }
    }
    qsort(indices.heap->items, u_length(indices), sizeof(ZxValue), compare_index);
    for (size_t i = 0; i < u_length(indices); i++) {
      double index = u_at(s, indices, i).number;
      if (i && index == u_at(s, indices, i - 1).number) {
        continue;
      }
      render_row(s, props, rows, (size_t)index, index * h, h, &previous_end);
    }
    total = count_rows * h;
  } else {
    ZxValue heights = u_eval(s, row_height);
    double first = count_rows, end = count_rows;
    for (size_t i = 0; i < count_rows; i++) {
      double h = u_at(s, heights, i).number;
      if (first == count_rows && top + total + h > 0) {
        first = (double)i;
      }
      if (end == count_rows && top + total >= height) {
        end = (double)i;
      }
      total += h;
    }
    first = fmax(0, first - 2);
    end = fmin(count_rows, fmax(first, end + 2));
    double offset = 0;
    for (size_t i = 0; i < count_rows; i++) {
      int keep = i >= first && i < end;
      for (size_t j = 0; !keep && j < u_length(retained); j++) {
        keep = u_at(s, retained, j).number == i;
      }
      double h = u_at(s, heights, i).number;
      if (keep) {
        render_row(s, props, rows, i, offset, h, &previous_end);
      }
      offset += h;
    }
  }
  u_push(s, rows, spacer(s, total - previous_end));
  UI_RETURN(rows);
}

static UI_NATIVE(virtual_list) {
  UI_SCOPE;
  ZxValue node = u_node(s, "div", "", u_bind(s, list_window, args[0], 0, 0));
  u_attr(s, node, "id", u_get(s, args[0], "id"));
  UI_RETURN(node);
}

void ui_content_register(ZxRuntime *r) {
  zx_register_native(r, "ui.MarkdownLineView", markdown_line);
  zx_register_native(r, "ui.rowWindow", row_window_native);
  zx_register_native(r, "ui.VirtualList", virtual_list);
}
