import { CATEGORY_ORDER, CATEGORY_COLOR_VAR, CATEGORY_LABEL_KEY, blocksByCategory, BLOCKS } from "../model/blocks";
import { configurableFields, type BlockDefaults } from "../model/blockDefaults";
import { useEffect, useState } from "react";
import { t } from "../i18n";
import { isIpv4 } from "../model/plugLibrary";

/* Chaque réglage a sa propre fenêtre (2026-11-12) : elles partagent cette
 * mise en page modale, mais s'ouvrent et se ferment indépendamment. */
function Modal({ title, onClose, children }: { title: string; onClose: () => void; children: React.ReactNode }) {
  return (
    <div className="modal-overlay" onClick={onClose}>
      <div className="modal-panel" onClick={(e) => e.stopPropagation()}>
        <div className="modal-head">
          <h2>{title}</h2>
          <button className="tool-btn" onClick={onClose}>✕</button>
        </div>
        {children}
      </div>
    </div>
  );
}

interface VisibilityProps {
  hidden: Set<string>;
  onToggle: (typeName: string) => void;
  onShowAll: () => void;
  onClose: () => void;
}

/** Fenêtre « Blocs affichés » : choix des blocs visibles dans la palette
 * (préférence locale, voir model/blockVisibility.ts). */
export function BlockVisibilityPanel({ hidden, onToggle, onShowAll, onClose }: VisibilityProps) {
  return (
    <Modal title={t("settings.visibility_title")} onClose={onClose}>
      <p className="empty-hint">{t("settings.blocks_hint")}</p>
      <div className="settings-block-list">
        {CATEGORY_ORDER.map((cat) => (
          <div className="settings-cat" key={cat}>
            <div className="cat-head" style={{ color: `var(${CATEGORY_COLOR_VAR[cat]})` }}>
              <span className="cat-swatch" style={{ background: `var(${CATEGORY_COLOR_VAR[cat]})` }} />
              {t(CATEGORY_LABEL_KEY[cat])}
            </div>
            {blocksByCategory(cat).map((b) => (
              <label className="settings-block-row" key={b.typeName}>
                <input type="checkbox" checked={!hidden.has(b.typeName)} onChange={() => onToggle(b.typeName)} />
                {t(b.labelKey)}
              </label>
            ))}
          </div>
        ))}
      </div>
      <div className="modal-actions">
        <button className="tool-btn" onClick={onShowAll}>{t("settings.show_all")}</button>
      </div>
    </Modal>
  );
}

interface DefaultsProps {
  defaults: BlockDefaults;
  onChange: (blockType: string, key: string, value: string) => void;
  onReset: () => void;
  onClose: () => void;
}

/** Fenêtre « Valeurs par défaut des blocs » : réglages fixés pour chaque nouveau
 * bloc (voir model/blockDefaults.ts). */
export function BlockDefaultsPanel({ defaults, onChange, onReset, onClose }: DefaultsProps) {
  /* Lignes « bloc / réglage » pour chaque champ configurable, dans l'ordre du catalogue. */
  const rows = BLOCKS.flatMap((block) => configurableFields(block.typeName).map((field) => ({ block, field })));
  return (
    <Modal title={t("settings.defaults_title")} onClose={onClose}>
      <p className="empty-hint">{t("settings.defaults_hint")}</p>
      <div className="settings-block-list">
        {rows.map(({ block, field }) => {
          const builtIn = block.defaultParams[field.key];
          const current = defaults[block.typeName]?.[field.key] ?? String(builtIn ?? "");
          return (
            <div className="settings-default-row" key={`${block.typeName}.${field.key}`}>
              <span>
                {t(block.labelKey)} : {t(field.labelKey)}
              </span>
              <select
                value={current}
                onChange={(e) => onChange(block.typeName, field.key, e.target.value)}
                aria-label={`${t(block.labelKey)} : ${t(field.labelKey)}`}
              >
                {(field.options ?? []).map((o) => (
                  <option key={o.value} value={o.value}>
                    {t(o.labelKey)}
                  </option>
                ))}
              </select>
            </div>
          );
        })}
      </div>
      <div className="modal-actions">
        <button className="tool-btn" onClick={onReset}>{t("settings.defaults_reset")}</button>
      </div>
    </Modal>
  );
}

interface DisplayProps {
  showMiniMap: boolean;
  onMiniMapChange: (on: boolean) => void;
  onClose: () => void;
}

