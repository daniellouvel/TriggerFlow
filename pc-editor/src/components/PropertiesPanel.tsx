import { BLOCK_BY_TYPE } from "../model/blocks";
import { t } from "../i18n";
import type { BlockNode } from "../model/graphAdapter";

interface Props {
  node: BlockNode | null;
  onChange: (nodeId: string, key: string, value: string | number) => void;
}

/** Panneau de propriétés -- champs générés depuis le schéma du bloc
 * sélectionné (docs/06-moteur-de-blocs.md §6.4), jamais codés en dur par
 * type de nœud. */
export function PropertiesPanel({ node, onChange }: Props) {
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

  return (
    <div className="panel">
      <h2>
        {t("panel.properties.title")}
        <span className="mono faint">
          {t("panel.properties.node_id")} #{node.id}
        </span>
      </h2>
      <div className="prop-node-tag">{t(descriptor.labelKey)}</div>

      {descriptor.fields.length === 0 && <p className="empty-hint">—</p>}

      {descriptor.fields.map((field) => {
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
