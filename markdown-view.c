#include "components.h"
#include "../text/uri.h"

/* The text cores own both grammars and entity decoding. This module only
 * projects their inert document content to the ordinary ZX element protocol. */
static zx_value document_nodes(zx_value nodes, zx_value options);

static zx_value resolved_url(zx_value options, zx_value url, const char *kind) {
  zx_value resolve = u_get(options, "resolveUrl");
  return u_is_function(resolve) ? zxv_call2(resolve, url, zxv_string(kind)) : url;
}

static zx_value link_click(zx_value context, zx_value arguments) {
  (void)arguments;
  zxv_call1(u_at(context, 0), u_at(context, 1));
  return zxv_boolean(1);
}

/* An inert document may activate ordinary references, never executable URL
 * schemes. Apply this after the caller's resolution as well as HTML decoding.
 * URI splitting stays in the shared text core. */
static int link_destination(zx_value href) {
  if (!zxv_is_string(href)) {
    return 0;
  }
  size_t length = u_length(href), start = 0, end = length;
  while (start < end && u_code(href, start) <= 32) {
    start++;
  }
  while (end > start && u_code(href, end - 1) <= 32) {
    end--;
  }
  char *ascii = malloc(end - start + 1);
  if (!ascii) {
    zxv_throw(zxv_string("Markdown URL allocation failed"));
  }
  size_t count = 0;
  for (size_t i = start; i < end; i++) {
    unsigned unit = u_code(href, i);
    if (unit != '\t' && unit != '\n' && unit != '\r') {
      ascii[count++] = unit >= 128 ? (char)0x80 : (char)unit;
    }
  }
  ascii[count] = 0;
  ZiranUri uri;
  ziran_uri_split(ascii, count, 1, &uri);
  int accepted = !uri.scheme_len;
  static const char *const schemes[] = {"http", "https", "mailto", "tel"};
  for (size_t i = 0; !accepted && i < u_count(schemes); i++) {
    const char *scheme = schemes[i];
    if (strlen(scheme) != uri.scheme_len) {
      continue;
    }
    accepted = 1;
    for (size_t j = 0; j < uri.scheme_len; j++) {
      unsigned char unit = (unsigned char)ascii[j];
      if ((unit >= 'A' && unit <= 'Z' ? unit + 32 : unit) != scheme[j]) {
        accepted = 0;
        break;
      }
    }
  }
  free(ascii);
  return accepted;
}

static int content_tag(zx_value tag) {
  static const char *const tags[] = {
      "a",        "abbr",       "address",    "article", "aside",  "b",       "bdi",
      "bdo",      "blockquote", "br",         "caption", "cite",   "code",    "col",
      "colgroup", "dd",         "del",        "details", "dfn",    "div",     "dl",
      "dt",       "em",         "figcaption", "figure",  "footer", "h1",      "h2",
      "h3",       "h4",         "h5",         "h6",      "header", "hr",      "i",
      "img",      "input",      "ins",        "kbd",     "li",     "main",    "mark",
      "nav",      "ol",         "p",          "pre",     "q",      "s",       "samp",
      "section",  "small",      "span",       "strong",  "sub",    "summary", "sup",
      "table",    "tbody",      "td",         "tfoot",   "th",     "thead",   "time",
      "tr",       "u",          "ul",         "var",     "wbr"};
  for (size_t i = 0; i < u_count(tags); i++) {
    if (zxv_equal(tag, zxv_string(tags[i]))) {
      return 1;
    }
  }
  return 0;
}

