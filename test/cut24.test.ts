// The permanent 2.4 GHz cut on the host: the cut with a pretended init and pins that are files, and the preload's worker
// with a pretended host.
// Run: from a platform checkout with this mod in mods-external/qol: tsx --test mods-external/qol/test/cut24.test.ts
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
const BIN = tmpDir("tg-qol-cut24-");

before(() => {
  for (const name of ["quiet_test", "spawn_test"]) {
    execFileSync("cc", [
      "-O1", "-Wall", "-Wextra", "-Werror", "-std=gnu11", "-D_GNU_SOURCE", "-pthread", "-I", SDK,
      "-o", join(BIN, name), join(DIR, `${name}.c`),
    ], { stdio: "inherit" });
  }
});
after(() => rmSync(BIN, { recursive: true, force: true }));

for (const [name, what] of [
  ["quiet_test", "the 2.4 GHz module is silent while the setting is on, and back with its agent when it goes off"],
  ["spawn_test", "the preload starts the program while the setting is on and nobody holds the lock"],
] as const) {
  test(what, () => {
    const r = spawnSync(join(BIN, name), { encoding: "utf8", timeout: 60_000 });
    assert.equal(r.status, 0, `the C test failed:\n${r.stdout ?? ""}${r.stderr ?? ""}`);
  });
}
