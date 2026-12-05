import { CATEGORY_ORDER, CATEGORY_COLOR_VAR, CATEGORY_LABEL_KEY, blocksByCategory, BLOCKS } from "../model/blocks";
import { configurableFields, type BlockDefaults } from "../model/blockDefaults";
import { useEffect, useState } from "react";
import { t } from "../i18n";
import { isIpv4 } from "../model/plugLibrary";
import { isValidServo, type ServoType } from "../model/servoLibrary";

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
  /* Un tableau : une ligne par type de bloc, une colonne par réglage configurable (2026-11-15). */
  const rows = BLOCKS.map((block) => ({ block, fields: configurableFields(block.typeName) })).filter((r) => r.fields.length > 0);
  const columns: { key: string; labelKey: string }[] = [];
  for (const { fields } of rows) {
    for (const f of fields) {
      if (!columns.some((c) => c.key === f.key)) columns.push({ key: f.key, labelKey: f.labelKey });
    }
  }
  return (
    <Modal title={t("settings.defaults_title")} onClose={onClose}>
      <p className="empty-hint">{t("settings.defaults_hint")}</p>
      <div className="settings-block-list">
        <table className="defaults-table">
          <thead>
            <tr>
              <th>{t("settings.defaults_block")}</th>
              {columns.map((c) => (
                <th key={c.key}>{t(c.labelKey)}</th>
              ))}
            </tr>
          </thead>
          <tbody>
            {rows.map(({ block, fields }) => (
              <tr key={block.typeName}>
                <th scope="row">{t(block.labelKey)}</th>
                {columns.map((c) => {
                  const field = fields.find((f) => f.key === c.key);
                  if (!field) return <td key={c.key} className="faint">—</td>;
                  const builtIn = block.defaultParams[field.key];
                  const current = defaults[block.typeName]?.[field.key] ?? String(builtIn ?? "");
                  const aria = `${t(block.labelKey)} : ${t(field.labelKey)}`;
                  return (
                    <td key={c.key}>
                      {field.kind === "number" ? (
                        <input
                          type="number"
                          className="num-input mono"
                          value={current}
                          aria-label={aria}
                          onChange={(e) => onChange(block.typeName, field.key, e.target.value)}
                        />
                      ) : (
                        <select value={current} aria-label={aria} onChange={(e) => onChange(block.typeName, field.key, e.target.value)}>
                          {(field.options ?? []).map((o) => (
                            <option key={o.value} value={o.value}>
                              {t(o.labelKey)}
                            </option>
                          ))}
                        </select>
                      )}
                    </td>
                  );
                })}
              </tr>
            ))}
          </tbody>
        </table>
      </div>
      <div className="modal-actions">
        <button className="tool-btn" onClick={onReset}>{t("settings.defaults_reset")}</button>
      </div>
    </Modal>
  );
}

interface ServoProps {
  servos: ServoType[];
  onUpsert: (servo: ServoType) => void;
  onRemove: (id: string) => void;
  onClose: () => void;
}

/** Fenêtre « Types de servo » (2026-11-18) : plage d'impulsion et angle de chaque
 * type, pour borner le rapport cyclique du bloc PWM (voir model/servoLibrary.ts). */
