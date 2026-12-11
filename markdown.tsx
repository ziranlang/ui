import { ui_markdown_line } from "./content.c";
import type { Element } from "ziran";
import type { MarkdownLine, MarkdownSpan } from "../text/markdown";
import "./markdown.css";

interface MarkdownLineViewProps {
  line: MarkdownLine;
  literal?: boolean;
}

export const MarkdownLineView = ui_markdown_line as (
  props: MarkdownLineViewProps
) => Element;
