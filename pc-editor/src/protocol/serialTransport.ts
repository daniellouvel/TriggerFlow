import { decodeFrame } from "./framing";

/**
 * Real Web Serial transport for the protocol (docs/04-protocole-communication.md).
 * Not a simulation of a device -- decided 2026-09-17 not to build one.
 * This is the actual byte-level connection an eventual real ESP32-S3 would
 * answer on; without a board plugged in there is nothing on the other end
 * to reply, but the connection/framing code itself is real and worth
 * having ready.
 *
 * One request in flight assumes one response back before the next
 * request -- true for every command in docs/04 §4.4 (all synchronous
 * request/response), so a simple FIFO queue of pending promises is
 * enough; there is no need for request IDs yet. That assumption is
 * actively enforced, not just hoped for -- sendFrame() serializes every
 * call through `writeChain` (2026-09-21) so two callers polling at once
 * (App.tsx's GET_STATUS/GET_LOG, IoMonitorPanel's GET_INPUTS/SET_OUTPUT)
 * can never have more than one request genuinely in flight; see
 * sendFrame's own doc comment for the desync bug that motivated this.
 */

type PendingReply = {
  resolve: (data: { ok: boolean; [key: string]: unknown }) => void;
  reject: (err: Error) => void;
};

export function isWebSerialSupported(): boolean {
  return typeof navigator !== "undefined" && "serial" in navigator && navigator.serial !== undefined;
}

export class SerialTransport {
  private port: SerialPort | null = null;
  private writer: WritableStreamDefaultWriter<Uint8Array> | null = null;
  private reader: ReadableStreamDefaultReader<Uint8Array> | null = null;
  private buffer = new Uint8Array(0);
  private pending: PendingReply[] = [];
  private readLoopPromise: Promise<void> | null = null;
  /** Serializes sendFrame() calls (2026-09-21 fix -- see its doc comment):
   * each call chains onto this instead of writing immediately. */
  private writeChain: Promise<unknown> = Promise.resolve();

  get connected(): boolean {
    return this.port !== null;
  }

  /** `granted` (2026-11-12) : ouvre un port déjà autorisé, sans geste de l'utilisateur
   * (reconnexion au démarrage). Renvoie false s'il n'y en a pas. Sinon demande le port. */
  async connect(options: { granted?: boolean } = {}): Promise<boolean> {
    if (!isWebSerialSupported()) {
      throw new Error("Web Serial n'est pas supporté par ce navigateur.");
    }
    let port: SerialPort;
    if (options.granted) {
      const ports = await (navigator.serial as unknown as { getPorts: () => Promise<SerialPort[]> }).getPorts();
      const esp = ports.find((p) => (p as unknown as { getInfo?: () => { usbVendorId?: number } }).getInfo?.().usbVendorId === 0x303a);
      const chosen = esp ?? ports[0];
      if (!chosen) return false;
      port = chosen;
    } else {
      port = await navigator.serial!.requestPort();
    }
    await port.open({ baudRate: 115200 });
    this.port = port;
    this.writer = port.writable!.getWriter();
    this.reader = port.readable!.getReader();
    this.buffer = new Uint8Array(0);
    this.readLoopPromise = this.readLoop();
    return true;
  }

  async disconnect(): Promise<void> {
    try {
      await this.reader?.cancel();
    } catch {
      /* already closed */
    }
    try {
      await this.readLoopPromise;
    } catch {
      /* read loop exits via the cancel above */
    }
    try {
      this.writer?.releaseLock();
    } catch {
      /* already released */
    }
    try {
      await this.port?.close();
    } catch {
      /* already closed */
    }
    this.port = null;
    this.writer = null;
    this.reader = null;
    for (const p of this.pending) {
      p.reject(new Error("Déconnecté."));
    }
    this.pending = [];
  }

