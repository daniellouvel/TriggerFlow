/**
 * Mise à jour du firmware par USB (2026-11-06, docs/04 §4.8) : logique pure,
 * sans port série. Le transport est passé en paramètre, ce qui permet de la
 * tester sans carte (tests/firmwareUpdate.test.ts).
 */
import { updateBeginFrame, updateChunkFrame, updateEndFrame } from "./commands.ts";

/** Taille d'un morceau brut (≤ TF_UPDATE_CHUNK_MAX côté firmware). */
export const UPDATE_CHUNK_BYTES = 1024;
/** Taille maximale d'une image : une partition OTA (partitions.csv, 0x1E0000). */
export const UPDATE_SLOT_MAX = 0x1e0000;
/** Premier octet d'une image ESP32 valide (magic de l'en-tête). */
const ESP_IMAGE_MAGIC = 0xe9;

/** CRC-32 IEEE (zlib, polynôme 0xEDB88320), identique à tf_crc32 côté firmware. */
export function crc32(data: Uint8Array): number {
  let crc = 0xffffffff;
  for (let i = 0; i < data.length; i++) {
    crc ^= data[i];
    for (let k = 0; k < 8; k++) {
      crc = crc & 1 ? (crc >>> 1) ^ 0xedb88320 : crc >>> 1;
    }
  }
  return (crc ^ 0xffffffff) >>> 0;
}

/** Base64 standard (avec remplissage), pour le champ `data` de UPDATE_CHUNK. */
export function toBase64(data: Uint8Array): string {
  let binary = "";
  for (let i = 0; i < data.length; i++) binary += String.fromCharCode(data[i]);
  return btoa(binary);
}

export type CommandCall = (frame: Uint8Array) => Promise<{ ok: boolean; [key: string]: unknown }>;

/** Vérifie une image avant envoi : taille et en-tête ESP32. */
export function checkFirmwareImage(image: Uint8Array): string | null {
  if (image.length === 0) return "fichier vide";
  if (image.length > UPDATE_SLOT_MAX) return "fichier trop grand pour la partition OTA";
  if (image[0] !== ESP_IMAGE_MAGIC) return "ce fichier n'est pas une image ESP32";
  return null;
}

/**
 * Envoie l'image : UPDATE_BEGIN, puis un UPDATE_CHUNK par morceau, puis
 * UPDATE_END. Lève une erreur au premier refus de la carte. Après UPDATE_END
 * réussi, la carte redémarre : la liaison USB tombe ensuite.
 */
export async function runFirmwareUpdate(
  image: Uint8Array,
  call: CommandCall,
  onProgress?: (done: number, total: number) => void,
): Promise<void> {
  const problem = checkFirmwareImage(image);
  if (problem) throw new Error(problem);

  const begin = await call(updateBeginFrame(image.length, crc32(image)));
  if (!begin.ok) throw new Error(String(begin.error ?? "UPDATE_BEGIN refusé"));

  for (let off = 0; off < image.length; off += UPDATE_CHUNK_BYTES) {
    const chunk = image.subarray(off, Math.min(off + UPDATE_CHUNK_BYTES, image.length));
    const reply = await call(updateChunkFrame(off, toBase64(chunk)));
    if (!reply.ok) throw new Error(String(reply.error ?? `morceau à ${off} refusé`));
    onProgress?.(off + chunk.length, image.length);
  }

  const end = await call(updateEndFrame());
  if (!end.ok) throw new Error(String(end.error ?? "UPDATE_END refusé"));
}
