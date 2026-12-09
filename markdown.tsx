import type { Element } from "ziran";
import type { MarkdownLine, MarkdownSpan } from "../text/markdown";
import "./markdown.css";

interface MarkdownLineViewProps {
  line: MarkdownLine;
  literal?: boolean;
}

function inlineSpan(span: MarkdownSpan): string | Element {
  if (span.style === "strong") {
    return <strong className="ziran-markdown-strong">{span.text}</strong>;
  }
  if (span.style === "emphasis") {
    return <em className="ziran-markdown-emphasis">{span.text}</em>;
  }
  if (span.style === "strong-emphasis") {
    return <strong className="ziran-markdown-strong-emphasis">{span.text}</strong>;
  }
  if (span.style === "code") {
    return <code className="ziran-markdown-code">{span.text}</code>;
  }
  if (span.style === "strike") {
    return <s className="ziran-markdown-strike">{span.text}</s>;
  }
  if (span.style === "link") {
    return <span className="ziran-markdown-link">{span.text}</span>;
  }
  return span.text;
}

function inlineRange(
  spans: MarkdownSpan[],
  from: number,
  end: number
): (string | Element)[] {
  const children: (string | Element)[] = [];
  for (let index = from; index < end; index++) {
    children.push(inlineSpan(spans[index]));
  }
  return children;
}

function inlineChildren(spans: MarkdownSpan[]): (string | Element)[] {
  // Native nodes allow 128 children. Plain strings do not allocate scene nodes.
  // Group dense lines while leaving room for a quote or list marker in the block.
  const groupSize = 64;
  if (spans.length <= groupSize) {
    return inlineRange(spans, 0, spans.length);
  }
  const groups: Element[] = [];
  for (let from = 0; from < spans.length; from += groupSize) {
    const children = inlineRange(spans, from, Math.min(from + groupSize, spans.length));
    groups.push(<span>{children}</span>);
  }
  return groups;
}

function heading(level: number, children: (string | Element)[]): Element {
  if (level === 1) {
    return <h1 className="ziran-markdown-line ziran-markdown-heading">{children}</h1>;
  }
  if (level === 2) {
    return <h2 className="ziran-markdown-line ziran-markdown-heading">{children}</h2>;
  }
  if (level === 3) {
    return <h3 className="ziran-markdown-line ziran-markdown-heading">{children}</h3>;
  }
  if (level === 4) {
    return <h4 className="ziran-markdown-line ziran-markdown-heading">{children}</h4>;
  }
  if (level === 5) {
    return <h5 className="ziran-markdown-line ziran-markdown-heading">{children}</h5>;
  }
  return <h6 className="ziran-markdown-line ziran-markdown-heading">{children}</h6>;
}

function marker(text: string): Element {
  return (
    <span className="ziran-markdown-marker" aria-hidden={true}>
      {text + " "}
    </span>
  );
}

// Render a line at its source position. Callers can window the source lines to
// fit the scene budget and insert their own content between these elements.
export function MarkdownLineView(props: MarkdownLineViewProps): Element {
  const line = props.line;
  if (props.literal) {
    return <p className="ziran-markdown-line">{line.text}</p>;
  }
  if (line.kind === "blank") {
    return <div className="ziran-markdown-line" aria-hidden={true} />;
  }
  if (line.kind === "rule") {
    return <hr className="ziran-markdown-rule" role="separator" />;
  }
  if (line.kind === "code") {
    return (
      <pre className="ziran-markdown-line ziran-markdown-code-block">
        <code>{line.spans.map((span) => span.text)}</code>
      </pre>
    );
  }

  const children = inlineChildren(line.spans);
  if (line.kind === "heading") {
    return heading(line.level, children);
  }
  if (line.kind === "quote") {
    return (
      <blockquote className="ziran-markdown-line ziran-markdown-quote">
        {marker(line.marker)}
        {children}
      </blockquote>
    );
  }
  if (line.kind === "bullet" || line.kind === "ordered") {
    const item = (
      <li className="ziran-markdown-line">
        {marker(line.marker)}
        {children}
      </li>
    );
    if (line.kind === "ordered") {
      const start = Number(line.marker.slice(0, -1));
      return (
        <ol className="ziran-markdown-list" role="list" start={start}>
          {item}
        </ol>
      );
    }
    return (
      <ul className="ziran-markdown-list" role="list">
        {item}
      </ul>
    );
  }
  return <p className="ziran-markdown-line">{children}</p>;
}
