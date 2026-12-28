// The defogging setting: defogger.c against a pretended DJI UI.
// Run: from a tinkerglass checkout with this mod in mods-external/qol: tsx --test mods-external/qol/test/defogger.test.ts
import assert from "node:assert/strict";
import { execFileSync, spawnSync } from "node:child_process";
import { mkdirSync, rmSync } from "node:fs";
import { dirname, join, resolve } from "node:path";
import { fileURLToPath } from "node:url";
import { tmpDir } from "../../../host/leftovers.ts";
import { linuxC } from "../../../host/testing.ts";

const { after, test } = linuxC;

const DIR = resolve(dirname(fileURLToPath(import.meta.url)));
const SDK = resolve(DIR, "../../../device/sdk");
const TMP = tmpDir("tg-qol-defogger-");
after(() => rmSync(TMP, { recursive: true, force: true }));

function run(name: string) {
  const bin = join(TMP, name);
  mkdirSync(join(TMP, "data"), { recursive: true });
  execFileSync("cc", ["-g", "-O1", "-fsanitize=address,undefined", "-fno-sanitize-recover=undefined", "-Wall", "-Wextra", "-Wno-format-truncation",
    "-std=gnu11", "-I", SDK, "-rdynamic", "-o", bin, join(DIR, `${name}.c`), "-ldl"], { stdio: "inherit" });
  return spawnSync(bin, [TMP], { encoding: "utf8", timeout: 60_000 });
}

test("stock, always on, last setting, by hand, a switch that fails, a UI that stops", () => {
  const p = run("defogger_driver");
  assert.equal(p.status, 0, p.stdout + p.stderr);
  assert.match(p.stdout, /defogger ok/);
});

test("a UI without DJI's switch is not touched", () => {
  const p = run("defogger_missing");
  assert.equal(p.status, 0, p.stdout + p.stderr);
  assert.match(p.stdout, /not found: doing nothing/);
});
