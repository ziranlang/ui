import type { Element, ImageHandle, Resource } from "ziran";
import type { MarkdownLine } from "../text/markdown";
import type { MarkdownDocument, MarkdownOptions } from "../text/markdown_format";

export interface MarkdownLineViewProps {
  line: MarkdownLine;
  literal?: boolean;
}

export interface MarkdownDocumentViewOptions {
  id?: string;
  className?: string;
  /** Receives the resolved destination. Suppresses the host's default action. */
  onLink?: (href: string) => void;
  /** Resolve README-relative destinations using the source document's location. */
  resolveUrl?: (href: string, kind: "link" | "image") => string;
  /** Supply a live or packed image; return null/undefined while loading.
   * Rerender when ready. Pending results never become host image sources. */
  resolveImage?: (src: string) => Resource | ImageHandle | null | undefined;
}

export interface MarkdownViewProps extends MarkdownDocumentViewOptions {
  source: string;
  /** GFM defaults to true for document views. Other format defaults are retained. */
  options?: MarkdownOptions;
}

export interface MarkdownDocumentViewProps extends MarkdownDocumentViewOptions {
  document: MarkdownDocument;
}
