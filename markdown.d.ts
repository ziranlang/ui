// Generated from the ZX01 image descriptor table.
export interface MarkdownDocumentViewProps {
  id?: string;
  className?: string;
  onLink?: (arg0: string) => void;
  resolveUrl?: (arg0: string, arg1: "link" | "image") => string;
  resolveImage?: (
    arg0: string
  ) => import("ziran").Resource | import("ziran").ImageHandle | null | undefined;
  document: MarkdownDocument;
}

export interface MarkdownDocument {
  children: MarkdownNode[];
  references: Record<string, { href: string; title?: string }>;
  options: MarkdownOptions;
}

export interface MarkdownNode {
  kind: string;
  source?: string;
  text?: string;
  attributes?: Record<string, any>;
  children: MarkdownNode[];
}

export interface MarkdownOptions {
  gfm?: boolean;
  autolinks?: boolean;
  tagfilter?: boolean;
  breaks?: boolean;
  pedantic?: boolean;
}

export interface MarkdownViewProps {
  id?: string;
  className?: string;
  onLink?: (arg0: string) => void;
  resolveUrl?: (arg0: string, arg1: "link" | "image") => string;
  resolveImage?: (
    arg0: string
  ) => import("ziran").Resource | import("ziran").ImageHandle | null | undefined;
  source: string;
  options?: MarkdownOptions;
}

export interface MarkdownLineViewProps {
  line: MarkdownLine;
  literal?: boolean;
}

export type MarkdownLine = {
  text: string;
  kind:
    | "paragraph"
    | "heading"
    | "quote"
    | "bullet"
    | "ordered"
    | "code"
    | "rule"
    | "blank";
  level: number;
  marker: string;
  spans: MarkdownSpan[];
  syntax?: number[];
  contentStart?: number;
  contentEnd?: number;
};
export type MarkdownSpan = { text: string; style: SpanStyle; image?: boolean };
export type SpanStyle =
  "plain" | "strong" | "emphasis" | "code" | "link" | "strike" | "strong-emphasis";

export interface MarkdownDocumentViewOptions {
  id?: string;
  className?: string;
  onLink?: (arg0: string) => void;
  resolveUrl?: (arg0: string, arg1: "link" | "image") => string;
  resolveImage?: (
    arg0: string
  ) => import("ziran").Resource | import("ziran").ImageHandle | null | undefined;
}

export declare function MarkdownDocumentView(
  arg0: MarkdownDocumentViewProps
): import("ziran").Element;

export declare function MarkdownView(arg0: MarkdownViewProps): import("ziran").Element;

export declare function MarkdownLineView(
  arg0: MarkdownLineViewProps
): import("ziran").Element;
