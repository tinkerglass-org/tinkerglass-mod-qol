// The setting rfkill_2g4_gfsk on the host: the sleep, the program that keeps it and the preload's part that runs it.
// Run: from a platform checkout with this mod in mods-external/qol: tsx --test mods-external/qol/test/rfkill.test.ts
import assert from "node:assert/strict";
import { execFileSync, spawnSync } from "node:child_process";
import { rmSync } from "node:fs";
import { dirname, join, resolve } from "node:path";
import { linuxC } from "../../../host/testing.ts";
import { fileURLToPath } from "node:url";
import { tmpDir } from "../../../host/leftovers.ts";

const { after, before, test } = linuxC;

const DIR = resolve(dirname(fileURLToPath(import.meta.url)));
const SDK = resolve(DIR, "../../../device/sdk");
const BIN = tmpDir("tg-qol-rfkill-");

before(() => {
  for (const name of ["gfsk_test", "run_test", "spawn_test"]) {
    execFileSync("cc", [
      "-O1", "-Wall", "-Wextra", "-Werror", "-std=gnu11", "-D_GNU_SOURCE", "-pthread", "-I", SDK,
      "-o", join(BIN, name), join(DIR, `${name}.c`),
    ], { stdio: "inherit" });
  }
});
after(() => rmSync(BIN, { recursive: true, force: true }));

for (const [name, what] of [
  ["gfsk_test", "the 2.4 GHz module sleeps once its agent is gone and works again with it"],
  ["run_test", "the program sleeps the module only when nothing speaks against it, and gives it back"],
  ["spawn_test", "the preload keeps the program running while the setting is on, not when tgd stops it"],
] as const) {
  test(what, () => {
    const r = spawnSync(join(BIN, name), { encoding: "utf8", timeout: 60_000 });
    assert.equal(r.status, 0, `the C test failed:\n${r.stdout ?? ""}${r.stderr ?? ""}`);
  });
}
