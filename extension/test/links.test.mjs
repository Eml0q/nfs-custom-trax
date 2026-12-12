import { test } from "node:test";
import assert from "node:assert/strict";
import { parsePlaylistLink, textKey, serviceOfUrl, normalizeContexts } from "../lib/links.js";

const ok = (link, service, playlistId) => {
  const r = parsePlaylistLink(link);
  assert.equal(r.ok, true, `${link}: ${r.error}`);
  assert.equal(r.service, service, link);
  assert.equal(r.playlistId, playlistId, link);
};
const bad = (link) => assert.equal(parsePlaylistLink(link).ok, false, link);

test("Spotify", () => {
  ok("https://open.spotify.com/playlist/37i9dQZF1DXcBWIGoYBM5M?si=abc123", "spotify", "37i9dQZF1DXcBWIGoYBM5M");
  ok("https://open.spotify.com/intl-es/playlist/37i9dQZF1DXcBWIGoYBM5M", "spotify", "37i9dQZF1DXcBWIGoYBM5M");
  ok("open.spotify.com/playlist/37i9dQZF1DXcBWIGoYBM5M", "spotify", "37i9dQZF1DXcBWIGoYBM5M");
  ok("spotify:playlist:37i9dQZF1DXcBWIGoYBM5M", "spotify", "37i9dQZF1DXcBWIGoYBM5M");
  bad("https://open.spotify.com/album/4aawyAB9vmqN3uQ7FjRGTy");
  bad("https://spotify.link/abc");
});

test("YouTube Music", () => {
  ok("https://music.youtube.com/playlist?list=PLx0sYbCqOb8TBPRdmBHs5Iftvv9TPboYG&si=x", "ytmusic", "PLx0sYbCqOb8TBPRdmBHs5Iftvv9TPboYG");
  ok("https://music.youtube.com/watch?v=dQw4w9WgXcQ&list=PLx0sYbCqOb8TBPRdmBHs5Iftvv9TPboYG", "ytmusic", "PLx0sYbCqOb8TBPRdmBHs5Iftvv9TPboYG");
  ok("https://music.youtube.com/browse/VLPLx0sYbCqOb8TBPRdmBHs5Iftvv9TPboYG", "ytmusic", "PLx0sYbCqOb8TBPRdmBHs5Iftvv9TPboYG");
  ok("https://www.youtube.com/playlist?list=PLx0sYbCqOb8TBPRdmBHs5Iftvv9TPboYG", "ytmusic", "PLx0sYbCqOb8TBPRdmBHs5Iftvv9TPboYG");
  ok("https://music.youtube.com/playlist?list=RDCLAK5uy_kmPRjHDECIcuVwnKsx2Ng7fyNgFKWNJFs", "ytmusic", "RDCLAK5uy_kmPRjHDECIcuVwnKsx2Ng7fyNgFKWNJFs");
  ok("https://music.youtube.com/playlist?list=LM", "ytmusic", "LM");
  bad("https://music.youtube.com/watch?v=dQw4w9WgXcQ&list=RDAMVMdQw4w9WgXcQ");
  bad("https://music.youtube.com/watch?v=dQw4w9WgXcQ");
});

test("TIDAL", () => {
  const id = "36ea71a8-445e-41a4-82ab-6628c581535d";
  ok(`https://tidal.com/browse/playlist/${id}`, "tidal", id);
  ok(`https://listen.tidal.com/playlist/${id}`, "tidal", id);
  ok(`https://tidal.com/playlist/${id.toUpperCase()}?u`, "tidal", id);
  bad("https://tidal.com/browse/album/12345");
  bad("https://tidal.com/browse/mix/0123abc");
});

test("otros", () => {
  bad("");
  bad("hola");
  bad("https://soundcloud.com/x/sets/y");
});

test("textKey", () => {
  assert.equal(textKey("Canción (Remastered 2011)", "Artista, Otro"), textKey("cancion", "ARTISTA"));
});

test("serviceOfUrl", () => {
  assert.equal(serviceOfUrl("https://tidal.com/browse/playlist/x"), "tidal");
  assert.equal(serviceOfUrl("https://listen.tidal.com/playlist/x"), "tidal");
  assert.equal(serviceOfUrl("https://open.spotify.com/"), "spotify");
  assert.equal(serviceOfUrl("https://music.youtube.com/watch?v=1"), "ytmusic");
  assert.equal(serviceOfUrl("https://evil.com/tidal.com"), null);
});

test("contextos", () => {
  assert.deepEqual(normalizeContexts(undefined), ["menus", "carreras", "libre"]);
  assert.deepEqual(normalizeContexts(["drag", "menus", "x"]), ["menus", "drag"]);
  assert.deepEqual(normalizeContexts([]), []);
});
