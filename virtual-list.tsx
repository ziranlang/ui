import { native } from "ziran";
import type { Element } from "ziran";

export interface RowWindow {
  first: number;
  end: number;
  before: number;
  after: number;
}

interface ListProps {
  id: string;
  count: () => number;
  rowHeight: number | (() => number[]);
  rowKey?: (index: number) => string;
  retain?: () => number[];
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
