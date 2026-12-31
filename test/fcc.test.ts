// The fcc setting: the hooks answer the marker lookups and fix DJI's message, loaded (LD_PRELOAD) in front of pretended DJI
// functions together with the mod's own qol.c, whose tg_mod_init starts them.
// Run: from a tinkerglass checkout with this mod in mods-external/qol: tsx --test mods-external/qol/test/fcc.test.ts
import assert from "node:assert/strict";
import { execFileSync, spawnSync } from "node:child_process";
import { rmSync } from "node:fs";
import { dirname, join, resolve } from "node:path";
import { fileURLToPath } from "node:url";
import { tmpDir } from "../../../host/leftovers.ts";
import { linuxC } from "../../../host/testing.ts";

const { after, before, test } = linuxC;

const DIR = resolve(dirname(fileURLToPath(import.meta.url)));
const SDK = resolve(DIR, "../../../device/sdk");
const BIN = tmpDir("tg-qol-fcc-");

// The preload and the test look for the markers here, not on the card
const MARKS = [`-DMARK_CARD="${join(BIN, "card_ham_cfg_support")}"`, `-DMARK_FACTORY="${join(BIN, "factory_ham_cfg_support")}"`];

before(() => {
  const lib = join(BIN, "libdji.so"), pre = join(BIN, "qol.so");
  execFileSync("cc", ["-shared", "-fPIC", "-O1", "-o", lib, join(DIR, "fcc_dji.c")]);
  execFileSync("cc", ["-shared", "-fPIC", "-fvisibility=hidden", "-O1", "-Wall", "-Wextra", "-std=gnu11", "-U_FORTIFY_SOURCE", "-pthread", ...MARKS,
    "-I", SDK, "-I", join(DIR, "../src"), "-o", pre, join(DIR, "../src/mod.c"), join(DIR, "../src/fcc.c"), join(DIR, "../src/rfkill/spawn.c"), "-ldl"], { stdio: "inherit" });
  execFileSync("cc", ["-O1", "-Wall", "-Wextra", "-Werror", "-std=gnu11", "-D_GNU_SOURCE", ...MARKS, "-I", SDK, "-o", join(BIN, "fcc_test"),
    join(DIR, "fcc_test.c"), lib, "-ldl", `-Wl,-rpath,${BIN}`], { stdio: "inherit" });
});
after(() => rmSync(BIN, { recursive: true, force: true }));

test("the fcc hooks answer the marker lookups and fix DJI's message", () => {
  const r = spawnSync(join(BIN, "fcc_test"), { encoding: "utf8", timeout: 60_000, env: { ...process.env, LD_PRELOAD: join(BIN, "qol.so") } });
  assert.equal(r.status, 0, `the C test failed:\n${r.stdout ?? ""}${r.stderr ?? ""}`);
});
