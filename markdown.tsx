import { native } from "ziran";
import type { Element } from "ziran";
import type { MarkdownLine, MarkdownSpan } from "../text/markdown";
import "./markdown.css";

interface MarkdownLineViewProps {
  line: MarkdownLine;
  literal?: boolean;
}

export const MarkdownLineView: (props: MarkdownLineViewProps) => Element =
  native("ui.MarkdownLineView");
