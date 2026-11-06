/**
 * Boîtes de dialogue de l'application (2026-11-06). Remplacent alert() et
 * confirm() du navigateur, qui affichent l'adresse de la page (« tauri.localhost
 * indique… ») dans la fenêtre Tauri. Le rendu est fait par AppDialogHost.
 */

export interface DialogRequest {
  message: string;
  /** Vrai : OK / Annuler, le résultat est vrai si OK. Faux : OK seul. */
  withCancel: boolean;
  resolve: (ok: boolean) => void;
}

let queue: DialogRequest[] = [];
const listeners = new Set<() => void>();

function notify(): void {
  listeners.forEach((l) => l());
}

/** Affiche un message et attend qu'il soit fermé. */
export function showMessage(message: string): Promise<void> {
  return new Promise((resolve) => {
    queue = [...queue, { message, withCancel: false, resolve: () => resolve() }];
    notify();
  });
}

/** Demande une confirmation : vrai si OK, faux si Annuler. */
export function askConfirm(message: string): Promise<boolean> {
  return new Promise((resolve) => {
    queue = [...queue, { message, withCancel: true, resolve }];
    notify();
  });
}

/** Dialogue actuellement affiché (le premier de la file), ou null. */
export function currentDialog(): DialogRequest | null {
  return queue[0] ?? null;
}

/** Ferme le dialogue affiché avec le résultat donné. */
export function closeDialog(ok: boolean): void {
  const [first, ...rest] = queue;
  if (!first) return;
  queue = rest;
  first.resolve(ok);
  notify();
}

export function subscribeDialogs(listener: () => void): () => void {
  listeners.add(listener);
  return () => listeners.delete(listener);
}
