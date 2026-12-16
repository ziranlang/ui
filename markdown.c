#include "components.h"

static void zx_module_init(void) {
  zxv_types("./markdown.types.d.ts");
  zxv_load("./markdown.css");
  zxv_export("MarkdownLineView", zxv_import("./content.c", "ui_markdown_line"),
             "(props: MarkdownLineViewProps) => Element");
  zxv_export("MarkdownView", zxv_import("./markdown-view.c", "ui_markdown_view"),
             "(props: MarkdownViewProps) => Element");
  zxv_export("MarkdownDocumentView",
             zxv_import("./markdown-view.c", "ui_markdown_document_view"),
             "(props: MarkdownDocumentViewProps) => Element");
}
