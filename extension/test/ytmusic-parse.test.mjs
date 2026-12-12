import { test } from "node:test";
import assert from "node:assert/strict";
import { readFileSync } from "node:fs";
import vm from "node:vm";
import { ytFirst, ytSecond } from "./fixtures.mjs";

const ctx = {};
vm.runInNewContext(readFileSync(new URL("../sites/ytmusic-parse.js", import.meta.url), "utf8"), { globalThis: ctx });
const raw = ctx.NFSCT_YT;
const plain = (x) => JSON.parse(JSON.stringify(x));
const P = { parsePlaylistPage: (j) => plain(raw.parsePlaylistPage(j)), parseContinuation: (j) => plain(raw.parseContinuation(j)) };

test("primera página: solo filas de la playlist, sin sugerencias ni no disponibles", () => {
  const r = P.parsePlaylistPage(ytFirst);
  assert.equal(r.name, "Carreras UG2");
  assert.equal(r.continuation, "TOKEN1");
  assert.deepEqual(r.tracks.map((t) => t.id), ["aaaaaaaaaa1", "aaaaaaaaaa3"]);
  assert.deepEqual(JSON.parse(JSON.stringify(r.tracks[0])), { id: "aaaaaaaaaa1", title: "Riders on the Storm", artist: "Snoop Dogg & The Doors", album: "Riders", durationMs: 229000 });
  assert.equal(r.tracks[1].durationMs, 3723000);
});

test("continuación", () => {
  const r = P.parseContinuation(ytSecond);
  assert.equal(r.continuation, "");
  assert.deepEqual(r.tracks.map((t) => t.title), ["Get Low"]);
});
