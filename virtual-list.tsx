import { bounds, viewport } from "ziran/ui";
import type { Element } from "ziran";

export interface RowWindow {
  first: number;
  end: number;
  before: number;
  after: number;
}

export function rowWindow(
  count: number,
  rowHeight: number,
  top: number,
  height: number,
  overscan = 2
): RowWindow {
  const first = Math.min(count, Math.max(0, Math.floor(-top / rowHeight) - overscan));
  const end = Math.min(
    count,
    Math.max(first, Math.ceil((height - top) / rowHeight) + overscan)
  );
  return { first, end, before: first * rowHeight, after: (count - end) * rowHeight };
}

interface ListProps {
  id: string;
  count: () => number;
  rowHeight: number | (() => number[]);
  rowKey?: (index: number) => string;
  retain?: () => number[];
  render: (index: number) => Element;
}

interface WindowRow {
  index: number;
  before: number;
  height: number;
}

function fixedRows(
  count: number,
  rowHeight: number,
  top: number,
  height: number,
  retained: number[]
) {
  const range = rowWindow(count, rowHeight, top, height),
    indices: number[] = [];
  for (let i = range.first; i < range.end; i++) {
    indices.push(i);
  }
  for (let i = 0; i < retained.length; i++) {
    const index = retained[i];
    if (index < 0 || index >= count || Math.floor(index) !== index) {
      continue;
    }
    let at = 0;
    while (at < indices.length && indices[at] < index) {
      at++;
    }
    if (indices[at] === index) {
      continue;
    }
    indices.push(index);
    for (let j = indices.length - 1; j > at; j--) {
      indices[j] = indices[j - 1];
    }
    indices[at] = index;
  }
  const rows: WindowRow[] = [];
  let previousEnd = 0;
  for (let i = 0; i < indices.length; i++) {
    const index = indices[i],
      offset = index * rowHeight;
    rows.push({ index, before: offset - previousEnd, height: rowHeight });
    previousEnd = offset + rowHeight;
  }
  return { rows, after: count * rowHeight - previousEnd };
}

// Retained rows stay at their original document position, even outside the
// viewport. Hosts use this for a focused control or an active pointer capture.
function windowRows(props: ListProps) {
  const count = props.count(),
    box = bounds(props.id),
    top = box ? box.y : 0,
    height = viewport().height,
    retained = props.retain ? props.retain() : [];
  if (typeof props.rowHeight === "number") {
    return fixedRows(count, props.rowHeight, top, height, retained);
  }
  const heights = props.rowHeight();
  let first = count,
    end = count,
    total = 0;
  for (let i = 0; i < count; i++) {
    const row = heights[i];
    if (first === count && top + total + row > 0) {
      first = i;
    }
    if (end === count && top + total >= height) {
      end = i;
    }
    total += row;
  }
  first = Math.max(0, first - 2);
  end = Math.min(count, Math.max(first, end + 2));
  const rows: WindowRow[] = [];
  let offset = 0,
    previousEnd = 0;
  for (let i = 0; i < count; i++) {
    let keep = i >= first && i < end;
    for (let j = 0; !keep && j < retained.length; j++) {
      keep = retained[j] === i;
    }
    if (keep) {
      const height = heights[i];
      rows.push({ index: i, before: offset - previousEnd, height });
      previousEnd = offset + height;
    }
    offset += heights[i];
  }
  return { rows, after: total - previousEnd };
}

// Native scene styles store individual dimensions as signed 16-bit values.
// Small empty blocks preserve the document height without a node per hidden row.
function space(height: number): number[] {
  const blocks: number[] = [];
  while (height > 0) {
    const part = Math.min(32760, height);
    blocks.push(part);
    height -= part;
  }
  return blocks;
}

function Spacer(props: { height: () => number }) {
  return (
    <div aria-hidden={true}>
      {space(props.height()).map((height, index) => (
        <div key={`space-${index}`} height={height} />
      ))}
    </div>
  );
}

function renderWindow(props: ListProps): Element[] {
  const window = windowRows(props);
  const rows = window.rows.map((row) => (
    <div key={props.rowKey ? props.rowKey(row.index) : `row-${row.index}`}>
      <Spacer height={() => row.before} />
      <div height={row.height}>{props.render(row.index)}</div>
    </div>
  ));
  rows.push(<Spacer height={() => window.after} />);
  return rows;
}

export function VirtualList(props: ListProps) {
  return <div id={props.id}>{renderWindow(props)}</div>;
}