  /** Sends one already-framed command and resolves with the decoded JSON
   * response payload once the matching reply frame arrives. Rejects after
   * `timeoutMs` if nothing does -- without this, a device that never
   * replies (no firmware on the other end, a wrong/silent port) hangs
   * this call forever, with no way for the caller to recover short of
   * reloading the page.
   *
   * Serialized via `writeChain` (2026-09-21): `pending` is matched
   * strictly FIFO with no request ID on the wire (see the class doc
   * comment's "one request in flight" assumption), which App.tsx's own
   * polling broke -- GET_STATUS (poll()) and GET_LOG (pollLog()) both
   * fire every second, uncoordinated, and IoMonitorPanel/PropertiesPanel
   * can add a third caller (GET_INPUTS/SET_OUTPUT) on top. With two+
   * requests genuinely in flight, one single dropped/garbled/late reply
   * (the timeout path below removes its entry via splice, not shift)
   * permanently shifts every later reply onto the wrong promise -- e.g.
   * GET_STATUS's poll() would keep resolving with GET_LOG's `{events:
   * [...]}` shape forever after, silently failing its `typeof reply.state
   * === "string"` check every tick, which reads exactly like "the engine
   * never reaches IDLE" from the UI even once the real device already
   * has. Chaining every call onto the previous one's settlement (not just
   * its write) restores the "one in flight" invariant the FIFO actually
   * needs, regardless of how many independent pollers call this. */
  sendFrame(frame: Uint8Array, timeoutMs = 3000): Promise<{ ok: boolean; [key: string]: unknown }> {
    if (!this.writer) {
      return Promise.reject(new Error("Non connecté."));
    }
    const attempt = this.writeChain.then(
      () => this.sendFrameNow(frame, timeoutMs),
      () => this.sendFrameNow(frame, timeoutMs),
    );
    this.writeChain = attempt.catch(() => undefined);
    return attempt;
  }

  private sendFrameNow(frame: Uint8Array, timeoutMs: number): Promise<{ ok: boolean; [key: string]: unknown }> {
    if (!this.writer) {
      return Promise.reject(new Error("Non connecté."));
    }
    return new Promise((resolve, reject) => {
      let settled = false;
      const entry: PendingReply = {
        resolve: (data) => {
          if (settled) return;
          settled = true;
          clearTimeout(timer);
          resolve(data);
        },
        reject: (err) => {
          if (settled) return;
          settled = true;
          clearTimeout(timer);
          reject(err);
        },
      };
      const timer = setTimeout(() => {
        const idx = this.pending.indexOf(entry);
        if (idx >= 0) this.pending.splice(idx, 1);
        entry.reject(new Error("Le contrôleur n'a pas répondu (délai dépassé)."));
      }, timeoutMs);

      this.pending.push(entry);
      this.writer!.write(frame).catch((err) => {
        const idx = this.pending.indexOf(entry);
        if (idx >= 0) this.pending.splice(idx, 1);
        entry.reject(err instanceof Error ? err : new Error(String(err)));
      });
    });
  }

  private async readLoop(): Promise<void> {
    if (!this.reader) return;
    try {
      for (;;) {
        const { value, done } = await this.reader.read();
        if (done) break;
        if (value) {
          this.appendToBuffer(value);
          this.drainFrames();
        }
      }
    } catch {
      /* port closed/disconnected mid-read -- nothing more to do */
    }
  }

  private appendToBuffer(chunk: Uint8Array): void {
    const merged = new Uint8Array(this.buffer.length + chunk.length);
    merged.set(this.buffer, 0);
    merged.set(chunk, this.buffer.length);
    this.buffer = merged;
  }

  private drainFrames(): void {
    for (;;) {
      const result = decodeFrame(this.buffer);
      if (result.ok) {
        this.buffer = this.buffer.slice(result.consumed);
        this.handleFrame(result.payload);
        continue;
      }
      if (result.reason === "incomplete") {
        return; // wait for more bytes
      }
      // bad_stx/bad_etx/bad_crc: resync by dropping one byte, matching
      // docs/04-protocole-communication.md §4.3's recovery strategy.
      this.buffer = this.buffer.slice(1);
    }
  }

  private handleFrame(payload: Uint8Array): void {
    const pending = this.pending.shift();
    if (!pending) return;
    try {
      const text = new TextDecoder().decode(payload);
      pending.resolve(JSON.parse(text));
    } catch (err) {
      pending.reject(err instanceof Error ? err : new Error(String(err)));
    }
  }
}
