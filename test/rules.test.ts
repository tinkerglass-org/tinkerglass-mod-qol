// Unit tests for rules.h and mod.json consistency.
import assert from "node:assert/strict";
import { execFileSync } from "node:child_process";
import { readFileSync, rmSync } from "node:fs";
import { dirname, join, resolve } from "node:path";
import { fileURLToPath } from "node:url";
import { hostC } from "../../../host/testing.ts";
import { validateManifest } from "../../../host/core/src/mod/manifest.ts";
import { tmpDir } from "../../../host/leftovers.ts";

const { after, before, test } = hostC;

const HERE = dirname(fileURLToPath(import.meta.url));
const TMP = tmpDir("qol-rules-");
const BIN = join(TMP, "rules");

before(() => {
  execFileSync("cc", ["-O1", "-Wall", "-Wextra", "-Werror", "-std=gnu11", "-o", BIN, resolve(HERE, "rules_driver.c")]);
});
after(() => rmSync(TMP, { recursive: true, force: true }));

const manifest = validateManifest(JSON.parse(readFileSync(resolve(HERE, "../mod.json"), "utf8")));

test("mod.json config keys and defaults match QOL_CFG_SPECS 1:1", () => {
  const lines = execFileSync(BIN, ["--keys"]).toString().trim().split("\n");
  const expectedKeys = lines.map((l) => l.split("=")[0]);
  const expectedDefs = Object.fromEntries(lines.map((l) => {
    const [k, v] = l.split("=");
    return [k, v === "1"];
  }));
  // Settings outside QOL_CFG_SPECS (not bools of the rules' mask), with their types
  const own: Record<string, string> = { fcc: "enum", race_mode_exit: "enum" };
  assert.deepEqual(Object.keys(manifest.config!).filter((k) => !(k in own)), expectedKeys);
  for (const [k, type] of Object.entries(own)) assert.equal(manifest.config![k]?.type, type, `${k} is a setting of ${type}`);
  for (const [k, f] of Object.entries(manifest.config!).filter(([k]) => !(k in own))) {
    assert.equal(f.type, "bool");
    assert.equal(f.live, true);
    assert.equal(f.default, expectedDefs[k], `default mismatch for ${k}`);
  }
});

test("race_mode_exit: Off by default, Previous and 4K60 are the values qol_race_mode matches", () => {
  const f = manifest.config!.race_mode_exit;
  assert.deepEqual(f.options, ["Off", "Previous", "4K60"]);
  assert.equal(f.default, "Off");
  assert.equal(f.live, true);
});

test("rules.h C test suite passes", () => {
  const out = execFileSync(BIN).toString().trim();
  assert.equal(out, "qol_rules: ok");
});
