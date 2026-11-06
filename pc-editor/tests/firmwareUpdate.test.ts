// Tests de la mise à jour firmware (src/protocol/firmwareUpdate.ts), sans
// carte. Lancés avec `npm test`.
import { test } from "node:test";
import assert from "node:assert/strict";
import {
  checkFirmwareImage,
  crc32,
  runFirmwareUpdate,
  toBase64,
  UPDATE_CHUNK_BYTES,
  UPDATE_SLOT_MAX,
} from "../src/protocol/firmwareUpdate.ts";
import { updateBeginFrame, updateChunkFrame, updateEndFrame } from "../src/protocol/commands.ts";

const sameBytes = (a: Uint8Array, b: Uint8Array) => a.length === b.length && a.every((v, i) => v === b[i]);

test("CRC-32 : vecteur de référence (identique au firmware et à Python)", () => {
  assert.equal(crc32(new TextEncoder().encode("123456789")), 0xcbf43926);
  assert.equal(crc32(new Uint8Array(0)), 0);
});

test("base64 : vecteurs standards", () => {
  assert.equal(toBase64(new TextEncoder().encode("Man")), "TWFu");
  assert.equal(toBase64(new TextEncoder().encode("Ma")), "TWE=");
  assert.equal(toBase64(new TextEncoder().encode("M")), "TQ==");
});

test("vérification d'image : en-tête ESP32 et taille", () => {
  assert.equal(checkFirmwareImage(new Uint8Array(0)), "fichier vide");
  assert.match(checkFirmwareImage(new Uint8Array([0x00, 1, 2])) ?? "", /pas une image ESP32/);
  const big = new Uint8Array(UPDATE_SLOT_MAX + 1);
  big[0] = 0xe9;
  assert.match(checkFirmwareImage(big) ?? "", /trop grand/);
  const ok = new Uint8Array(100);
  ok[0] = 0xe9;
  assert.equal(checkFirmwareImage(ok), null);
});

test("envoi : BEGIN, un CHUNK par morceau dans l'ordre, puis END", async () => {
  const image = new Uint8Array(2500);
  image[0] = 0xe9;
  for (let i = 1; i < image.length; i++) image[i] = (i * 7) & 0xff;
  const sent: Uint8Array[] = [];
  const progress: number[] = [];
  await runFirmwareUpdate(
    image,
    async (frame) => {
      sent.push(frame);
      return { ok: true };
    },
    (done) => progress.push(done),
  );
  // 1 BEGIN + 3 morceaux (1024, 1024, 452) + 1 END
  assert.equal(sent.length, 5);
  assert.ok(sameBytes(sent[0], updateBeginFrame(image.length, crc32(image))));
  assert.ok(sameBytes(sent[1], updateChunkFrame(0, toBase64(image.subarray(0, UPDATE_CHUNK_BYTES)))));
  assert.ok(sameBytes(sent[2], updateChunkFrame(1024, toBase64(image.subarray(1024, 2048)))));
  assert.ok(sameBytes(sent[3], updateChunkFrame(2048, toBase64(image.subarray(2048)))));
  assert.ok(sameBytes(sent[4], updateEndFrame()));
  assert.deepEqual(progress, [1024, 2048, 2500]);
});

test("refus de la carte : arrêt au premier refus, erreur renvoyée", async () => {
  const image = new Uint8Array(3000);
  image[0] = 0xe9;
  let calls = 0;
  await assert.rejects(
    runFirmwareUpdate(image, async () => {
      calls++;
      return calls === 2 ? { ok: false, error: "chunk out of order" } : { ok: true };
    }),
    /chunk out of order/,
  );
  assert.equal(calls, 2); // BEGIN puis le premier morceau refusé, rien après
});

test("image invalide : aucune commande envoyée", async () => {
  let calls = 0;
  await assert.rejects(
    runFirmwareUpdate(new Uint8Array([1, 2, 3]), async () => {
      calls++;
      return { ok: true };
    }),
    /pas une image ESP32/,
  );
  assert.equal(calls, 0);
});
