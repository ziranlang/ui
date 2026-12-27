import { print } from "ziran";
import { ui_virtual_list } from "../content.c";

let indices = [52, 51, 52, -1, 200, 50, 51.5];
let calls: number[] = [];
const list: any = ui_virtual_list({
  id: "controlled",
  count: () => 200,
  rowHeight: 60,
  mountedRows: () => indices,
  render: (index: number) => {
    calls.push(index);
    return index;
  }
});

function check(expected: string, tail: number) {
  calls = [];
  const rows = list.children[0]();
  if (calls.join(",") !== expected) {
    throw `unexpected rows ${calls.join(",")}`;
  }
  const blocks = rows[rows.length - 1].children[0];
  if (blocks[0].props.height !== tail) {
    throw "wrong trailing space";
  }
}

check("50,51,52", 8820);
indices = [2, 80, 81, 82];
check("2,80,81,82", 7020);
indices = [];
check("", 12000);
print("PASS explicit mounted rows and spacers");

let measured = [24, 88, 36, 44, 60];
let batches = 0;
const variable: any = ui_virtual_list({
  id: "variable",
  count: () => 5,
  rowHeight: () => {
    batches++;
    return measured;
  },
  mountedRows: () => indices,
  render: (i: number) => {
    calls.push(i);
    return i;
  }
});
indices = [3, 1, 3, -1, 5, 2.5];
calls = [];
const mixed = variable.children[0]();
if (
  calls.join() !== "1,3" ||
  indices.join() !== "3,1,3,-1,5,2.5" ||
  batches !== 1 ||
  mixed.length !== 3 ||
  mixed[0].children[0][0].children[0][0].props.height !== 24 ||
  mixed[0].children[0][1].props.height !== 88 ||
  mixed[1].children[0][0].children[0][0].props.height !== 36 ||
  mixed[2].children[0][0].props.height !== 60
) {
  throw new Error("variable-height gaps");
}
indices = [];
calls = [];
measured = [24, 92, 36, 44, 60];
const blank = variable.children[0]();
if (
  calls.length !== 0 ||
  batches !== 2 ||
  blank.length !== 1 ||
  blank[0].children[0][0].props.height !== 256
) {
  throw new Error("empty measured window");
}
print("PASS measured mounted rows and spacers");
for (const invalid of [
  [1, 2],
  [1, 2, 0, 4, 5],
  [1, 2, Infinity, 4, 5]
]) {
  measured = invalid;
  let failed = false;
  try {
    variable.children[0]();
  } catch (e) {
    failed = String(e).includes("row measurement");
  }
  if (!failed) {
    throw new Error("invalid row geometry accepted");
  }
}
