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
