#include "components.h"

static void zx_module_init(void) {
  zxv_type_source(
      "type SpanStyle = \"plain\" | \"strong\" | \"emphasis\" | \"code\" | "
      "\"link\" | \"strike\" | \"strong-emphasis\";\n"
      "type MarkdownSpan = { text: string; style: SpanStyle; image?: boolean; "
      "};\n"
      "type MarkdownLine = { text: string; kind: \"paragraph\" | \"heading\" | "
      "\"quote\" | \"bullet\" | \"ordered\" | \"code\" | \"rule\" | \"blank\"; "
      "level: number; marker: string; spans: MarkdownSpan[]; syntax?: number[]; "
      "contentStart?: number; contentEnd?: number; };\n"
      "interface MarkdownOptions { gfm?: boolean; autolinks?: boolean; "
      "tagfilter?: boolean; breaks?: boolean; pedantic?: boolean; }\n"
      "interface MarkdownNode { kind: string; source?: string; text?: string; "
      "attributes?: Record<string, any>; children: MarkdownNode[]; }\n"
      "interface MarkdownDocument { children: MarkdownNode[]; references: "
      "Record<string, { href: string; title?: string; }>; options: "
      "MarkdownOptions; }\n"
      "export interface MarkdownLineViewProps { line: MarkdownLine; literal?: "
      "boolean; }\n"
      "export interface MarkdownDocumentViewOptions { id?: string; className?: "
      "string; onLink?: (href: string) => void; resolveUrl?: (href: string, "
      "kind: \"link\" | \"image\") => string; resolveImage?: (src: string) => "
      "Resource | ImageHandle | null | undefined; }\n"
      "export interface MarkdownViewProps extends MarkdownDocumentViewOptions { "
      "source: string; options?: MarkdownOptions; }\n"
      "export interface MarkdownDocumentViewProps extends "
      "MarkdownDocumentViewOptions { document: MarkdownDocument; }\n"
      "export declare const MarkdownLineView: (props: MarkdownLineViewProps) => "
      "Element;\n"
      "export declare const MarkdownView: (props: MarkdownViewProps) => "
      "Element;\n"
      "export declare const MarkdownDocumentView: (props: "
      "MarkdownDocumentViewProps) => Element;\n");
  zxv_load("./markdown.css");
  zxv_export("MarkdownLineView", zxv_import("./content.c", "ui_markdown_line"));
  zxv_export("MarkdownView", zxv_import("./markdown-view.c", "ui_markdown_view"));
  zxv_export("MarkdownDocumentView",
             zxv_import("./markdown-view.c", "ui_markdown_document_view"));
}