static void copy_attributes(zx_value props, zx_value attributes) {
  static const char *const names[] = {
      "id",      "title",   "lang",  "dir",      "style", "align", "width", "height",
      "colspan", "rowspan", "start", "reversed", "value", "open",  "scope", "datetime"};
  for (size_t i = 0; i < u_count(names); i++) {
    zx_value value = zxv_get(attributes, zxv_string(names[i]));
    if (!u_is_undefined(value)) {
      zxv_set(props, zxv_string(names[i]), value);
    }
  }
  zx_value class_name = u_get(attributes, "class");
  if (!u_is_undefined(class_name)) {
    u_set(props, "className", class_name);
  }
  if (!u_is_undefined(u_get(attributes, "open"))) {
    u_set(props, "open", zxv_boolean(1));
  }
  if (!u_is_undefined(u_get(attributes, "reversed"))) {
    u_set(props, "reversed", zxv_boolean(1));
  }
  /* HTML presentational dimensions precede author CSS. Both UI hosts then
   * resolve percentages against the same containing block. */
  zx_value style = zxv_string("");
  static const char *const dimensions[] = {"width", "height"};
  for (size_t i = 0; i < u_count(dimensions); i++) {
    zx_value value = zxv_get(attributes, zxv_string(dimensions[i]));
    if (!zxv_is_string(value) || !u_length(value)) {
      continue;
    }
    int numeric = 1;
    for (size_t j = 0; j < u_length(value); j++) {
      unsigned unit = u_code(value, j);
      if (unit < '0' || unit > '9') {
        numeric = 0;
      }
    }
    style = zxv_concat(style, zxv_string(dimensions[i]));
    style = zxv_concat(u_suffix(style, ":"), value);
    style = u_suffix(style, numeric ? "px;" : ";");
  }
  zx_value align = u_get(attributes, "align");
  if (u_is(align, "left") || u_is(align, "right") || u_is(align, "center") ||
      u_is(align, "justify")) {
    style = u_suffix(zxv_concat(u_suffix(style, "text-align:"), align), ";");
  }
  zx_value author = u_get(attributes, "style");
  if (zxv_is_string(author)) {
    style = zxv_concat(style, author);
  }
  if (u_length(style)) {
    u_set(props, "style", style);
  }
}

static zx_value document_node(zx_value node, zx_value options) {
  if (u_is(u_get(node, "kind"), "text")) {
    return u_get(node, "text");
  }
  zx_value tag = u_get(node, "tag"), attributes = u_get(node, "attributes");
  if (!u_is(u_get(node, "kind"), "element") || !content_tag(tag)) {
    return zxv_undefined();
  }
  zx_value props = zxv_object();
  copy_attributes(props, attributes);
  if (u_is(tag, "input")) {
    /* GFM task boxes are read-only document content, never form controls. */
    if (!u_is(u_get(attributes, "type"), "checkbox")) {
      return zxv_undefined();
    }
    u_set(props, "type", zxv_string("checkbox"));
    u_set(props, "disabled", zxv_boolean(1));
    u_set(props, "checked", zxv_boolean(!u_is_undefined(u_get(attributes, "checked"))));
  } else if (u_is(tag, "a")) {
    zx_value href = u_get(attributes, "href");
    if (zxv_is_string(href)) {
      href = resolved_url(options, href, "link");
      if (link_destination(href)) {
        u_set(props, "href", href);
        zx_value action = u_get(options, "onLink");
        if (u_is_function(action)) {
          u_set(props, "onClick", zxv_bind(link_click, zxv_list(action, href)));
        }
      }
    }
  } else if (u_is(tag, "img")) {
    zx_value src = resolved_url(options, u_get(attributes, "src"), "image");
    zx_value image = u_get(options, "resolveImage");
    zx_value source = u_is_function(image) ? zxv_call1(image, src) : src;
    /* Async owners return a nullish source until the real image is ready.
     * Do not create an invalid host image or retain this callback result. */
    if (u_is_undefined(source) || u_is_null(source)) {
      return zxv_undefined();
    }
    u_set(props, "src", source);
    u_set(props, "alt", u_get(attributes, "alt"));
  }
  zx_value element =
      u_element(tag, props, document_nodes(u_get(node, "children"), options));
  return u_is(tag, "table") ? u_node("div", "ziran-markdown-table", element) : element;
}

static zx_value document_nodes(zx_value nodes, zx_value options) {
  zx_value children = zxv_array();
  for (size_t i = 0; i < u_length(nodes); i++) {
    zx_value child = document_node(u_at(nodes, i), options);
    if (!u_is_undefined(child)) {
      u_push(children, child);
    }
  }
  return children;
}

static zx_value document_fragment(zx_value document) {
  zx_value html =
      zxv_call1(zxv_import("ziran/text/markdown_format.c", "renderHtml"), document);
  return zxv_call1(zxv_import("ziran/text/html_format.c", "parseFragment"), html);
}

/* Retain only inert parser output, never callbacks or caller-owned documents.
 * The unit budget includes source, fragment strings and a per-node allowance;
 * even documents containing many empty HTML elements have a bounded footprint.
 * Oversized inputs still render normally and are simply not retained. */
#define DOCUMENT_CACHE_ENTRIES 8
#define DOCUMENT_CACHE_UNITS 262144
static zx_value document_cache;
static size_t document_cache_count, document_cache_units;

