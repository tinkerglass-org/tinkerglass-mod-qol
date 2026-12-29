// The Set clock screen: its date arithmetic, and the program itself with tinkerglass's clock program
// (tg_clock.h runs core.hub's) against tinkerglass's fake of DJI's message tool, which keeps the fake
// goggles' clock in $TG_ROOT/clock ("UTC_SECONDS ZONE_MIN").
// Run: from a tinkerglass checkout with this mod in mods-external/qol: tsx --test mods-external/qol/test/clock.test.ts
import assert from "node:assert/strict";
import { execFileSync, spawnSync } from "node:child_process";
import { existsSync, mkdirSync, readdirSync, readFileSync, rmSync } from "node:fs";
import { dirname, join, resolve } from "node:path";
import { fileURLToPath } from "node:url";
import { buildHostHub, fakeClockTool } from "../../../device/runtime/tgd/test/hostbuild.ts";
import { tmpDir } from "../../../host/leftovers.ts";
import { linuxC } from "../../../host/testing.ts";

const { after, before, test } = linuxC;

const HERE = dirname(fileURLToPath(import.meta.url));
const MOD = resolve(HERE, ".."), REPO = resolve(HERE, "../../..");
const TMP = tmpDir("qol-clock-"), HUB = join(TMP, "tinkerglass_hub");
const CFLAGS = ["-O1", "-Wall", "-Wextra", "-std=gnu11", "-I", join(REPO, "device/sdk"), "-I", join(MOD, "clock")];

before(() => {
  buildHostHub(REPO, HUB);
  execFileSync("cc", [...CFLAGS, "-Werror", "-o", join(TMP, "wall"), join(HERE, "wall_driver.c")], { stdio: "inherit" });
  const ui = join(REPO, "device/lib/ui"), common = join(REPO, "device/runtime/common");
  execFileSync("cc", [...CFLAGS, "-DTG_HOST", "-I", common, "-I", ui, "-o", join(TMP, "clock"),
    join(MOD, "clock/clock.c"), join(ui, "ui.c"), join(ui, "draw.c"), join(common, "tgc.c"), "-lm", "-lpthread"], { stdio: "inherit" });
});
after(() => rmSync(TMP, { recursive: true, force: true }));

/** Presses the keys on fresh fake goggles in UTC+1; their clock afterwards, or null when nothing was sent. */
function run(keys: string, tool = "ok"): [number, number] | null {
  const root = join(TMP, "goggles");
  rmSync(root, { recursive: true, force: true });
  for (const d of ["run/display", "run/hub", "log"]) mkdirSync(join(root, "data/tinkerglass", d), { recursive: true });
  fakeClockTool(root);
  const r = spawnSync(join(TMP, "clock"), [], {
    encoding: "utf8", timeout: 60_000,
    env: { ...process.env, TZ: "UTC-1", TG_ROOT: root, TG_TEST_HUB: HUB, TG_TEST_TOOL: tool, TG_UI_KEYS: keys, TG_UI_FONTS: join(REPO, "device/lib/ui/font") },
  });
  assert.equal(r.status, 0, r.stdout + r.stderr);
  if (!existsSync(join(root, "calls"))) return null;
  const [utc, zone] = readFileSync(join(root, "clock"), "utf8").trim().split(" ").map(Number);
  return [utc, zone];
}

/** What the last run logged. */
function logged(): string {
  const dir = join(TMP, "goggles", "data/tinkerglass/log");
  return readdirSync(dir).map((f) => readFileSync(join(dir, f), "utf8")).join("");
}

test("wall.h: dates and steps", () => {
  assert.equal(execFileSync(join(TMP, "wall")).toString().trim(), "wall: ok");
});

test("OK sets the time shown and a changed zone; BACK sends nothing", () => {
  assert.equal(run("UP,RIGHT,DOWN,BACK"), null);
  // LEFT from the hour is the zone: UTC+1 to UTC+3, the wall time stays
  const [utc, zone] = run("LEFT,UP,UP,OK,BACK")!;
  assert.equal(zone, 180);
  assert.ok(Math.abs(utc * 1000 - (Date.now() - 2 * 3600_000)) < 5000, new Date(utc * 1000).toISOString());
});

test("with the zone untouched the goggles keep theirs", () => {
  // the fake goggles start in UTC+2 (tinkerglass's fake), the screen shows this host's UTC+1: an hour later or
  // earlier. The hour wraps without changing the date, so it is stepped away from midnight: UP before noon,
  // and close to midnight the test waits for it to pass, so the screen can't step across it
  const toMidnight = 86_400_000 - ((Date.now() + 3600_000) % 86_400_000);
  if (toMidnight < 30_000) Atomics.wait(new Int32Array(new SharedArrayBuffer(4)), 0, 0, toMidnight + 1000);
  const up = new Date(Date.now() + 3600_000).getUTCHours() < 12;
  const [utc, zone] = run(up ? "UP,OK,BACK" : "DOWN,OK,BACK")!;
  assert.equal(zone, 120);
  assert.ok(Math.abs(utc * 1000 - (Date.now() + (up ? 1 : -1) * 3600_000)) < 5000, new Date(utc * 1000).toISOString());
});

test("a refusal or no answer is no crash, and neither is taken for a set", () => {
  assert.ok(run("OK,BACK", "refuse"));
  assert.match(logged(), /not set: the goggles refused the time \(3\)/);
  assert.doesNotMatch(logged(), /clock set/);
  assert.ok(run("OK,BACK", "silent"));
  assert.match(logged(), /not set: no confirmation; the time may be set \(4\)/);
  assert.doesNotMatch(logged(), /clock set/);
});