/** Fenêtre « Affichage » (2026-11-12) : options d'affichage du canevas. */
export function DisplayPanel({ showMiniMap, onMiniMapChange, onClose }: DisplayProps) {
  return (
    <Modal title={t("display.title")} onClose={onClose}>
      <label className="settings-block-row">
        <input type="checkbox" checked={showMiniMap} onChange={(e) => onMiniMapChange(e.target.checked)} />
        {t("display.minimap")}
      </label>
    </Modal>
  );
}

/** État du réseau de la carte, tel que GET_WIFI le renvoie (2026-11-13). */
export interface WifiState {
  stored: boolean;
  ssid: string;
  ip: string;
  active: boolean;
  clients: number;
  plugAcks: number;
  plugFailures: number;
}

interface WifiProps {
  connected: boolean;
  onLoad: () => Promise<WifiState | null>;
  onSave: (ssid: string, password: string, ip: string, mask: string) => Promise<string | null>;
  onClose: () => void;
}

/** Fenêtre « Wi-Fi de la carte » (2026-11-13) : le réseau que la carte crée pour
 * les prises connectées, et l'adresse de la carte sur ce réseau. Le nom et
 * l'adresse actuels sont relus sur la carte à l'ouverture. */
export function WifiPanel({ connected, onLoad, onSave, onClose }: WifiProps) {
  const [ssid, setSsid] = useState("");
  const [password, setPassword] = useState("");
  const [ip, setIp] = useState("192.168.4.1");
  const [mask, setMask] = useState("255.255.255.0");
  const [message, setMessage] = useState<string | null>(null);
  const addressesValid = isIpv4(ip) && isIpv4(mask);
  /* État en direct de la carte (réseau, appareils, accusés des prises). */
  const [state, setState] = useState<WifiState | null>(null);
  /* Actualiser ne touche qu'à l'état affiché, jamais aux champs que l'utilisateur saisit. */
  const refresh = async () => {
    const current = await onLoad();
    if (current) setState(current);
  };
  useEffect(() => {
    if (!connected) return;
    let cancelled = false;
    void onLoad().then((current) => {
      if (cancelled || !current) return;
      setState(current);
      if (current.stored) {
        setSsid(current.ssid);
        setIp(current.ip);
      }
    });
    return () => {
      cancelled = true;
    };
  }, [connected, onLoad]);
  return (
    <Modal title={t("wifi.title")} onClose={onClose}>
      <p className="empty-hint">{t("wifi.hint")}</p>
      <div className="flash-form">
        <label>
          {t("wifi.ssid")}
          <input className="select-input" value={ssid} onChange={(e) => setSsid(e.target.value)} />
        </label>
        <label>
          {t("wifi.password")}
          <input className="select-input" type="password" value={password} onChange={(e) => setPassword(e.target.value)} />
        </label>
        <label>
          {t("wifi.ip")}
          <input className="select-input mono" value={ip} onChange={(e) => setIp(e.target.value.trim())} aria-invalid={!isIpv4(ip)} />
        </label>
        <label>
          {t("wifi.mask")}
          <input className="select-input mono" value={mask} onChange={(e) => setMask(e.target.value.trim())} aria-invalid={!isIpv4(mask)} />
        </label>
      </div>
      <p className="empty-hint">{t("wifi.addresses_hint")}</p>
      {!addressesValid && <p className="io-error">{t("wifi.addresses_invalid")}</p>}
      <div className="wifi-status">
        <h3>{t("wifi.status_title")}</h3>
        {state === null ? (
          <p className="empty-hint">{t("wifi.status_unknown")}</p>
        ) : (
          <ul>
            <li>{t("wifi.status_active")} : {state.active ? t("wifi.status_yes") : t("wifi.status_no")}</li>
            <li>{t("wifi.status_clients")} : {state.clients}</li>
            <li>{t("wifi.status_plug_acks")} : {state.plugAcks} · {t("wifi.status_plug_failures")} : {state.plugFailures}</li>
          </ul>
        )}
        <button className="tool-btn" disabled={!connected} onClick={() => void refresh()}>{t("wifi.status_refresh")}</button>
      </div>
      {!connected && <p className="empty-hint">{t("wifi.not_connected")}</p>}
      {message && <p className="empty-hint">{message}</p>}
      <div className="modal-actions">
        <button
          className="tool-btn"
          disabled={!connected || ssid === "" || !addressesValid}
          onClick={async () => {
            const error = await onSave(ssid, password, ip, mask);
            setMessage(error ?? t("wifi.saved"));
          }}
        >
          {t("wifi.save")}
        </button>
        <button className="tool-btn" onClick={onClose}>{t("common.ok")}</button>
      </div>
    </Modal>
  );
}
