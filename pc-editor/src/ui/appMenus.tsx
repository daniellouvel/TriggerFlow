import { MenuBar, type MenuGroup } from "../components/MenuBar";
import { t } from "../i18n";
import { EXPECTED_PROTOCOL_VERSION } from "../protocol/commands";
import { showMessage } from "./dialog";
import { IconChip, IconFlash, IconInfo, IconNew, IconOpen, IconPlug, IconRedo, IconSave, IconSettings, IconTrash, IconUndo } from "./icons";

/** Actions que la barre de menus peut déclencher. Construite par App.tsx
 * à chaque rendu ; ce module ne garde aucun état. */
export type AppMenuActions = {
  newProgram: () => void;
  openProgram: () => void;
  /** Ouvre un programme type fourni avec l'éditeur (2026-11-12). */
  openExample: (file: string) => void;
  openCarnet: () => void;
  openDisplay: () => void;
  openEditorSettings: () => void;
  openWifi: () => void;
  save: () => void;
  undo: () => void;
  redo: () => void;
  deleteSelected: () => void;
  hasSelection: boolean;
  openSettings: () => void;
  openBlockDefaults: () => void;
  openServoSettings: () => void;
  openFlashes: () => void;
  openValves: () => void;
  openPlugs: () => void;
  connected: boolean;
  firmwareBusy: boolean;
  requestFirmwareUpdate: () => void;
  connect: () => void;
  disconnect: () => void;
  /** Version lue par GET_INFO, null tant qu'aucune carte n'a répondu. */
  firmwareVersion: string | null;
  appVersion: string;
};

/** Barre de menus de l'application. Les menus sont construits dans ce
 * composant (et non dans App) : App ne fait que passer les actions. */
export function AppMenuBar(actions: AppMenuActions) {
  return <MenuBar menus={buildAppMenus(actions)} />;
}

/** Menus Fichier / Édition / Configuration / Aide (2026-11-06). Les raccourcis
 * affichés ici sont ceux que `useEditorShortcuts` écoute réellement. */
function buildAppMenus(a: AppMenuActions): MenuGroup[] {
  return [
    {
      label: t("menu.file"),
      items: [
        { label: t("menu.new"), icon: <IconNew />, shortcut: "Ctrl+N", onSelect: a.newProgram },
        { label: t("menu.open"), icon: <IconOpen />, shortcut: "Ctrl+O", onSelect: a.openProgram },
        { label: t("menu.example_valve"), onSelect: () => a.openExample("vanne-temps-reponse") },
        { label: t("menu.example_two_valves"), onSelect: () => a.openExample("deux-vannes-synchronisees") },
        { label: t("menu.example_trigger_flash"), onSelect: () => a.openExample("declencheur-et-flash") },
        { label: t("menu.save"), icon: <IconSave />, shortcut: "Ctrl+S", onSelect: a.save },
      ],
    },
    {
      label: t("menu.edit"),
      items: [
        { label: t("action.undo"), icon: <IconUndo />, shortcut: "Ctrl+Z", onSelect: a.undo },
        { label: t("action.redo"), icon: <IconRedo />, shortcut: "Ctrl+Y", onSelect: a.redo },
        { label: t("action.delete"), icon: <IconTrash />, shortcut: "Suppr", onSelect: a.deleteSelected, disabled: !a.hasSelection, separatorBefore: true },
      ],
    },
    {
      label: t("menu.config"),
      items: [
        /* Connexion à la carte et son logiciel. */
        a.connected
          ? { label: t("action.disconnect"), icon: <IconPlug />, onSelect: a.disconnect }
          : { label: t("action.connect"), icon: <IconPlug />, onSelect: a.connect },
        { label: t("firmware.button"), icon: <IconChip />, onSelect: a.requestFirmwareUpdate, disabled: a.firmwareBusy, separatorBefore: true },
        { label: t("menu.wifi"), onSelect: a.openWifi },
        /* Bibliothèques de matériel (flashs, électrovannes). */
        { label: t("action.flashes"), icon: <IconFlash />, onSelect: a.openFlashes, separatorBefore: true },
        { label: t("action.valves"), icon: <IconChip />, onSelect: a.openValves },
        { label: t("action.plugs"), icon: <IconChip />, onSelect: a.openPlugs },
        /* Préférences des blocs (palette, valeurs par défaut). */
        { label: t("action.settings"), icon: <IconSettings />, shortcut: "Ctrl+,", onSelect: a.openSettings, separatorBefore: true },
        { label: t("action.block_defaults"), icon: <IconSettings />, onSelect: a.openBlockDefaults },
        { label: t("action.servo_settings"), icon: <IconSettings />, onSelect: a.openServoSettings },
        /* Affichage et historique des séances. */
        { label: t("menu.editor"), onSelect: a.openEditorSettings, separatorBefore: true },
        { label: t("menu.carnet"), onSelect: a.openCarnet },
      ],
    },
    {
      label: t("menu.help"),
      items: [
        {
          label: t("menu.about"),
          icon: <IconInfo />,
          onSelect: () =>
            void showMessage(
              t("menu.about_text", {
                app: a.appVersion,
                firmware: a.firmwareVersion ?? t("menu.not_connected"),
                protocol: EXPECTED_PROTOCOL_VERSION,
              }),
            ),
        },
      ],
    },
  ];
}
