// Réponses en retard (2026-12-30) : la réponse d'une commande abandonnée ne
// doit jamais être donnée à la commande suivante. Port série simulé. `npm test`.
import { test } from "node:test";
import assert from "node:assert/strict";
import { SerialTransport } from "../src/protocol/serialTransport.ts";
import { decodeFrame, encodeFrame, FrameType } from "../src/protocol/framing.ts";
import { getInfoFrame, getLogFrame, getStatusFrame, startFrame } from "../src/protocol/commands.ts";

const INFO = { ok: true, protocol_version: 1, firmware_version: "0.3.14" };
const wait = (ms: number) => new Promise((resolve) => setTimeout(resolve, ms));

/** Carte simulée : note les commandes reçues, répond quand le test le demande. */
async function board() {
  const received: string[] = [];
  let push!: (chunk: Uint8Array) => void;
  const port = {
    open: async () => {},
    close: async () => {},
    writable: new WritableStream<Uint8Array>({
      write(frame) {
        const r = decodeFrame(frame);
        assert.ok(r.ok);
        received.push(JSON.parse(new TextDecoder().decode(r.payload)).cmd);
      },
    }),
    readable: new ReadableStream<Uint8Array>({ start: (c) => { push = (chunk) => c.enqueue(chunk); } }),
  };
  Object.defineProperty(globalThis, "navigator", { configurable: true, value: { serial: { getPorts: async () => [port] } } });
  const transport = new SerialTransport();
  assert.equal(await transport.connect({ granted: true }), true);
  const reply = (data: unknown) => push(encodeFrame(FrameType.JSON, new TextEncoder().encode(JSON.stringify(data))));
  return { transport, received, reply };
}

test("réponse en retard : jetée, la commande suivante reçoit la sienne", async () => {
  const { transport, received, reply } = await board();
  await assert.rejects(transport.sendFrame(getLogFrame(), 20));
  const status = transport.sendFrame(getStatusFrame(), 1000);
  await wait(5);
  reply({ ok: true, events: [] }); // celle de GET_LOG
  reply(INFO);
  await wait(5);
  reply({ ok: true, state: "IDLE" });
  assert.equal((await status).state, "IDLE");
  assert.deepEqual(received, ["GET_LOG", "GET_INFO", "GET_STATUS"]);

  // Recalé : la commande suivante part directement.
  const start = transport.sendFrame(startFrame(), 1000);
  await wait(5);
  reply({ ok: true });
  assert.equal((await start).ok, true);
  assert.equal(received.length, 4);
  await transport.disconnect();
});

test("réponse perdue pour de bon : la suivante passe quand même", async () => {
  const { transport, reply } = await board();
  await assert.rejects(transport.sendFrame(getLogFrame(), 20));
  const status = transport.sendFrame(getStatusFrame(), 1000);
  await wait(5);
  reply(INFO);
  await wait(5);
  reply({ ok: true, state: "RUNNING" });
  assert.equal((await status).state, "RUNNING");
  await transport.disconnect();
});

test("carte muette longtemps : les réponses au recalage en trop sont jetées aussi", async () => {
  const { transport, reply } = await board();
  await assert.rejects(transport.sendFrame(getLogFrame(), 20));
  await assert.rejects(transport.sendFrame(getStatusFrame(), 20)); // recalage sans réponse
  const status = transport.sendFrame(getStatusFrame(), 1000); // second recalage
  await wait(5);
  reply({ ok: true, events: [] });
  reply(INFO);
  await wait(5);
  reply(INFO); // réponse au second recalage, pendant GET_STATUS
  reply({ ok: true, state: "PAUSED" });
  assert.equal((await status).state, "PAUSED");
  await transport.disconnect();
});

test("GET_INFO demandé par l'application : réponse reçue normalement", async () => {
  const { transport, reply } = await board();
  const info = transport.sendFrame(getInfoFrame(), 1000);
  await wait(5);
  reply(INFO);
  assert.equal((await info).protocol_version, 1);
  await transport.disconnect();
});