static size_t fragment_units(zx_value nodes) {
  size_t units = 0;
  for (size_t i = 0; i < u_length(nodes); i++) {
    zx_value node = u_at(nodes, i), attributes = u_get(node, "attributes");
    units += 32 + u_length(u_get(node, "tag")) + u_length(u_get(node, "text"));
    zx_value keys = u_is_object(attributes) ? zxv_keys(attributes) : zxv_array();
    for (size_t j = 0; j < u_length(keys); j++) {
      zx_value key = u_at(keys, j);
      units += u_length(key) + u_length(zxv_get(attributes, key));
    }
    if (units > DOCUMENT_CACHE_UNITS) {
      return DOCUMENT_CACHE_UNITS + 1;
    }
    units += fragment_units(u_get(node, "children"));
    if (units > DOCUMENT_CACHE_UNITS) {
      return DOCUMENT_CACHE_UNITS + 1;
    }
  }
  return units;
}

static zx_value document_dialect(zx_value options) {
  if (!u_is_object(options)) {
    options = zxv_object();
  }
  zx_value dialect = zxv_object();
  int gfm = u_is_undefined(u_get(options, "gfm")) || zxv_truth(u_get(options, "gfm"));
  u_set(dialect, "gfm", zxv_boolean(gfm));
  static const char *const names[] = {"breaks", "pedantic", "autolinks", "tagfilter"};
  for (size_t i = 0; i < u_count(names); i++) {
    zx_value value = zxv_get(options, zxv_string(names[i]));
    int enabled = i >= 2 && u_is_undefined(value) ? gfm : zxv_truth(value);
    zxv_set(dialect, zxv_string(names[i]), zxv_boolean(enabled));
  }
  return dialect;
}

static unsigned dialect_key(zx_value dialect) {
  static const char *const names[] = {"gfm", "breaks", "pedantic", "autolinks",
                                      "tagfilter"};
  unsigned key = 0;
  for (size_t i = 0; i < u_count(names); i++) {
    if (zxv_truth(zxv_get(dialect, zxv_string(names[i])))) {
      key |= 1u << i;
    }
  }
  return key;
}

static zx_value cached_fragment(zx_value source, zx_value dialect) {
  unsigned key = dialect_key(dialect);
  if (!document_cache_count) {
    document_cache = zxv_array();
  }
  for (size_t i = 0; i < document_cache_count; i++) {
    zx_value entry = u_at(document_cache, i);
    if (zxv_equal(u_at(entry, 0), source) && u_at_number(entry, 1) == key) {
      for (size_t j = i; j + 1 < document_cache_count; j++) {
        zxv_set(document_cache, zxv_number(j), u_at(document_cache, j + 1));
      }
      zxv_set(document_cache, zxv_number(document_cache_count - 1), entry);
      return u_at(entry, 2);
    }
  }
  zx_value document = zxv_call2(
      zxv_import("ziran/text/markdown_format.c", "parseDocument"), source, dialect);
  zx_value fragment = document_fragment(document);
  size_t units = u_length(source) + fragment_units(u_get(fragment, "children"));
  if (units > DOCUMENT_CACHE_UNITS) {
    return fragment;
  }
  while (document_cache_count &&
         (document_cache_count == DOCUMENT_CACHE_ENTRIES ||
          document_cache_units + units > DOCUMENT_CACHE_UNITS)) {
    document_cache_units -= (size_t)u_at_number(u_at(document_cache, 0), 3);
    for (size_t i = 1; i < document_cache_count; i++) {
      zxv_set(document_cache, zxv_number(i - 1), u_at(document_cache, i));
    }
    zxv_set(document_cache, zxv_number(--document_cache_count), zxv_undefined());
  }
  zxv_set(document_cache, zxv_number(document_cache_count++),
          zxv_list(source, zxv_number(key), fragment, zxv_number(units)));
  document_cache_units += units;
  return fragment;
}

static zx_value fragment_view(zx_value fragment, zx_value options) {
  zx_value props = zxv_object(), classes = zxv_string("ziran-markdown-document");
  zx_value extra = u_get(options, "className");
  if (zxv_is_string(extra) && u_length(extra)) {
    classes = zxv_concat(u_suffix(classes, " "), extra);
  }
  u_set(props, "className", classes);
  u_set(props, "id", u_get(options, "id"));
  return u_element(zxv_string("div"), props,
                   document_nodes(u_get(fragment, "children"), options));
}

zx_value ui_markdown_document_view(zx_value props) {
  return fragment_view(document_fragment(u_get(props, "document")), props);
}

zx_value ui_markdown_view(zx_value props) {
  zx_value dialect = document_dialect(u_get(props, "options"));
  return fragment_view(cached_fragment(u_get(props, "source"), dialect), props);
}
