import { ui_value_checks } from "./value-checks.c";

let calls = 0;
const values: any[] = [
  undefined,
  null,
  true,
  false,
  3.5,
  -1,
  "text",
  [1, 2],
  { length: 5 },
  () => {
    calls++;
    return 7;
  },
  () => () => 3
];
const expected = [0, 0, 1, 0, 3.5, -1, 40, 20, 100, 7, 0];
for (let i = 0; i < values.length; i++) {
  if (ui_value_checks([values[i]], 1) !== expected[i]) {
    throw new Error(`Wrong result for ${i}`);
  }
}
for (let i = 0; i < 7; i++) {
  calls = 0;
  const start = Date.now();
  const score = ui_value_checks(values, 2000);
  const elapsed = Date.now() - start;
  if (score !== 341000 || Number(calls) !== 2000) {
    throw new Error("Wrong score or binding call count");
  }
  console.log("22000 values", elapsed, "ms", score);
}
