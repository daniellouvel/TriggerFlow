import { BLOCK_BY_TYPE } from "../model/blocks";
import { channelLabel, channelOptionsFor } from "../model/channelPools";
import { BLOCK_COLORS } from "../model/blockColors";
import { t } from "../i18n";
import type { BlockNode } from "../model/graphAdapter";
import type { ProgramNodeUi } from "../model/program";
import type { PlugEntry } from "../model/plugLibrary";
import { clampDutyToServo, servoDutyBounds, type ServoType } from "../model/servoLibrary";

interface Props {
  node: BlockNode | null;
  onChange: (nodeId: string, key: string, value: string | number) => void;
  onUiChange: (nodeId: string, patch: ProgramNodeUi) => void;
  /** Prises connectées de l'éditeur, pour le champ « prise » (2026-11-13). */
  plugs: PlugEntry[];
  /** Types de servo de la configuration, pour le champ « servo » du bloc PWM (2026-11-18). */
  servos: ServoType[];
}

/** Panneau de propriétés -- champs générés depuis le schéma du bloc
 * sélectionné (docs/06-moteur-de-blocs.md §6.4), jamais codés en dur par
 * type de nœud. */
export function PropertiesPanel({ node, onChange, onUiChange, plugs, servos }: Props) {
  if (!node) {
    return (
      <div className="panel">
        <h2>{t("panel.properties.title")}</h2>
        <p className="empty-hint">{t("panel.properties.empty")}</p>
      </div>
    );
  }

  const descriptor = BLOCK_BY_TYPE[node.data.blockType];
  const params = node.data.params;
  const servoOf = (id: unknown): ServoType | undefined => servos.find((s) => s.id === String(id ?? ""));

  if (!descriptor) {
    return (
      <div className="panel">
        <h2>
          {t("panel.properties.title")}
          <span className="mono faint">
            {t("panel.properties.node_id")} #{node.id}
          </span>
        </h2>
        <p className="io-error">{t("graph.unknown_block_type_detail", { type: node.data.blockType })}</p>
      </div>
    );
  }

  return (
    <div className="panel">
      <h2>
        {t("panel.properties.title")}
        <span className="mono faint">
          {t("panel.properties.node_id")} #{node.id}
        </span>
      </h2>
      <div className="prop-node-tag">{t(descriptor.labelKey)}</div>

      <div className="field">
        <label>{t("field.ui.label")}</label>
        <input
          className="select-input"
          type="text"
          maxLength={40}
          placeholder={t(descriptor.labelKey)}
          value={node.data.ui?.label ?? ""}
          onChange={(e) => onUiChange(node.id, { label: e.target.value })}
        />
        <div className="faint">{t("field.ui.label_hint")}</div>
      </div>
      <div className="field">
        <label>{t("field.ui.color")}</label>
        <div className="color-swatches">
          <button
            type="button"
            className={`color-swatch none ${!node.data.ui?.color ? "checked" : ""}`}
            title={t("field.ui.color.none")}
            onClick={() => onUiChange(node.id, { color: undefined })}
          >
            ∅
          </button>
          {BLOCK_COLORS.map((c) => (
            <button
              key={c.key}
              type="button"
              className={`color-swatch ${node.data.ui?.color === c.key ? "checked" : ""}`}
              style={{ background: c.hex }}
              title={t(`color.${c.key}`)}
              aria-label={t(`color.${c.key}`)}
              onClick={() => onUiChange(node.id, { color: c.key })}
            />
          ))}
        </div>
      </div>

      {descriptor.fields.length === 0 && <p className="empty-hint">—</p>}

      {descriptor.fields.map((field) => {
        if (field.showIf && !field.showIf(params)) return null;
        const value = params[field.key];
        if (field.kind === "duration") {
          return (
            <div className="field" key={field.key}>
              <label>{t(field.labelKey)}</label>
              <div className="field-row">
                <input
                  className="num-input mono"
                  type="number"
                  step="any"
                  value={String(value ?? "")}
                  onChange={(e) => onChange(node.id, field.key, Number(e.target.value))}
                />
                <div className="unit-group">
                  {(["us", "ms", "s"] as const).map((u) => (
                    <div
                      key={u}
                      className={`unit-opt ${params.unit === u ? "active" : ""}`}
                      onClick={() => onChange(node.id, "unit", u)}
                    >
                      {u}
                    </div>
                  ))}
                </div>
              </div>
            </div>
          );
        }
        if (field.kind === "select") {
          return (
            <div className="field" key={field.key}>
              <label>{t(field.labelKey)}</label>
              <select
                className="select-input"
                value={String(value ?? "")}
                onChange={(e) => onChange(node.id, field.key, e.target.value)}
              >
                {field.options?.map((opt) => (
                  <option key={opt.value} value={opt.value}>
                    {t(opt.labelKey)}
                  </option>
                ))}
              </select>
            </div>
          );
        }
        if (field.kind === "servo") {
          /* Type de servo (2026-11-18) : la liste vient de la configuration, pas du bloc. */
          const current = String(value ?? "");
          const servo = servos.find((s) => s.id === current);
          return (
            <div className="field" key={field.key}>
              <label>{t(field.labelKey)}</label>
              <select
                className="select-input"
                value={current}
                onChange={(e) => {
                  onChange(node.id, field.key, e.target.value);
                  /* Choisir un type ramène tout de suite le rapport cyclique dans sa plage. */
                  const chosen = servos.find((s) => s.id === e.target.value);
                  const duty = Number(params.duty);
                  if (chosen && Number.isFinite(duty)) {
                    const clamped = clampDutyToServo(chosen, duty);
                    if (clamped !== duty) onChange(node.id, "duty", clamped);
                  }
                }}
              >
                <option value="">{t("field.servo.none")}</option>
                {servos.map((s) => (
                  <option key={s.id} value={s.id}>
                    {s.name}
                  </option>
                ))}
              </select>
              {servo && (
                <div className="faint">
                  {t("field.servo.range", { min: servoDutyBounds(servo).min, max: servoDutyBounds(servo).max, angle: servo.angleDeg })}
                </div>
              )}
            </div>
          );
        }
        if (field.kind === "plug") {
          const current = String(value ?? "");
          return (
            <div className="field" key={field.key}>
              <label>{t(field.labelKey)}</label>
              <select className="select-input" value={current} onChange={(e) => onChange(node.id, field.key, e.target.value)}>
                {/* Option vide explicite : sans elle, une prise non choisie s'affiche
                 * comme la première de la liste, et la choisir ne déclenche rien. */}
                <option value="">{plugs.length === 0 ? t("field.plug_none") : t("field.plug_choose")}</option>
                {current !== "" && !plugs.some((p) => p.name === current) && <option value={current}>{current}</option>}
                {plugs.map((p) => (
                  <option key={p.id} value={p.name}>
                    {p.name}
                  </option>
                ))}
              </select>
              {plugs.length === 0 && <div className="faint">{t("field.plug_empty_hint")}</div>}
            </div>
          );
        }
        if (field.kind === "radio") {
          return (
            <div className="field" key={field.key}>
              <label>{t(field.labelKey)}</label>
              <div className="radio-row">
                {field.options?.map((opt) => (
                  <label key={opt.value} className={`radio-opt ${value === opt.value ? "checked" : ""}`}>
                    <input
                      type="radio"
                      checked={value === opt.value}
                      onChange={() => onChange(node.id, field.key, opt.value)}
                    />
                    {t(opt.labelKey)}
                  </label>
                ))}
              </div>
            </div>
          );
        }
        if (field.kind === "channel") {
          const options = channelOptionsFor(node.data.blockType, params);
          if (options) {
            return (
              <div className="field" key={field.key}>
                <label>{t(field.labelKey)}</label>
                <select
                  className="select-input mono"
                  value={String(value ?? "")}
                  onChange={(e) => onChange(node.id, field.key, e.target.value)}
                >
                  {!options.includes(String(value ?? "")) && (
                    <option value={String(value ?? "")}>{String(value ?? "")}</option>
                  )}
                  {options.map((opt) => (
                    <option key={opt} value={opt}>
                      {channelLabel(opt)}
                    </option>
                  ))}
                </select>
              </div>
            );
          }
          return (
            <div className="field" key={field.key}>
              <label>{t(field.labelKey)}</label>
              <input
                className="select-input mono"
                type="text"
                value={String(value ?? "")}
                onChange={(e) => onChange(node.id, field.key, e.target.value)}
              />
            </div>
          );
        }
        if (field.kind === "number") {
          return (
            <div className="field" key={field.key}>
              <label>{t(field.labelKey)}</label>
              <input
                className="num-input mono"
                type="number"
                step="any"
                value={String(value ?? "")}
                onChange={(e) => onChange(node.id, field.key, Number(e.target.value))}
                onBlur={() => {
                  /* Servo (2026-11-18) : le rapport cyclique est ramené à la plage du type à la sortie du champ,
                   * pas pendant la frappe (un « 12 » tapé ne doit pas devenir « 3 » au premier chiffre). */
                  const servo = node.data.blockType === "PWM" && field.key === "duty" ? servoOf(params.servo) : undefined;
                  const current = Number(value);
                  if (servo && Number.isFinite(current)) {
                    const clamped = clampDutyToServo(servo, current);
                    if (clamped !== current) onChange(node.id, field.key, clamped);
                  }
                }}
              />
            </div>
          );
        }
        return (
          <div className="field" key={field.key}>
            <label>{t(field.labelKey)}</label>
            <input
              className="select-input"
              type="text"
              value={String(value ?? "")}
              onChange={(e) => onChange(node.id, field.key, e.target.value)}
            />
          </div>
        );
      })}
    </div>
  );
}