export function ServoPanel({ servos, onUpsert, onRemove, onClose }: ServoProps) {
  const [draft, setDraft] = useState<ServoType | null>(null);
  const valid = draft !== null && isValidServo(draft);
  return (
    <Modal title={t("servo.title")} onClose={onClose}>
      <p className="empty-hint">{t("servo.hint")}</p>
      <table className="defaults-table">
        <thead>
          <tr>
            <th>{t("servo.name")}</th>
            <th>{t("servo.pulse_min")}</th>
            <th>{t("servo.pulse_max")}</th>
            <th>{t("servo.angle")}</th>
            <th />
          </tr>
        </thead>
        <tbody>
          {servos.map((s) => (
            <tr key={s.id}>
              <th scope="row">{s.name}</th>
              <td className="mono">{s.pulseMinUs}</td>
              <td className="mono">{s.pulseMaxUs}</td>
              <td className="mono">{s.angleDeg}°</td>
              <td>
                <button className="tool-btn" onClick={() => setDraft({ ...s })}>{t("servo.edit")}</button>
                <button className="tool-btn" onClick={() => onRemove(s.id)}>{t("servo.delete")}</button>
              </td>
            </tr>
          ))}
        </tbody>
      </table>
      {draft === null ? (
        <div className="modal-actions">
          <button
            className="tool-btn"
            onClick={() => setDraft({ id: `servo-${Date.now()}`, name: "", pulseMinUs: 1000, pulseMaxUs: 2000, angleDeg: 180 })}
          >
            {t("servo.new")}
          </button>
        </div>
      ) : (
        <div className="flash-form">
          <label>
            {t("servo.name")}
            <input className="select-input" value={draft.name} onChange={(e) => setDraft({ ...draft, name: e.target.value })} />
          </label>
          <label>
            {t("servo.pulse_min")}
            <input className="num-input mono" type="number" value={draft.pulseMinUs} onChange={(e) => setDraft({ ...draft, pulseMinUs: Number(e.target.value) })} />
          </label>
          <label>
            {t("servo.pulse_max")}
            <input className="num-input mono" type="number" value={draft.pulseMaxUs} onChange={(e) => setDraft({ ...draft, pulseMaxUs: Number(e.target.value) })} />
          </label>
          <label>
            {t("servo.angle")}
            <input className="num-input mono" type="number" value={draft.angleDeg} onChange={(e) => setDraft({ ...draft, angleDeg: Number(e.target.value) })} />
          </label>
          {!valid && <p className="io-error">{t("servo.invalid")}</p>}
          <div className="modal-actions">
            <button className="tool-btn" disabled={!valid} onClick={() => { onUpsert(draft); setDraft(null); }}>{t("servo.save")}</button>
            <button className="tool-btn" onClick={() => setDraft(null)}>{t("servo.cancel")}</button>
          </div>
        </div>
      )}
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

interface EditorSettingsProps {
  ioRefresh: number;
  onIoRefreshChange: (ms: number) => void;
  ioPause: boolean;
  onIoPauseChange: (on: boolean) => void;
  showMiniMap: boolean;
  onMiniMapChange: (on: boolean) => void;
  theme: "system" | "light" | "dark";
  onThemeChange: (theme: "system" | "light" | "dark") => void;
  dockTab: "journal" | "chrono";
  onDockTabChange: (tab: "journal" | "chrono") => void;
  toolbarIcons: boolean;
  onToolbarIconsChange: (on: boolean) => void;
  showPlanBadges: boolean;
  onShowPlanBadgesChange: (on: boolean) => void;
  onClose: () => void;
}

/** Fenêtre « Éditeur » (2026-11-15) : thème et onglet affiché en bas. */
export function EditorSettingsPanel({ ioRefresh, onIoRefreshChange, ioPause, onIoPauseChange, showMiniMap, onMiniMapChange, theme, onThemeChange, dockTab, onDockTabChange, toolbarIcons, onToolbarIconsChange, showPlanBadges, onShowPlanBadgesChange, onClose }: EditorSettingsProps) {
  return (
    <Modal title={t("editor_settings.title")} onClose={onClose}>
      <label className="settings-block-row">
        <input type="checkbox" checked={showMiniMap} onChange={(e) => onMiniMapChange(e.target.checked)} />
        {t("display.minimap")}
      </label>
      <label>
        {t("editor_settings.io_refresh")}
        <select className="select-input" value={ioRefresh} onChange={(e) => onIoRefreshChange(Number(e.target.value))}>
          <option value={0}>{t("editor_settings.io_refresh.off")}</option>
          <option value={1000}>{t("editor_settings.io_refresh.1s")}</option>
          <option value={2000}>{t("editor_settings.io_refresh.2s")}</option>
        </select>
      </label>
      <label className="settings-block-row">
        <input type="checkbox" checked={ioPause} onChange={(e) => onIoPauseChange(e.target.checked)} />
        {t("editor_settings.io_pause")}
      </label>
      <label>
        {t("display.theme")}
        <select className="select-input" value={theme} onChange={(e) => onThemeChange(e.target.value as "system" | "light" | "dark")}>
          <option value="system">{t("display.theme.system")}</option>
          <option value="light">{t("display.theme.light")}</option>
          <option value="dark">{t("display.theme.dark")}</option>
        </select>
      </label>
      <label>
        {t("display.dock_tab")}
        <select className="select-input" value={dockTab} onChange={(e) => onDockTabChange(e.target.value as "journal" | "chrono")}>
          <option value="journal">{t("display.dock_tab.journal")}</option>
          <option value="chrono">{t("display.dock_tab.chrono")}</option>
        </select>
      </label>
      <label>
        {t("display.toolbar")}
        <select className="select-input" value={toolbarIcons ? "icons" : "labels"} onChange={(e) => onToolbarIconsChange(e.target.value === "icons")}>
          <option value="icons">{t("display.toolbar.icons")}</option>
          <option value="labels">{t("display.toolbar.labels")}</option>
        </select>
      </label>
      <label className="settings-block-row">
        <input type="checkbox" checked={showPlanBadges} onChange={(e) => onShowPlanBadgesChange(e.target.checked)} />
        {t("editor_settings.plan_badges")}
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
