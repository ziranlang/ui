import { native } from "ziran";
import type { Element } from "ziran";

export interface RowWindow {
  first: number;
  end: number;
  before: number;
  after: number;
}

/** Cache pure rows. Change the returned identity whenever a render input or
 * handler changes. Return undefined for rows that read live state or use effects. */
export interface RowMemo {
  /** Without snapshot, stable object identity reuses only the row factory.
   * Ordinary JavaScript objects are copied across browser native calls, so this
   * mode requires C-owned identities for browser cache hits. Use snapshot for
   * portable reuse of JavaScript render inputs. */
  item: (index: number) => unknown;
  /** Include every render input and return the previous object only while the
   * row is current. This reuses the factory and permits native subtree reuse.
   * Return undefined for rows with live state or effects. */
  snapshot?: (index: number, previous: unknown) => unknown;
}

interface ListProps {
  id: string;
  count: () => number;
  rowHeight: number | (() => number[]);
  rowKey?: (index: number) => string;
  retain?: () => number[];
  rowMemo?: RowMemo;
  render: (index: number) => Element;
}

export const rowWindow: (
  count: number,
  rowHeight: number,
  top: number,
  height: number,
  overscan?: number
) => RowWindow = native("ui.rowWindow");
export const VirtualList: (props: ListProps) => Element = native("ui.VirtualList");
