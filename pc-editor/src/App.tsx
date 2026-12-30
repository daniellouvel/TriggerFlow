import { useCallback, useMemo, useRef, useState, useEffect } from "react";
import {
  ReactFlow,
  ReactFlowProvider,
  Background,
  Controls,
  MiniMap,
  addEdge,
  useNodesState,
  useEdgesState,
  useReactFlow,
  type Connection,
  type Edge,
  type NodeTypes,
  type EdgeTypes,
} from "@xyflow/react";
import "@xyflow/react/dist/style.css";
import "./editor.css";

import { BlockNode } from "./components/BlockNode";
import { BlockEdge } from "./components/BlockEdge";
import { ContextMenu } from "./components/ContextMenu";
import { AddBranchMenu } from "./components/AddBranchMenu";
import { Palette } from "./components/Palette";
import { PropertiesPanel } from "./components/PropertiesPanel";
import { IoMonitorPanel } from "./components/IoMonitorPanel";
import { InputTunerPanel } from "./components/InputTunerPanel";
import { FlashTriggerPanel } from "./components/FlashTriggerPanel";
import { ValvePanel } from "./components/ValvePanel";
import { ValveLibraryPanel } from "./components/ValveLibraryPanel";
import { loadValveLibrary, saveValveLibrary, type ValveProfile } from "./model/valveLibrary";
import { assignValve, isValveTable, syncValveTable, type ValveTable } from "./model/valveTable";
import { LogPanel, type LogEvent } from "./components/LogPanel";
import { BlockVisibilityPanel, BlockDefaultsPanel, EditorSettingsPanel, ServoPanel } from "./components/SettingsPanel";
import { useServoLibrary, parseServos } from "./model/servoLibrary";
import { CarnetPanel } from "./components/CarnetPanel";
import { WifiPanel, type WifiState } from "./components/SettingsPanel";
import { PlugPanel } from "./components/PlugPanel";
import {
  loadPlugs,
  mergePlugsFromProgram,
  plugAddressFor,
  plugAddressOk,
  plugSettingsFor,
  plugsForProgram,
  renamedPlugs,
  savePlugs,
  type PlugEntry,
} from "./model/plugLibrary";
import { CARNET_MAX, carnetMarkdown, loadCarnet, saveCarnet, sessionFromEvents, type SessionRecord } from "./model/carnet";
import { FlashPanel } from "./components/FlashPanel";
import { ShootingPanel } from "./components/ShootingPanel";
import { pendingTrim, type KeepTarget, type TrimTable } from "./model/trims";
import {
  isFlashTable,
  latencyFor,
  loadLibrary,
  saveLibrary,
  withCalibration,
  flashParamsFor,
  type FlashAssignment,
  type FlashProfile,
  type FlashTable,
} from "./model/flashLibrary";
import { BLOCK_BY_TYPE, CATEGORY_COLOR_VAR } from "./model/blocks";
import { blockColorHex } from "./model/blockColors";
import { NEW_PROGRAM_FILE } from "./model/exampleProgram";
import { validateGraph, MAX_LOOP_COUNT, MAX_PROGRAM_BLOCKS, durationMicros } from "./model/validate";
import type { DelayInfo, PlugInfo } from "./model/chronogram.ts";
import { buildProgram } from "./model/buildProgram";
import { deviceErrorKey, deviceFaultKey } from "./protocol/deviceErrors";
import { findInsertPoint, insertBlockAt } from "./model/insertion";
import { AppDialogHost } from "./components/AppDialogHost";
import { FirmwareOverlay } from "./components/FirmwareOverlay";
import { askConfirm, showMessage } from "./ui/dialog";
import { AppMenuBar, type AppMenuActions } from "./ui/appMenus";
import { useFirmwareUpdate } from "./ui/useFirmwareUpdate";
import { useEditorShortcuts } from "./ui/useEditorShortcuts";
import { autoLayout } from "./model/autoLayout";
import { useHiddenBlocks } from "./model/blockVisibility";
import { useBlockDefaults } from "./model/blockDefaults";
import { SerialTransport, isWebSerialSupported } from "./protocol/serialTransport";
import { programFingerprint } from "./model/boardSync";
import {
  uploadProgramFrame,
  downloadProgramFrame,
  startFrame,
  stopFrame,
  pauseFrame,
  resumeFrame,
  connectFrame,
  getInfoFrame,
  getStatusFrame,
  getPlanFrame,
  getLogFrame,
  setTrimFrame,
  setWifiFrame,
  getWifiFrame,
  plugConfigFrame,
  pingPlugFrame,
  EXPECTED_PROTOCOL_VERSION,
} from "./protocol/commands";
import {
  programToFlow,
  nextNodeId,
  defaultParamsFor,
  TF_MAX_VALUE_INPUTS,
  type BlockNode as BlockNodeType,
} from "./model/graphAdapter";
import type { ProgramFile, ProgramNodeUi } from "./model/program";
import { FW_MAX_PROGRAM_BYTES, FW_MAX_PROGRAM_TOKENS, measureProgram, sizeLevel } from "./model/programSize";
import { loadJSON, saveJSON } from "./storage";
import { t } from "./i18n";

/** Signature stable pour comparer "ce qui est sur le canevas" à "ce qui a
 * été envoyé au contrôleur" (bouton Envoyer rouge/vert) -- flowToProgram()
 * met un `metadata.created` à `new Date().toISOString()` à CHAQUE appel,
 * qui diffère forcément d'un appel à l'autre même pour un contenu
 * identique ; l'exclure est nécessaire, sinon la comparaison ne matche
 * jamais et le bouton reste rouge indéfiniment. */
/** Une prise telle qu'elle entre dans la comparaison : la liste locale ou celle d'un fichier. */
type SignaturePlug = { name: string; address: string; stop?: string; stopState?: string };

function programSignature(
  name: string,
  nodes: BlockNodeType[],
  edges: Edge[],
  flashes: FlashTable,
  valves: ValveTable,
  plugs: SignaturePlug[] = [],
): string {
  /* Un téléchargement remet les blocs en disposition Ranger : la disposition n'est donc pas
   * ce qui distingue le programme envoyé. Même critère que « non enregistré » (2026-11-07). */
  return contentSignature(name, nodes, edges, flashes, valves, plugs);
}

/** Signature du CONTENU, pour le marquage « non enregistré » (2026-11-06).
 * Les positions sont exclues : déplacer un bloc ou lancer Ranger ne change
 * pas le programme, et ne doit pas faire clignoter le point orange. */
function contentSignature(
  name: string,
  nodes: BlockNodeType[],
  edges: Edge[],
  flashes: FlashTable,
  valves: ValveTable,
  plugs: SignaturePlug[] = [],
): string {
  /* Seules les prises utilisées par un bloc entrent dans la comparaison (2026-11-13) :
   * changer le STOP d'une prise que personne n'utilise ne change pas le programme. */
  const used = new Set(nodes.filter((n) => n.data.blockType === "SMART_PLUG").map((n) => String(n.data.params.plug ?? "")));
  const usedPlugs = plugs
    .filter((p) => used.has(p.name))
    .map((p) => ({ name: p.name, address: p.address, stop: (p.stopState ?? p.stop ?? "none") as "none" | "on" | "off" }));
  const { metadata: _metadata, ...rest } = buildProgram(name, nodes, edges, flashes, valves, usedPlugs);
  return JSON.stringify({ ...rest, nodes: rest.nodes.map(({ position: _position, ...n }) => n) });
}

/** Le programme tel qu'il s'enregistre et s'envoie (2026-11-02) : celui du
 * canevas, plus la table des flashs, et pour chaque Délai calculé le
 * retard du flash qu'il compense ("flash_latency", ajouté par le firmware
 * à la correction saisie). */
/** Texte d'un refus du contrôleur : traduit quand le message est connu
 * (protocol/deviceErrors.ts), sinon montré tel quel. */
function refusal(error: unknown): string {
  const key = deviceErrorKey(error);
  return key ? t(key) : t("error.send_failed", { message: String(error ?? "?") });
}

/** Nombre d'événements que le contrôleur renvoie au plus par GET_LOG
 * (TF_LOG_DRAIN_MAX, tf_commands.c) : une réponse pleine veut dire qu'il
 * en reste. */
const LOG_DRAIN_MAX = 32;

/** La carte attend une prise jusqu'à 2 s par requête, deux requêtes pour ses
 * réglages : plus que les 3 s d'attente habituelles d'une réponse. */
const PLUG_TIMEOUT_MS = 10000;

const nodeTypes: NodeTypes = { block: BlockNode };
const edgeTypes: EdgeTypes = { block: BlockEdge };
const NODE_FALLBACK_WIDTH = 170;
const NODE_FALLBACK_HEIGHT = 80;
const LOG_EVENTS_MAX = 200;

type Snapshot = { nodes: BlockNodeType[]; edges: Edge[] };
type ContextMenuState = { nodeId: string; x: number; y: number };
type DeviceState = "disconnected" | "connecting" | "connected" | "busy";
/** État réel du moteur d'exécution firmware (GET_STATUS), pas la
 * connexion elle-même -- null tant qu'aucun sondage n'a encore répondu
 * (juste après connexion, ou déconnecté). */
type EngineState = "IDLE" | "RUNNING" | "PAUSED" | "ERROR" | null;

/** Brouillon auto-sauvegardé (voir plus bas) -- une validation minimale
 * pour ne pas planter sur un brouillon corrompu ou d'un format antérieur,
 * auquel cas on retombe silencieusement sur l'exemple par défaut. */
function isValidProgramFile(value: unknown): value is ProgramFile {
  const v = value as Partial<ProgramFile> | null;
  return !!v && Array.isArray(v.nodes) && Array.isArray(v.connections);
}

const TFPROG_TYPES = [{ description: "Programme TriggerFlow", accept: { "application/json": [".tfprog"] } }];

/* Nouveau programme (2026-11-06) : un Départ relié à une Fin, pour partir
 * d'une chaîne valide au lieu d'un canevas vide. */
function newProgramGraph(): { nodes: BlockNodeType[]; edges: Edge[] } {
  return programToFlow(NEW_PROGRAM_FILE);
}

/* Connexion (2026-11-15) : maillon de chaîne, barré quand la carte n'est pas connectée. */
function LinkIcon({ plugged }: { plugged: boolean }) {
  return (
    <svg width="18" height="18" viewBox="0 0 24 24" fill="none" stroke="currentColor" strokeWidth="2" strokeLinecap="round" strokeLinejoin="round" aria-hidden="true">
      <path d="M10 13a5 5 0 0 0 7.54.54l3-3a5 5 0 0 0-7.07-7.07l-1.72 1.71" />
      <path d="M14 11a5 5 0 0 0-7.54-.54l-3 3a5 5 0 0 0 7.07 7.07l1.71-1.71" />
      {!plugged && <path d="M3 3l18 18" />}
    </svg>
  );
}

function Editor() {
  const initialProgram = useMemo(() => {
    const draft = loadJSON<ProgramFile>("draft");
    return isValidProgramFile(draft) ? draft : NEW_PROGRAM_FILE;
  }, []);
  const initial = useMemo(() => programToFlow(initialProgram), [initialProgram]);
  const [nodes, setNodes, onNodesChange] = useNodesState<BlockNodeType>(initial.nodes);
  const [edges, setEdges, onEdgesChange] = useEdgesState(initial.edges);
  const [selectedId, setSelectedId] = useState<string | null>(null);
  /** Nœud fautif d'un dernier UPLOAD_PROGRAM refusé à la compilation
   * (reply.node_index, tf_commands.c) -- mis en évidence sur le canevas
   * plutôt qu'un simple message texte. compileErrorProgramJson fixe la
   * signature du programme au moment de l'erreur ; dérivé plus bas
   * (activeCompileErrorNodeId) plutôt qu'effacé par un effet, pour que
   * le surlignage disparaisse automatiquement dès que le canevas change
   * sans re-render en cascade. */
  const [compileErrorNodeId, setCompileErrorNodeId] = useState<string | null>(null);
  const [compileErrorProgramJson, setCompileErrorProgramJson] = useState<string | null>(null);
  const [contextMenu, setContextMenu] = useState<ContextMenuState | null>(null);
  /* Clic droit sur le "+" d'une sortie : choix du bloc à ajouter (2026-11-06).
   * Le clic gauche garde son comportement (ajoute un Délai). */
  const [addBranchMenu, setAddBranchMenu] = useState<{ sourceId: string; port: string; x: number; y: number } | null>(
    null,
  );
  const [programName, setProgramName] = useState(initialProgram.name);
  /* Une fenêtre par réglage (2026-11-12) : null = aucune ouverte. */
  const [settingsOpen, setSettingsOpen] = useState<null | "visibility" | "defaults" | "servos">(null);
  const { servos, upsertServo, removeServo, mergeIncoming: mergeServosIncoming } = useServoLibrary();
  const servosRef = useRef(servos);
  useEffect(() => {
    servosRef.current = servos;
  }, [servos]);
  const mergeServosRef = useRef(mergeServosIncoming);
  useEffect(() => {
    mergeServosRef.current = mergeServosIncoming;
  }, [mergeServosIncoming]);
  /* Version du firmware lue à la connexion (GET_INFO), affichée dans Aide (2026-11-06). */
  const [firmwareVersion, setFirmwareVersion] = useState<string | null>(null);
  /* Flashs (2026-11-02) : bibliothèque de ce navigateur, table du
   * programme (enregistrée avec lui), et corrections en direct du panneau
   * Prise de vue -- voir model/flashLibrary.ts et ShootingPanel.tsx. */
  const [flashOpen, setFlashOpen] = useState(false);
  /* Électrovannes (2026-11-06) : bibliothèque de modèles, fenêtre Configuration. */
  const [valveOpen, setValveOpen] = useState(false);
  const [valveLibrary, setValveLibrary] = useState<ValveProfile[]>(() => loadValveLibrary());
  useEffect(() => { saveValveLibrary(valveLibrary); }, [valveLibrary]);
  /* Table des vannes du programme : sortie -> modèle (2026-11-06, model/valveTable.ts). */
  const [valveTable, setValveTable] = useState<ValveTable>(() =>
    isValveTable(initialProgram.valves) ? initialProgram.valves : {},
  );
  const valveTableRef = useRef(valveTable);
  useEffect(() => { valveTableRef.current = valveTable; }, [valveTable]);
  /* Modifier ou supprimer un modèle recale aussi la table du programme. */
  const handleValveLibraryChange = useCallback((lib: ValveProfile[]) => {
    setValveLibrary(lib);
    setValveTable((table) => syncValveTable(table, lib));
  }, []);
  const [flashLibrary, setFlashLibrary] = useState<FlashProfile[]>(() => loadLibrary());
  const [flashTable, setFlashTable] = useState<FlashTable>(() =>
    isFlashTable(initialProgram.flashes) ? initialProgram.flashes : {},
  );
  const [trims, setTrims] = useState<TrimTable>({});
  const { hidden: hiddenBlocks, toggle: toggleHiddenBlock, showAll: showAllBlocks } = useHiddenBlocks();
  /* Valeurs par défaut des nouveaux blocs (Paramètres, 2026-11-12). La ref sert
   * aux gestionnaires d'événements qui posent un bloc. */
  const { defaults: blockDefaults, setDefault: setBlockDefault, resetDefaults: resetBlockDefaults } = useBlockDefaults();
  const blockDefaultsRef = useRef(blockDefaults);
  useEffect(() => {
    blockDefaultsRef.current = blockDefaults;
  }, [blockDefaults]);
  const { screenToFlowPosition, fitView } = useReactFlow();
  /* Demande de recentrage du canevas (Réorganiser, programme ouvert). Le recentrage part
   * après le rendu : les blocs doivent être à leur nouvelle place et mesurés, sinon
   * fitView cadre l'ancienne disposition (défaut de la 0.2.28). Zoom limité à 100 %,
   * pour qu'un petit programme ne soit pas grossi. */
  const [fitTick, setFitTick] = useState(0);
  useEffect(() => {
    if (fitTick === 0) return;
    const id = window.setTimeout(() => {
      void fitView({ padding: 0.2, maxZoom: 1, duration: 300 });
    }, 80);
    return () => window.clearTimeout(id);
  }, [fitTick, fitView]);
  const wrapperRef = useRef<HTMLDivElement>(null);

  const transportRef = useRef<SerialTransport | null>(null);
  const [deviceState, setDeviceState] = useState<DeviceState>("disconnected");
  const [deviceMessage, setDeviceMessage] = useState<string | null>(null);
  const [engineState, setEngineState] = useState<EngineState>(null);
  /* Raison d'un arrêt décidé par le contrôleur (GET_STATUS "fault"), en clé de traduction. */
  const [faultKey, setFaultKey] = useState<string | null>(null);
  /* Vrai quand le moteur attend une entrée (GET_STATUS, 2026-11-06) : la séquence
   * reste « en cours » tant que l'entrée n'arrive pas. */
  const [waitingInput, setWaitingInput] = useState(false);
  /* Fronts d'entrée et événements de journal perdus (GET_STATUS "lost", GET_LOG
   * "dropped", 2026-12-04) : plus aucune perte silencieuse. Les fronts sont comptés
   * par séquence côté firmware ; le journal, depuis la connexion. */
  const [lostEdges, setLostEdges] = useState(0);
  const [logDropped, setLogDropped] = useState(0);
  const previousEngineStateRef = useRef<EngineState>(null);
  const [logEvents, setLogEvents] = useState<LogEvent[]>([]);
  /* Carnet de séance (2026-11-12) : une séance gardée à chaque séquence terminée
   * (RUNNING -> IDLE), avec son journal et une note. */
  const [carnet, setCarnet] = useState<SessionRecord[]>(() => loadCarnet());
  const [carnetOpen, setCarnetOpen] = useState(false);
  /* Mini-carte affichée ou non (Configuration → Affichage). */
  const [showMiniMap, setShowMiniMap] = useState<boolean>(() => loadJSON<boolean>("showMiniMap") !== false);
  /* Thème (automatique, clair ou sombre) et onglet du bas, réglables dans Affichage (2026-11-15). */
  const [theme, setTheme] = useState<"system" | "light" | "dark">(() => {
    const v = loadJSON<string>("theme");
    return v === "light" || v === "dark" ? v : "system";
  });
  /* Barre d'outils en icônes (vrai) ou en libellés (faux), réglable dans Éditeur (2026-11-15). */
  const [toolbarIcons, setToolbarIcons] = useState<boolean>(() => loadJSON<string>("toolbarMode") !== "labels");
  const changeToolbarIcons = useCallback((on: boolean) => {
    setToolbarIcons(on);
    saveJSON("toolbarMode", on ? "icons" : "labels");
  }, []);
  /* Pastilles « fixe / front / moteur » sur les blocs (GET_PLAN), réglables dans Éditeur (2026-12-05). */
  const [showPlanBadges, setShowPlanBadges] = useState<boolean>(() => loadJSON<boolean>("planBadges") !== false);
  const changeShowPlanBadges = useCallback((on: boolean) => {
    setShowPlanBadges(on);
    saveJSON("planBadges", on);
  }, []);
  /* Rafraîchissement des entrées (0 = jamais) et suspension pendant une séquence (2026-11-15). */
  const [ioRefresh, setIoRefresh] = useState<number>(() => {
    const v = loadJSON<number>("ioRefresh");
    return v === 0 || v === 2000 ? v : 1000;
  });
  const [ioPause, setIoPause] = useState<boolean>(() => loadJSON<boolean>("ioPause") !== false);
  const changeIoRefresh = useCallback((ms: number) => {
    setIoRefresh(ms);
    saveJSON("ioRefresh", ms);
  }, []);
  const changeIoPause = useCallback((on: boolean) => {
    setIoPause(on);
    saveJSON("ioPause", on);
  }, []);
  const [dockTab, setDockTab] = useState<"journal" | "chrono">(() => (loadJSON<string>("dockTab") === "chrono" ? "chrono" : "journal"));
  useEffect(() => {
    const root = document.documentElement;
    if (theme === "system") root.removeAttribute("data-theme");
    else root.setAttribute("data-theme", theme);
  }, [theme]);
  const changeTheme = useCallback((value: "system" | "light" | "dark") => {
    setTheme(value);
    saveJSON("theme", value);
  }, []);
  const changeDockTab = useCallback((value: "journal" | "chrono") => {
    setDockTab(value);
    saveJSON("dockTab", value);
  }, []);
  /* Bouton de la barre : bascule clair / sombre à partir de ce qui s'affiche. */
  const toggleTheme = useCallback(() => {
    const dark = theme === "dark" || (theme === "system" && window.matchMedia("(prefers-color-scheme: dark)").matches);
    changeTheme(dark ? "light" : "dark");
  }, [theme, changeTheme]);
  const [editorOpen, setEditorOpen] = useState(false);
  const [wifiOpen, setWifiOpen] = useState(false);
  /* Prises connectées de l'éditeur (2026-11-13) : nom et adresse, voir plugLibrary.ts. */
  const [plugs, setPlugs] = useState<PlugEntry[]>(() => loadPlugs());
  const [plugOpen, setPlugOpen] = useState(false);
  const plugsRef = useRef(plugs);
  useEffect(() => { plugsRef.current = plugs; }, [plugs]);
  useEffect(() => { savePlugs(plugs); }, [plugs]);
  /* Modifier la liste des prises : chaque bloc qui pointe une prise reprend son
   * nom et son adresse (repérés par l'identifiant de la prise, pour suivre un renommage). */
  const onPlugsChange = useCallback(
    (next: PlugEntry[]) => {
      /* Correspondance calculée tout de suite, pas dans la mise à jour des blocs (voir renamedPlugs). */
      const renamed = renamedPlugs(plugsRef.current, next);
      plugsRef.current = next;
      setPlugs(next);
      setNodes((ns) =>
        ns.map((n) => {
          if (n.data.blockType !== "SMART_PLUG") return n;
          const after = renamed.get(String(n.data.params.plug ?? ""));
          if (!after) return n;
          const address = plugAddressOk(after.address) ? after.address : String(n.data.params.address ?? "");
          return { ...n, data: { ...n.data, params: { ...n.data.params, plug: after.name, address } } };
        }),
      );
    },
    [setNodes],
  );
  /* Identifiants Wi-Fi envoyés à la carte (2026-11-13). Le mot de passe n'est jamais journalisé. */
  /* Réglages d'une prise (voyants, état au démarrage) envoyés par la carte (2026-11-13). */
  const applyPlug = useCallback(async (plug: PlugEntry): Promise<string | null> => {
    const transport = transportRef.current;
    if (!transport?.connected) return t("plug.needs_connection");
    const reply = await transport.sendFrame(plugConfigFrame(plug.address, plug.type ?? "shelly_gen1", plugSettingsFor(plug)), PLUG_TIMEOUT_MS);
    if (reply.ok) return null;
    return refusal(reply.error);
  }, []);

  /* Réseau actuel de la carte, pour pré-remplir la fenêtre (2026-11-13). Null si rien n'est enregistré. */
  const loadWifi = useCallback(async (): Promise<WifiState | null> => {
    const transport = transportRef.current;
    if (!transport?.connected) return null;
    const reply = await transport.sendFrame(getWifiFrame());
    if (!reply.ok) return null;
    return {
      stored: reply.stored === true,
      ssid: String(reply.ssid ?? ""),
      ip: String(reply.ip ?? ""),
      active: reply.active === true,
      clients: Number(reply.clients ?? 0),
      plugAcks: Number(reply.plug_acks ?? 0),
      plugFailures: Number(reply.plug_failures ?? 0),
    };
  }, []);
  const saveWifi = useCallback(async (ssid: string, password: string, ip: string, mask: string): Promise<string | null> => {
    const transport = transportRef.current;
    if (!transport?.connected) return t("wifi.not_connected");
    const reply = await transport.sendFrame(setWifiFrame(ssid, password, ip, mask));
    if (reply.ok) return null;
    return refusal(reply.error);
  }, []);
  const toggleMiniMap = useCallback((on: boolean) => {
    setShowMiniMap(on);
    saveJSON("showMiniMap", on);
  }, []);
  /* Références lues par le sondage (qui détecte la fin de séquence). */
  const logEventsRef = useRef<LogEvent[]>([]);
  const programNameRef = useRef("");
  useEffect(() => {
    logEventsRef.current = logEvents;
    programNameRef.current = programName;
  }, [logEvents, programName]);
  useEffect(() => {
    saveCarnet(carnet);
  }, [carnet]);
  /** Blocs déjà exécutés au moins une fois pendant la séquence en cours
   * (docs/11-reference-blocs.md: plusieurs blocs peuvent partager un même
   * canal, donc c'est volontairement approximatif, pas une trace précise
   * par bloc). Reste vert jusqu'au prochain START -- voir handleStartDevice. */
  const [executedNodeIds, setExecutedNodeIds] = useState<Set<string>>(new Set());
  /** Classe de chaque bloc du programme chargé sur la carte (GET_PLAN, firmware
   * 0.3.12), par id de bloc. Vide tant que la carte n'a pas répondu (ancien
   * firmware, pas de connexion) : le canevas n'affiche alors aucune pastille. */
  const [planByNodeId, setPlanByNodeId] = useState<Record<string, { klass: string; offsetUs: number; armable: boolean }>>({});
  /** JSON du dernier programme confirmé synchronisé avec le contrôleur
   * (Envoyer réussi, ou Télécharger depuis le contrôleur) -- null tant
   * qu'aucun des deux n'a encore eu lieu sur cette connexion. Comparé au
   * programme courant pour colorer le bouton "Envoyer" (rouge = modifié
   * depuis, vert = identique à ce qui tourne sur la carte). */
  const [syncedProgramJson, setSyncedProgramJson] = useState<string | null>(null);

  const nodesRef = useRef(nodes);
  const edgesRef = useRef(edges);
  const flashTableRef = useRef(flashTable);
  const trimsRef = useRef(trims);
  useEffect(() => { flashTableRef.current = flashTable; }, [flashTable, valveTable]);
  useEffect(() => { trimsRef.current = trims; }, [trims]);
  useEffect(() => { saveLibrary(flashLibrary); }, [flashLibrary]);
  /** Snapshot of `program.nodes` from the last successful UPLOAD_PROGRAM
   * (Envoyer) -- GET_LOG's node_exec events carry a compiled node index,
   * which is only meaningful against the exact array that was compiled
   * (tf_program_compiler.c preserves nodes[] order 1:1), not against
   * whatever the canvas currently looks like if it's been edited since. */
  const uploadedNodesRef = useRef<ProgramFile["nodes"]>([]);
  /* Miroir d'état de uploadedNodesRef, pour calculer la table des délais
   * pendant le rendu sans lire une ref (2026-11-12). */
  const [uploadedNodes, setUploadedNodes] = useState<ProgramFile["nodes"]>([]);
  useEffect(() => { nodesRef.current = nodes; }, [nodes]);
  useEffect(() => { edgesRef.current = edges; }, [edges]);
  useEffect(() => () => { transportRef.current?.disconnect(); }, []);

  /** Marque `nodeId` comme exécuté -- reste vert jusqu'au prochain START. */
  const markNodeExecuted = useCallback((nodeId: string) => {
    setExecutedNodeIds((prev) => (prev.has(nodeId) ? prev : new Set(prev).add(nodeId)));
  }, []);

  /** GET_LOG vide le ring buffer du firmware à chaque appel (docs/04
   * §4.4) donc un seul consommateur peut exister : ce sondage alimente à
   * la fois le Journal (LogPanel, accumulé ici) et la pastille verte
   * "déjà exécuté" sur les blocs, via les événements "node_exec" (un par
   * bloc traversé, y compris les DELAY/contrôle sans canal -- voir
   * tf_event_log.h) dont le node_index est résolu contre le programme
   * exact envoyé au contrôleur (uploadedNodesRef), pas contre le canevas
   * en cours d'édition qui a pu changer depuis. Le bouton "Rafraîchir"
   * du Journal l'appelle directement plutôt que d'attendre le prochain
   * tick du sondage automatique ci-dessous. */
  const pollLog = useCallback(async () => {
    const transport = transportRef.current;
    if (!transport?.connected) return;
    try {
      /* Une réponse pleine veut dire qu'il reste des événements : on
       * continue tout de suite au lieu d'attendre la seconde suivante, sinon
       * le journal prend du retard dans une boucle. Borné : 8 lectures
       * vident le tampon du contrôleur (256 événements). */
      for (let round = 0; round < 8; round++) {
        const reply = await transport.sendFrame(getLogFrame());
        if (!reply.ok || !Array.isArray(reply.events)) return;
        if (typeof reply.dropped === "number" && reply.dropped > 0) {
          const dropped = reply.dropped;
          setLogDropped((n) => n + dropped);
        }
        const newEvents = reply.events as LogEvent[];
        if (newEvents.length === 0) return;
        setLogEvents((prev) => [...prev, ...newEvents].slice(-LOG_EVENTS_MAX));
        for (const evt of newEvents) {
          if (evt.kind !== "node_exec" || evt.node_index === undefined) continue;
          const jsonId = uploadedNodesRef.current[evt.node_index]?.id;
          if (jsonId !== undefined) {
            markNodeExecuted(String(jsonId));
          }
        }
        if (newEvents.length < LOG_DRAIN_MAX) return;
      }
    } catch {
      /* transient read/write error -- the next tick retries */
    }
  }, [markNodeExecuted]);

  /* Sondage GET_STATUS + GET_LOG pendant que la connexion est active --
   * sans le premier, la pastille d'état ne reflète que "connecté/
   * déconnecté", jamais ce que le contrôleur fait réellement (en cours,
   * en pause...), et un bouton Pause/Reprendre n'aurait aucun moyen de
   * savoir lequel afficher. GET_LOG vide le ring buffer du firmware à
   * chaque appel (docs/04 §4.4) donc un seul consommateur peut exister :
   * ce sondage alimente à la fois le Journal (LogPanel, accumulé ici) et
   * la pastille verte "déjà exécuté" sur les blocs (voir pollLog). */
  useEffect(() => {
    if (deviceState !== "connected" && deviceState !== "busy") {
      /* No polling while disconnected. engineState is left stale here on
       * purpose (clearing it would mean calling setState synchronously
       * from this effect) -- it's reset explicitly when a new connection
       * attempt starts (handleConnect), and every button gated on it
       * already also checks deviceState === "connected" first, so a
       * stale value here is never actually shown or acted on. */
      return;
    }
    let cancelled = false;
    const poll = async () => {
      const transport = transportRef.current;
      if (!transport?.connected) return;
      try {
        const reply = await transport.sendFrame(getStatusFrame());
        if (!cancelled && reply.ok && typeof reply.state === "string") {
          const nextState = reply.state as EngineState;
          /* Bug corrigé le 2026-09-18 : la pastille reste indéfiniment
           * sur "Séquence démarrée." (deviceMessage, la confirmation
           * ponctuelle de handleStart) car rien ne l'effaçait jamais --
           * elle masquait le vrai pillState (censé refléter l'état réel
           * du moteur, RUNNING/PAUSED/IDLE, une fois connecté) pour le
           * reste de la session. Dès que l'état moteur change réellement
           * (ex. RUNNING -> IDLE une fois la séquence terminée), on
           * efface le message ponctuel pour laisser reparaître le vrai
           * statut -- une confirmation d'erreur/d'envoi qui n'accompagne
           * aucun changement d'état reste affichée, elle. */
          if (nextState !== previousEngineStateRef.current) {
            setDeviceMessage(null);
          }
          /* Nouvelle séquence lancée d'ailleurs (page web, bouton physique) : les
           * points verts de la précédente s'effacent. Une reprise après pause
           * (PAUSED -> RUNNING) ne compte pas comme une nouvelle séquence (2026-11-13). */
          if (nextState === "RUNNING" && previousEngineStateRef.current !== "RUNNING" && previousEngineStateRef.current !== "PAUSED") {
            setExecutedNodeIds(new Set());
          }
          /* Fin de séquence : une séance est gardée dans le carnet (2026-11-12). */
          if (previousEngineStateRef.current === "RUNNING" && nextState === "IDLE") {
            /* Un court délai : le dernier GET_LOG peut arriver juste après l'état IDLE. */
            window.setTimeout(() => {
              const session = sessionFromEvents(logEventsRef.current, programNameRef.current);
              if (session) setCarnet((c) => [session, ...c].slice(0, CARNET_MAX));
            }, 1500);
          }
          previousEngineStateRef.current = nextState;
          setEngineState(nextState);
          setWaitingInput(reply.waiting_input === true);
          const lost = reply.lost as Record<string, unknown> | undefined;
          if (lost && typeof lost === "object") {
            const num = (v: unknown) => (typeof v === "number" ? v : 0);
            setLostEdges(num(lost.paused) + num(lost.no_waiter) + num(lost.stale) + num(lost.queue));
          }
          setFaultKey(deviceFaultKey(reply.fault));
        }
      } catch {
        /* transient read/write error -- the next tick retries */
      }
    };
    poll();
    pollLog();
    const id = setInterval(() => {
      poll();
      pollLog();
    }, 1000);
    return () => {
      cancelled = true;
      clearInterval(id);
    };
  }, [deviceState, pollLog]);

  /* Brouillon auto-sauvegardé (localStorage, pas le fichier .tfprog) --
   * pour qu'un rafraîchissement de page accidentel ne perde pas le
   * travail en cours ; l'export manuel reste le seul moyen de partager
   * ou d'archiver un programme. Léger anti-rebond pour ne pas réécrire à
   * chaque frappe. */
  useEffect(() => {
    const id = setTimeout(() => {
      saveJSON("draft", buildProgram(programName, nodes, edges, flashTable, valveTable, plugsForProgram(plugsRef.current), servosRef.current));
    }, 500);
    return () => clearTimeout(id);
  }, [nodes, edges, programName, flashTable, valveTable]);

  const undoStack = useRef<Snapshot[]>([]);
  const redoStack = useRef<Snapshot[]>([]);

  /* Modifications non enregistrées (2026-11-06) : le contenu courant est
   * comparé à la signature du dernier export ou import (ou du programme chargé
   * au démarrage). Annuler jusqu'à l'état enregistré efface le point orange ;
   * un déplacement de bloc ne le fait pas apparaître (contentSignature). Sert
   * au point dans le nom du programme et à l'avertissement de fermeture. */
  const [savedSignature, setSavedSignature] = useState<string>(() =>
    contentSignature(
      initialProgram.name,
      initial.nodes,
      initial.edges,
      isFlashTable(initialProgram.flashes) ? initialProgram.flashes : {},
      isValveTable(initialProgram.valves) ? initialProgram.valves : {},
    ),
  );
  const currentSignature = useMemo(
    () => contentSignature(programName, nodes, edges, flashTable, valveTable, plugs),
    [programName, nodes, edges, flashTable, valveTable, plugs],
  );
  const dirty = savedSignature !== currentSignature;

  const commit = useCallback((apply: () => void) => {
    undoStack.current.push({ nodes: nodesRef.current, edges: edgesRef.current });
    redoStack.current = [];
    apply();
  }, []);

  useEffect(() => {
    if (!dirty) return;
    const warn = (e: BeforeUnloadEvent) => {
      e.preventDefault();
      e.returnValue = "";
    };
    window.addEventListener("beforeunload", warn);
    return () => window.removeEventListener("beforeunload", warn);
  }, [dirty]);

  const undo = useCallback(() => {
    const prev = undoStack.current.pop();
    if (!prev) return;
    redoStack.current.push({ nodes: nodesRef.current, edges: edgesRef.current });
    setNodes(prev.nodes);
    setEdges(prev.edges);
  }, [setNodes, setEdges]);

  const redo = useCallback(() => {
    const next = redoStack.current.pop();
    if (!next) return;
    undoStack.current.push({ nodes: nodesRef.current, edges: edgesRef.current });
    setNodes(next.nodes);
    setEdges(next.edges);
  }, [setNodes, setEdges]);

  /* Ajout de branche parallèle -- affordance explicite requise : créer une
   * nouvelle branche depuis un port de sortie déjà connecté doit être une
   * action visible sur le canevas, pas seulement permise par le format. */
  const handleAddBranch = useCallback(
    (sourceId: string, port: string, blockType: string = "DELAY") => {
      commit(() => {
        const source = nodesRef.current.find((n) => n.id === sourceId);
        if (!source) return;
        const siblingCount = edgesRef.current.filter(
          (e) => e.source === sourceId && e.sourceHandle === port,
        ).length;
        const id = String(nextNodeId(nodesRef.current));
        const newNode: BlockNodeType = {
          id,
          type: "block",
          position: { x: source.position.x + siblingCount * 190, y: source.position.y + 130 },
          data: { blockType, params: defaultParamsFor(blockType, flashTableRef.current, valveTableRef.current, blockDefaultsRef.current) },
        };
        setNodes((ns) => [...ns, newNode]);
        setEdges((es) => addEdge({ source: sourceId, sourceHandle: port, target: id, targetHandle: "in" }, es));
        setSelectedId(id);
      });
    },
    [commit, setNodes, setEdges],
  );

  const isValidConnection = useCallback(
    (conn: Connection | Edge) => {
      const targetDescriptor = BLOCK_BY_TYPE[
        nodesRef.current.find((n) => n.id === conn.target)?.data.blockType ?? ""
      ];
      if (!targetDescriptor) return true;

      /* Fils de valeur unifiés (2026-09-18) : un bloc consommateur de
       * valeur (Si/Comparer/Non, valueIns non nul) n'a qu'un port "in"
       * ordinaire -- mais tout ce qu'on y câble devient aussi un de ses
       * opérandes, donc la source doit produire une valeur, et l'arité (1
       * fixe, ou jusqu'à TF_MAX_VALUE_INPUTS) doit être respectée.
       * Remplace l'ancien port "value" séparé, qui causait la confusion
       * "deux fils différents à tirer". */
      if (targetDescriptor.valueIns && !targetDescriptor.valuePortNames) {
        const sourceDescriptor = BLOCK_BY_TYPE[
          nodesRef.current.find((n) => n.id === conn.source)?.data.blockType ?? ""
        ];
        if (!sourceDescriptor?.valueOut) return false;
        const wired = edgesRef.current.filter((e) => e.target === conn.target).length;
        const ceiling = targetDescriptor.valueIns === -1 ? TF_MAX_VALUE_INPUTS : 1;
        return wired < ceiling;
      }

      /* Ports de valeur NOMMÉS (LOGIC, 2026-09-21) : contrairement au cas
       * générique ci-dessus, l'arité n'est pas "jusqu'à N fils au total"
       * mais "au plus un fil par lettre" -- l'ordre de câblage seul ne
       * suffit plus à distinguer a de b une fois la formule non symétrique
       * (a+b+c.d). Même règle de source que ci-dessus (doit produire une
       * valeur), même dédoublonnage par targetHandle que le repli
       * joinCapable plus bas, mais explicite ici car ce bloc est aussi
       * joinCapable (jointure de contrôle sur le nombre de fils câblés). */
      if (targetDescriptor.valuePortNames) {
        const sourceDescriptor = BLOCK_BY_TYPE[
          nodesRef.current.find((n) => n.id === conn.source)?.data.blockType ?? ""
        ];
        if (!sourceDescriptor?.valueOut) return false;
        if (!conn.targetHandle || !targetDescriptor.valuePortNames.includes(conn.targetHandle)) return false;
        const alreadyOnThisPort = edgesRef.current.some(
          (e) => e.target === conn.target && e.targetHandle === conn.targetHandle,
        );
        return !alreadyOnThisPort;
      }

      if (targetDescriptor.joinCapable) return true;
      const alreadyConnected = edgesRef.current.some(
        (e) => e.target === conn.target && e.targetHandle === conn.targetHandle,
      );
      return !alreadyConnected;
    },
    [],
  );

  const onConnect = useCallback(
    (connection: Connection) => commit(() => setEdges((es) => addEdge(connection, es))),
    [commit, setEdges],
  );

  /* Trouve la liaison existante la plus proche d'un point donné, pour
   * pouvoir "couper la liaison et insérer le bloc" (demande utilisateur du
   * 2026-09-16) -- que ce bloc arrive par glisser-déposer depuis la
   * palette (onDrop) ou qu'il soit déjà sur le canevas et qu'on le
   * déplace sur une liaison (onNodeDragStop, corrigé le lendemain : ces
   * deux chemins ne partageaient pas la même détection). */
  const onDrop = useCallback(
    (event: React.DragEvent) => {
      event.preventDefault();
      const blockType = event.dataTransfer.getData("application/tf-block-type");
      const descriptor = BLOCK_BY_TYPE[blockType];
      if (!descriptor) return;
      /* Filet de sécurité (2026-09-22) -- la Palette grise déjà le chip
       * une fois un START posé, mais un drag déjà en cours au moment où
       * l'état change pourrait quand même aboutir ici. */
      if (descriptor.singleton && nodesRef.current.some((n) => n.data.blockType === blockType)) return;
      const position = screenToFlowPosition({ x: event.clientX, y: event.clientY });

      // Les blocs à ports nommés (IF/COMPARER/COMPTEUR) peuvent aussi
      // s'insérer dans une liaison : le premier port de sortie déclaré
      // prend la place de la chaîne principale, les autres restent à
      // câbler manuellement -- convention documentée dans pc-editor/README.md.
      const canInsertInline = descriptor.ins > 0 && descriptor.outs > 0;
      const insertOutPort = descriptor.outPorts?.[0] ?? "out";

      commit(() => {
        const id = String(nextNodeId(nodesRef.current));
        const newNode: BlockNodeType = {
          id,
          type: "block",
          position: { x: position.x - NODE_FALLBACK_WIDTH / 2, y: position.y - NODE_FALLBACK_HEIGHT / 2 },
          data: { blockType, params: defaultParamsFor(blockType, flashTableRef.current, valveTableRef.current, blockDefaultsRef.current) },
        };
        const ip = canInsertInline ? findInsertPoint(position, nodesRef.current, edgesRef.current) : null;
        const res = ip ? insertBlockAt(ip, [...nodesRef.current, newNode], edgesRef.current, id, insertOutPort) : null;
        if (res) {
          setNodes(res.nodes);
          setEdges(res.edges);
        } else {
          setNodes((ns) => [...ns, newNode]);
        }
        setSelectedId(id);
      });
    },
    [commit, screenToFlowPosition, setNodes, setEdges],
  );

  /* Même insertion que onDrop, mais pour un bloc DÉJÀ présent sur le
   * canevas qu'on fait glisser sur une liaison (2026-09-17). Ne s'applique
   * qu'à un bloc encore "libre" (aucune connexion). */
  const onNodeDragStop = useCallback(
    (_event: MouseEvent | TouchEvent, node: BlockNodeType) => {
      const descriptor = BLOCK_BY_TYPE[node.data.blockType];
      if (!descriptor || descriptor.ins === 0 || descriptor.outs === 0) return;

      const alreadyWired = edgesRef.current.some((e) => e.source === node.id || e.target === node.id);
      if (alreadyWired) return;

      const w = node.measured?.width ?? NODE_FALLBACK_WIDTH;
      const h = node.measured?.height ?? NODE_FALLBACK_HEIGHT;
      const center = { x: node.position.x + w / 2, y: node.position.y + h / 2 };
      const ip = findInsertPoint(center, nodesRef.current, edgesRef.current);
      if (!ip) return;

      const insertOutPort = descriptor.outPorts?.[0] ?? "out";
      commit(() => {
        const res = insertBlockAt(ip, nodesRef.current, edgesRef.current, node.id, insertOutPort);
        if (!res) return;
        setNodes(res.nodes);
        setEdges(res.edges);
      });
    },
    [commit, setNodes, setEdges],
  );

  /* Suppression d'un bloc -- demande utilisateur du 2026-09-16 : si le
   * bloc supprimé n'a qu'un seul prédécesseur et qu'un seul successeur (un
   * simple maillon de chaîne, pas un point de fan-out/jonction), on
   * reconnecte directement le bloc du dessus au bloc du dessous plutôt que
   * de laisser un trou. Dans le cas ambigu (plusieurs entrées/sorties), on
   * ne reconnecte rien automatiquement -- la sémantique ne serait pas
   * évidente pour l'utilisateur. */
  /* Pure -- pas de ref/setState ici -- pour pouvoir être repliée dans une
   * boucle (suppression multiple) sans lire un état React périmé entre
   * deux itérations, ce qui arriverait si chaque itération appelait
   * setNodes/setEdges séparément (nodesRef/edgesRef ne se resynchronisent
   * qu'après le rendu suivant, pas entre deux appels synchrones). */
  const removeNodeWithReconnect = useCallback(
    (currentNodes: BlockNodeType[], currentEdges: Edge[], id: string): { nodes: BlockNodeType[]; edges: Edge[] } => {
      const incoming = currentEdges.filter((e) => e.target === id);
      const outgoing = currentEdges.filter((e) => e.source === id);
      const nextNodes = currentNodes.filter((n) => n.id !== id);
      let nextEdges = currentEdges.filter((e) => e.source !== id && e.target !== id);
      /* Reconnexion (2026-11-06) : un seul côté multiple est accepté
       * (divergence : 1 entrée -> N sorties ; convergence : N entrées -> 1
       * sortie). Chaque prédécesseur est relié à chaque successeur. Le cas
       * N entrées ET N sorties reste sans reconnexion, car le résultat serait
       * ambigu. */
      if (incoming.length > 0 && outgoing.length > 0 && (incoming.length === 1 || outgoing.length === 1)) {
        for (const above of incoming) {
          for (const below of outgoing) {
            nextEdges = addEdge(
              {
                source: above.source,
                sourceHandle: above.sourceHandle ?? null,
                target: below.target,
                targetHandle: below.targetHandle ?? null,
              },
              nextEdges,
            );
          }
        }
      }
      return { nodes: nextNodes, edges: nextEdges };
    },
    [],
  );

  const deleteNode = useCallback(
    (id: string) => {
      commit(() => {
        const { nodes: n, edges: e } = removeNodeWithReconnect(nodesRef.current, edgesRef.current, id);
        setNodes(n);
        setEdges(e);
        setSelectedId((sel) => (sel === id ? null : sel));
      });
    },
    [commit, setNodes, setEdges, removeNodeWithReconnect],
  );

  const deleteEdge = useCallback(
    (id: string) => {
      commit(() => setEdges((es) => es.filter((e) => e.id !== id)));
    },
    [commit, setEdges],
  );

  const duplicateNode = useCallback(
    (id: string) => {
      commit(() => {
        const src = nodesRef.current.find((n) => n.id === id);
        if (!src) return;
        const newId = String(nextNodeId(nodesRef.current));
        const dup: BlockNodeType = {
          id: newId,
          type: "block",
          position: { x: src.position.x + 40, y: src.position.y + 40 },
          data: { blockType: src.data.blockType, params: { ...src.data.params } },
        };
        setNodes((ns) => [...ns, dup]);
        setSelectedId(newId);
      });
    },
    [commit, setNodes],
  );

  /* Supprime tous les nœuds sélectionnés (multi-sélection shift/ctrl-clic
   * comprise), pas seulement le premier -- corrigé le 2026-09-17 :
   * `selectedId` (un seul id, pour le panneau de propriétés) ne reflétait
   * jamais qu'un sélectionné parmi plusieurs, ni le bouton "✕" ni un
   * raccourci clavier (qui n'existait pas du tout) ne géraient la
   * suppression multiple malgré ce que ce README annonçait. Un seul
   * commit() pour tout le lot, pas un par nœud supprimé. */
  const deleteSelected = useCallback(() => {
    const ids = nodesRef.current.filter((n) => n.selected).map((n) => n.id);
    if (ids.length === 0) return;
    commit(() => {
      let working = { nodes: nodesRef.current, edges: edgesRef.current };
      for (const id of ids) {
        working = removeNodeWithReconnect(working.nodes, working.edges, id);
      }
      setNodes(working.nodes);
      setEdges(working.edges);
      setSelectedId((sel) => (sel && ids.includes(sel) ? null : sel));
    });
  }, [commit, setNodes, setEdges, removeNodeWithReconnect]);

  /* Raccourcis clavier globaux -- aucun n'existait avant (seuls les
   * boutons de la barre d'outils fonctionnaient) : Suppr/Retour arrière
   * pour la sélection (React Flow's own deleteKeyCode is explicitly
   * disabled below, `deleteKeyCode={null}`, so this listener is the only
   * thing that responds, always through deleteSelected's reconnect +
   * single-commit logic), Ctrl/Cmd+Z pour annuler, Ctrl/Cmd+Shift+Z ou
   * Ctrl/Cmd+Y pour rétablir. Ignorés si le focus est dans un champ de
   * saisie (propriétés, recherche palette, nom du fichier...) -- sinon un
   * champ perdrait son propre annuler/effacer natif du navigateur. */
  const handleAutoLayout = useCallback(() => {
    commit(() => {
      setNodes((ns) => autoLayout(ns, edgesRef.current));
    });
    setFitTick((n) => n + 1);
  }, [commit, setNodes]);

  const onNodeContextMenu = useCallback((event: React.MouseEvent, node: BlockNodeType) => {
    event.preventDefault();
    setSelectedId(node.id);
    setContextMenu({ nodeId: node.id, x: event.clientX, y: event.clientY });
  }, []);

  /* Tracks which (node, champ) is being actively edited so consecutive
   * keystrokes in the same field collapse into a single undo step
   * instead of one per keystroke -- only the value *before* the field was
   * first touched goes on the undo stack. Reset on selection change so
   * editing the same field again later starts a fresh group. */
  const activeEditRef = useRef<{ nodeId: string; key: string } | null>(null);
  useEffect(() => { activeEditRef.current = null; }, [selectedId]);

  const onParamChange = useCallback(
    (nodeId: string, key: string, value: string | number) => {
      const continuingEdit = activeEditRef.current?.nodeId === nodeId && activeEditRef.current?.key === key;
      if (!continuingEdit) {
        commit(() => {});
        activeEditRef.current = { nodeId, key };
      }
      /* Changer la compensation d'un Délai calculé (flash ou vanne) remet à zéro sa correction de Prise de vue
       * (2026-11-07) : une correction réglée pour une sortie ne vaut pas pour une autre. */
      const current = nodesRef.current.find((n) => n.id === nodeId);
      if (current?.data.blockType === "DELAY_CALC" && key === "flash" && current.data.params.flash !== value) {
        setTrims((tr) => {
          const next = { ...tr };
          delete next[nodeId];
          return next;
        });
        const index = uploadedNodesRef.current.findIndex((n) => String(n.id) === nodeId);
        if (index >= 0 && transportRef.current?.connected) {
          void transportRef.current.sendFrame(setTrimFrame(index, 0));
        }
      }
      /* Changer le canal d'un Déclencheur flash reprend son réglage (flash,
       * puissance) depuis la table du programme (2026-11-06). */
      const isFlashTrigger = nodesRef.current.find((n) => n.id === nodeId)?.data.blockType === "FLASH_TRIGGER";
      const fromTable = key === "channel" && isFlashTrigger ? flashParamsFor(String(value), flashTableRef.current) : {};
      /* Choisir une prise reprend son adresse dans la liste (2026-11-13). */
      const isSmartPlug = current?.data.blockType === "SMART_PLUG";
      const fromPlug: Record<string, string> = key === "plug" && isSmartPlug ? { address: plugAddressFor(plugsRef.current, String(value)) ?? "" } : {};
      setNodes((ns) =>
        ns.map((n) =>
          n.id === nodeId ? { ...n, data: { ...n.data, params: { ...n.data.params, [key]: value, ...fromTable, ...fromPlug } } } : n,
        ),
      );
    },
    [commit, setNodes],
  );

  /* Nom et couleur de repérage d'un bloc (présentation seulement, jamais
   * envoyés au firmware dans les params). */
  const onUiChange = useCallback(
    (nodeId: string, patch: ProgramNodeUi) => {
      /* Une frappe dans le nom = une seule entrée d'annulation (même logique
       * que onParamChange), pas une par caractère. */
      const key = `ui:${Object.keys(patch).join(",")}`;
      const continuingEdit = activeEditRef.current?.nodeId === nodeId && activeEditRef.current?.key === key;
      if (!continuingEdit) {
        commit(() => {});
        activeEditRef.current = { nodeId, key };
      }
      setNodes((ns) => {
        /* Couleur partagée (2026-11-12) : choisir une couleur sur un bloc la
         * donne à tous les blocs qui pilotent le même canal (Caméra ON et
         * Caméra OFF, par exemple). Le nom est partagé de la même façon (2026-11-13). */
        /* Une Prise connectée se regroupe par prise (2026-11-13) : ses blocs ON et OFF
         * pilotent la même prise, comme deux blocs qui pilotent le même canal. */
        const channelOf = (n: (typeof ns)[number]) => {
          const key = n.data.blockType === "SMART_PLUG" ? n.data.params?.plug : n.data.params?.channel;
          if (typeof key !== "string" || key === "") return undefined;
          return n.data.blockType === "SMART_PLUG" ? `prise:${key}` : key;
        };
        /* Nom sur le canevas partagé comme la couleur (2026-11-13) : nommer un bloc
         * nomme tous les blocs du même canal ou de la même prise. Seuls les champs
         * présents dans le changement sont recopiés (un changement de nom ne touche
         * pas la couleur des autres blocs). */
        const target = ns.find((n) => n.id === nodeId);
        const channel = target ? channelOf(target) : undefined;
        const shareable: ProgramNodeUi = {};
        if ("color" in patch) shareable.color = patch.color;
        if ("label" in patch) shareable.label = patch.label;
        const shareSome = Object.keys(shareable).length > 0 && channel !== undefined;
        return ns.map((n) => {
          const sameChannel = shareSome && channelOf(n) === channel;
          if (n.id !== nodeId && !sameChannel) return n;
          const applied = n.id === nodeId ? patch : shareable;
          return { ...n, data: { ...n.data, ui: { ...n.data.ui, ...applied } } };
        });
      });
    },
    [commit, setNodes],
  );

  /* Fenêtres d'enregistrement / d'ouverture du système (2026-11-06), comme
   * dans les programmes de bureau. Disponibles dans Chrome et Edge ; ailleurs,
   * on retombe sur le téléchargement et le sélecteur de fichier classiques. */
  type FilePickers = {
    showSaveFilePicker?: (o: object) => Promise<FileSystemFileHandle>;
    showOpenFilePicker?: (o: object) => Promise<FileSystemFileHandle[]>;
  };

  const handleExport = useCallback(async () => {
    const program = buildProgram(programName, nodesRef.current, edgesRef.current, flashTableRef.current, valveTableRef.current, plugsForProgram(plugsRef.current), servosRef.current);
    const json = JSON.stringify(program, null, 2);
    const markSaved = () =>
      setSavedSignature(contentSignature(programName, nodesRef.current, edgesRef.current, flashTableRef.current, valveTableRef.current, plugsRef.current));
    const pickers = window as unknown as FilePickers;
    if (pickers.showSaveFilePicker) {
      try {
        const handle = await pickers.showSaveFilePicker({ suggestedName: `${programName}.tfprog`, types: TFPROG_TYPES });
        const writable = await handle.createWritable();
        await writable.write(json);
        await writable.close();
        markSaved();
      } catch (err) {
        // Annulé par l'utilisateur : rien à faire.
        if ((err as Error).name !== "AbortError") throw err;
      }
      return;
    }
    const blob = new Blob([json], { type: "application/json" });
    const url = URL.createObjectURL(blob);
    const a = document.createElement("a");
    a.href = url;
    a.download = `${programName}.tfprog`;
    a.click();
    URL.revokeObjectURL(url);
    markSaved();
  }, [programName]);

  const fileInputRef = useRef<HTMLInputElement>(null);
  const firmwareInputRef = useRef<HTMLInputElement>(null);

  /* Mise à jour firmware par USB (2026-11-06, docs/04 §4.8) : logique et
   * superposition dans ui/useFirmwareUpdate.ts. */
  const firmware = useFirmwareUpdate({
    transportRef,
    inputRef: firmwareInputRef,
    connected: deviceState !== "disconnected",
    onDisconnected: () => {
      setDeviceState("disconnected");
      setDeviceMessage(null);
    },
  });

  const handleImport = useCallback(
    (file: File) => {
      const reader = new FileReader();
      reader.onload = () => {
        try {
          const program = JSON.parse(String(reader.result));
          const { nodes: n, edges: e } = programToFlow(program);
          const name = program.name ?? "programme";
          /* Prises du fichier : ajoutées à la liste locale si elles manquent (2026-11-13). */
          if (Array.isArray(program.plugs)) setPlugs((prev) => mergePlugsFromProgram(prev, program.plugs ?? []));
          mergeServosRef.current(parseServos(program.servos));
          const flashes = isFlashTable(program.flashes) ? program.flashes : {};
          const valves = isValveTable(program.valves) ? program.valves : {};
          commit(() => {
            setNodes(n);
            setEdges(e);
            setProgramName(name);
            setSelectedId(null);
          });
          setFlashTable(flashes);
          setValveTable(valves);
          setSavedSignature(contentSignature(name, n, e, flashes, valves, program.plugs ?? []));
          setFitTick((k) => k + 1); /* programme ouvert : on le montre en entier */
        } catch {
          void showMessage(t("error.import_failed"));
        }
      };
      reader.readAsText(file);
    },
    [commit, setNodes, setEdges],
  );

  /* Après la connexion : chaque prise de la liste est interrogée, et le résultat va au
   * journal (2026-11-13). Lecture seule : aucune prise n'est commandée. */
  const pingPlugs = useCallback(async (transport: SerialTransport) => {
    for (const plug of plugsRef.current) {
      if (!plugAddressOk(plug.address)) continue;
      try {
        const reply = await transport.sendFrame(pingPlugFrame(plug.address), PLUG_TIMEOUT_MS);
        /* Refusée pendant une séquence (firmware 0.3.16) : la prise n'a pas été testée. */
        if (!reply.ok) continue;
        const answered = reply.answered === true;
        setLogEvents((ev) => [...ev, { tick: 0, kind: "plug_ping", channel: plug.name, value: answered ? 1 : 0 }]);
      } catch {
        setLogEvents((ev) => [...ev, { tick: 0, kind: "plug_ping", channel: plug.name, value: 0 }]);
      }
    }
  }, []);

  /* Lit la classe de chaque bloc du programme chargé (GET_PLAN, lecture seule).
   * `nodes` est le programme que la carte vient de recevoir : l'index de la réponse
   * désigne la position du bloc dans ce tableau. Un firmware sans GET_PLAN, ou une
   * erreur, laisse simplement le canevas sans pastille. */
  const loadPlan = useCallback(async (transport: SerialTransport, programNodes: ProgramFile["nodes"]) => {
    try {
      const reply = await transport.sendFrame(getPlanFrame());
      if (!reply.ok || !Array.isArray(reply.plan)) {
        setPlanByNodeId({});
        return;
      }
      const next: Record<string, { klass: string; offsetUs: number; armable: boolean }> = {};
      for (const entry of reply.plan as Array<Record<string, unknown>>) {
        const index = typeof entry.node === "number" ? entry.node : -1;
        const id = programNodes[index]?.id;
        if (id === undefined || typeof entry.class !== "string" || entry.class === "none") continue;
        next[String(id)] = {
          klass: entry.class,
          offsetUs: typeof entry.offset_us === "number" ? entry.offset_us : 0,
          armable: entry.armable === true,
        };
      }
      setPlanByNodeId(next);
    } catch {
      setPlanByNodeId({});
    }
  }, []);

  /* Après la connexion : compare le programme de l'écran à celui de la carte
   * (2026-11-13). Ne remplace rien : l'écran garde ce qu'il montre, et le
   * message dit si les deux sont identiques ou non. */
  const checkBoardProgram = useCallback(async (transport: SerialTransport) => {
    try {
      const reply = await transport.sendFrame(downloadProgramFrame());
      if (!reply.ok || !isValidProgramFile(reply.program)) {
        setSyncedProgramJson(null);
        setDeviceMessage(t("sync.board_empty"));
        return;
      }
      /* Les numéros de bloc du journal (node_exec, plug) désignent le programme que la
       * carte exécute, pas celui de l'écran : on retient donc le sien, même s'il diffère. */
      uploadedNodesRef.current = reply.program.nodes;
      setUploadedNodes(reply.program.nodes);
      await loadPlan(transport, reply.program.nodes);
      const screen = buildProgram("", nodesRef.current, edgesRef.current, flashTableRef.current, valveTableRef.current);
      if (programFingerprint(reply.program) === programFingerprint(screen)) {
        setSyncedProgramJson(
          programSignature(programNameRef.current, nodesRef.current, edgesRef.current, flashTableRef.current, valveTableRef.current, plugsRef.current),
        );
        setDeviceMessage(null);
      } else {
        setSyncedProgramJson(null);
        setDeviceMessage(t("sync.differs"));
      }
    } catch {
      setSyncedProgramJson(null);
    }
  }, [loadPlan]);

  const handleConnect = useCallback(async (options?: { granted?: boolean }) => {
    /* Reconnexion automatique (options.granted) : silencieuse, sans message d'erreur. */
    if (!isWebSerialSupported()) {
      if (!options?.granted) setDeviceMessage(t("error.web_serial_unsupported"));
      return;
    }
    setDeviceState("connecting");
    setDeviceMessage(null);
    setEngineState(null); /* clear any stale state left over from a previous connection */
    previousEngineStateRef.current = null;
    setLogEvents([]);
    setExecutedNodeIds(new Set());
    setSyncedProgramJson(null); /* unknown until this connection's own Envoyer/Télécharger */
    try {
      const transport = transportRef.current ?? new SerialTransport();
      transportRef.current = transport;
      const opened = await transport.connect({ granted: options?.granted });
      if (!opened) {
        setDeviceState("disconnected");
        return;
      }

      const connectReply = await transport.sendFrame(connectFrame());
      if (!connectReply.ok) {
        throw new Error(String(connectReply.error ?? "CONNECT"));
      }
      /* docs/04-protocole-communication.md §4.5: check protocol_version
       * before anything else -- refuse rather than risk UPLOAD_PROGRAM
       * against firmware that might not understand this program format. */
      const infoReply = await transport.sendFrame(getInfoFrame());
      setFirmwareVersion(infoReply.ok ? String(infoReply.firmware_version ?? "?") : null);
      const remoteVersion = infoReply.ok ? Number(infoReply.protocol_version) : NaN;
      if (!infoReply.ok || remoteVersion !== EXPECTED_PROTOCOL_VERSION) {
        await transport.disconnect();
        setDeviceState("disconnected");
        setDeviceMessage(
          t("error.protocol_incompatible", {
            remote: infoReply.ok ? String(remoteVersion) : "?",
            expected: String(EXPECTED_PROTOCOL_VERSION),
          }),
        );
        return;
      }
      setDeviceState("connected");
      saveJSON("autoReconnect", true);
      void checkBoardProgram(transport);
      void pingPlugs(transport);
    } catch (err) {
      /* Release the port on ANY failure here (requestPort, open,
       * CONNECT/GET_INFO timeout...), not just the version-mismatch
       * branch above -- otherwise the next "Connecter" click reuses a
       * transport whose port is still open and fails immediately with
       * "The port is already open.", which looks like the button no
       * longer does anything at all. */
      await transportRef.current?.disconnect().catch(() => {});
      setDeviceState("disconnected");
      setDeviceMessage(t("error.connect_failed", { message: err instanceof Error ? err.message : String(err) }));
    }
  }, [checkBoardProgram, pingPlugs]);

  /* Au démarrage : reconnexion au port déjà autorisé, si la session précédente était connectée. */
  useEffect(() => {
    if (loadJSON<boolean>("autoReconnect") !== true) return;
    const id = window.setTimeout(() => void handleConnect({ granted: true }), 0);
    return () => window.clearTimeout(id);
  }, [handleConnect]);

  const handleDisconnect = useCallback(async () => {
    saveJSON("autoReconnect", false);
    await transportRef.current?.disconnect();
    setFirmwareVersion(null);
    setPlanByNodeId({});
    setDeviceState("disconnected");
    setDeviceMessage(null);
  }, []);

  /* Renvoie true si le contrôleur a accepté le programme. */
  const handleSendProgram = useCallback(async (): Promise<boolean> => {
    const transport = transportRef.current;
    if (!transport?.connected) return false;
    /* Un envoi efface sur le contrôleur toute correction de Prise de vue :
     * demander d'abord si certaines ne sont pas gardées. */
    const unsaved = Object.values(trimsRef.current).some((s) => pendingTrim(s) !== 0);
    if (unsaved && !(await askConfirm(t("shoot.confirm_send")))) return false;
    setDeviceState("busy");
    setDeviceMessage(null);
    try {
      const program = buildProgram(programName, nodesRef.current, edgesRef.current, flashTableRef.current, valveTableRef.current, plugsForProgram(plugsRef.current), servosRef.current);
      const reply = await transport.sendFrame(uploadProgramFrame(program));
      if (reply.ok) {
        uploadedNodesRef.current = program.nodes;
        setUploadedNodes(program.nodes);
        void loadPlan(transport, program.nodes);
        setTrims({});
        setSyncedProgramJson(programSignature(programName, nodesRef.current, edgesRef.current, flashTableRef.current, valveTableRef.current, plugsRef.current));
        setCompileErrorNodeId(null);
      } else if (typeof reply.node_index === "number") {
        /* node_index is the compiled IR index -- the same order as
         * program.nodes (flowToProgram preserves array order 1:1,
         * relied on already by GET_LOG's node_exec mapping). */
        const badNodeId = program.nodes[reply.node_index]?.id;
        setCompileErrorNodeId(badNodeId !== undefined ? String(badNodeId) : null);
        setCompileErrorProgramJson(programSignature(programName, nodesRef.current, edgesRef.current, flashTableRef.current, valveTableRef.current, plugsRef.current));
      }
      setDeviceMessage(reply.ok ? t("device.upload_ok") : refusal(reply.error));
      return reply.ok;
    } catch (err) {
      setDeviceMessage(t("error.send_failed", { message: err instanceof Error ? err.message : String(err) }));
      return false;
    } finally {
      setDeviceState("connected");
    }
  }, [programName, loadPlan]);

  const handleDownloadProgram = useCallback(async () => {
    const transport = transportRef.current;
    if (!transport?.connected) return;
    setDeviceState("busy");
    setDeviceMessage(null);
    try {
      const reply = await transport.sendFrame(downloadProgramFrame());
      if (reply.ok && isValidProgramFile(reply.program)) {
        const program = reply.program;
        /* Téléchargement : les blocs sont mis en disposition Ranger (2026-11-07). */
        const converted = programToFlow(program);
        const e = converted.edges;
        const n = autoLayout(converted.nodes, e);
        const name = program.name ?? "programme";
        commit(() => {
          setNodes(n);
          setEdges(e);
          setProgramName(name);
          setSelectedId(null);
        });
        uploadedNodesRef.current = program.nodes;
        setUploadedNodes(program.nodes);
        void loadPlan(transport, program.nodes);
        if (Array.isArray(program.plugs)) setPlugs((prev) => mergePlugsFromProgram(prev, program.plugs ?? []));
        mergeServosRef.current(parseServos(program.servos));
        const flashes =isFlashTable(program.flashes) ? program.flashes : {};
        const valves = isValveTable(program.valves) ? program.valves : {};
        setFlashTable(flashes);
        setValveTable(valves);
        setTrims({});
        /* Same shape as currentProgramJson will settle to once nodes/edges/
         * programName above actually commit, so the button reads "synced"
         * immediately rather than flashing red for one render. */
        setSyncedProgramJson(programSignature(name, n, e, flashes, valves, program.plugs ?? []));
        setDeviceMessage(t("device.download_ok"));
      } else {
        setDeviceMessage(refusal(reply.error));
      }
    } catch (err) {
      setDeviceMessage(t("error.send_failed", { message: err instanceof Error ? err.message : String(err) }));
    } finally {
      setDeviceState("connected");
    }
  }, [commit, setNodes, setEdges, loadPlan]);

  const handleStartDevice = useCallback(async () => {
    const transport = transportRef.current;
    if (!transport?.connected) return;
    setDeviceState("busy");
    setDeviceMessage(null);
    try {
      const reply = await transport.sendFrame(startFrame());
      if (reply.ok) {
        setExecutedNodeIds(new Set()); /* fresh run -- clear the previous run's trace */
      }
      setDeviceMessage(reply.ok ? t("device.start_ok") : refusal(reply.error));
    } catch (err) {
      setDeviceMessage(t("error.send_failed", { message: err instanceof Error ? err.message : String(err) }));
    } finally {
      setDeviceState("connected");
    }
  }, []);

  /* Envoyer puis démarrer (2026-11-12) : le geste répété à chaque essai
   * pendant un réglage. Rien ne démarre si l'envoi est refusé. */
  const handleSendAndStart = useCallback(async () => {
    if (await handleSendProgram()) await handleStartDevice();
  }, [handleSendProgram, handleStartDevice]);

  const handleStopDevice = useCallback(async () => {
    const transport = transportRef.current;
    if (!transport?.connected) return;
    setDeviceState("busy");
    setDeviceMessage(null);
    try {
      const reply = await transport.sendFrame(stopFrame());
      setDeviceMessage(reply.ok ? t("device.stop_ok") : refusal(reply.error));
    } catch (err) {
      setDeviceMessage(t("error.send_failed", { message: err instanceof Error ? err.message : String(err) }));
    } finally {
      setDeviceState("connected");
    }
  }, []);

  const handlePauseDevice = useCallback(async () => {
    const transport = transportRef.current;
    if (!transport?.connected) return;
    setDeviceState("busy");
    setDeviceMessage(null);
    try {
      const reply = await transport.sendFrame(pauseFrame());
      setDeviceMessage(reply.ok ? t("device.pause_ok") : refusal(reply.error));
    } catch (err) {
      setDeviceMessage(t("error.send_failed", { message: err instanceof Error ? err.message : String(err) }));
    } finally {
      setDeviceState("connected");
    }
  }, []);

  const handleResumeDevice = useCallback(async () => {
    const transport = transportRef.current;
    if (!transport?.connected) return;
    setDeviceState("busy");
    setDeviceMessage(null);
    try {
      const reply = await transport.sendFrame(resumeFrame());
      setDeviceMessage(reply.ok ? t("device.resume_ok") : refusal(reply.error));
    } catch (err) {
      setDeviceMessage(t("error.send_failed", { message: err instanceof Error ? err.message : String(err) }));
    } finally {
      setDeviceState("connected");
    }
  }, []);

  /* Flashs et Prise de vue (2026-11-02). Une bibliothèque modifiée
   * (étalonnage, import, correction gardée) remet à jour le retard de
   * chaque sortie de la table qui utilise ce flash. */
  const handleLibraryChange = useCallback((lib: FlashProfile[]) => {
    setFlashLibrary(lib);
    setFlashTable((table) => {
      const next: FlashTable = { ...table };
      for (const [out, entry] of Object.entries(table)) {
        const prof = lib.find((p) => p.id === entry.profileId);
        const lat = prof ? latencyFor(prof, entry.power) : null;
        if (!prof) delete next[out]; /* flash supprimé de la bibliothèque (2026-11-06) */
        else if (lat) next[out] = { ...entry, name: prof.name, latencyUs: lat.latencyUs, estimated: lat.estimated };
      }
      return next;
    });
  }, []);

  const uploadedIndexOf = useCallback(
    (nodeId: string) => uploadedNodesRef.current.findIndex((n) => String(n.id) === nodeId),
    [],
  );

  /** « Garder » une correction de Prise de vue : dans le programme (durée
   * du Délai, ou correction du Délai calculé : plus tard = moins de
   * correction), ou dans la bibliothèque pour le retard du flash compensé.
   * La correction reste appliquée sur le contrôleur ; elle est marquée
   * gardée, et le programme modifié est à renvoyer. */
  const handleKeepTrim = useCallback(
    (nodeId: string, target: KeepTarget, amount: number) => {
      const node = nodesRef.current.find((n) => n.id === nodeId);
      if (!node) return;
      const p = node.data.params;
      if (target === "program") {
        /* Délai, ou durée d'impulsion d'une sortie en impulsion (2026-11-07) : même réglage, dans son unité. */
        const pulseOutput =
          ["VALVE", "DIGITAL_OUTPUT", "FLASH_TRIGGER", "CAMERA_TRIGGER"].includes(node.data.blockType) && p.state === "pulse";
        if (node.data.blockType === "DELAY" || pulseOutput) {
          const mult = p.unit === "s" ? 1e6 : p.unit === "ms" ? 1e3 : 1;
          const us = Math.max(0, Math.round(Number(p.duration) * mult + amount));
          onParamChange(nodeId, "duration", us / mult);
        } else {
          onParamChange(nodeId, "correction", Number(p.correction ?? 0) - amount);
        }
      } else if (String(p.flash ?? "").startsWith("Vanne")) {
        /* Électrovanne (2026-11-07) : garder la correction change le temps d'ouverture du modèle et de la sortie. */
        const out = String(p.flash);
        const entry = valveTableRef.current[out];
        if (!entry) return;
        const openMs = Math.max(0, entry.openMs - amount / 1000);
        handleValveLibraryChange(valveLibrary.map((v) => (v.id === entry.profileId ? { ...v, openMs } : v)));
      } else {
        const entry = flashTableRef.current[String(p.flash ?? "none")];
        if (!entry) return;
        const latency = Math.max(0, entry.latencyUs - amount);
        const prof = flashLibrary.find((x) => x.id === entry.profileId);
        const old = prof?.calibrations.find((c) => c.power === entry.power);
        const { lib } = withCalibration(flashLibrary, prof ? prof.id : null, entry.name, {
          power: entry.power,
          latencyUs: latency,
          minUs: old?.minUs ?? latency,
          maxUs: old?.maxUs ?? latency,
          shots: old?.shots ?? 0,
          date: new Date().toISOString(),
        });
        handleLibraryChange(lib);
        setFlashTable((table) => ({ ...table, [String(p.flash)]: { ...entry, latencyUs: latency, estimated: false } }));
      }
      setTrims((tr) => {
        const st = tr[nodeId];
        return st ? { ...tr, [nodeId]: { ...st, kept: st.kept + amount } } : tr;
      });
    },
    [onParamChange, flashLibrary, handleLibraryChange, valveLibrary, handleValveLibraryChange],
  );

  /** Texte du Journal pour une mesure de Chronomètre ou un Délai calculé,
   * résolu contre le programme envoyé (comme node_exec). */
  const describeLogEvent = useCallback((e: LogEvent): string | null => {
    if (e.kind === "plug_fail") {
      /* Commande de prise non acquittée pendant la séquence (2026-11-13). */
      return t("log.plug_fail", { address: e.address ?? "?" });
    }
    if (e.kind === "plug_ping") {
      return t(e.value === 1 ? "log.plug_ping_ok" : "log.plug_ping_no", { plug: e.channel ?? "?" });
    }
    if (e.kind === "valve_refused") {
      return t("log.valve_refused", { channel: e.channel ?? "?", max: e.value ?? "?" });
    }
    if (e.node_index === undefined) return null;
    const node = uploadedNodesRef.current[e.node_index];
    const value = e.value ?? 0;
    if (e.kind === "measure") {
      if (value === 0) return t("log.measure_timeout", { id: node?.id ?? "?" });
      const distance = Number(node?.params.distance ?? 0);
      const speed = distance > 0 ? t("log.speed", { mm: distance, speed: ((distance / value) * 1000).toFixed(2) }) : "";
      return t("log.measure", { id: node?.id ?? "?", us: value }) + speed;
    }
    if (e.kind === "delay_calc") return t("log.delay_calc", { id: node?.id ?? "?", us: value });
    if (e.kind === "node_exec") return t("log.node_exec", { id: node?.id ?? "?", type: node?.ui?.label?.trim() || node?.type || "?" });
    if (e.kind === "plug") {
      const plug = typeof node?.params.plug === "string" && node.params.plug.trim() ? node.params.plug.trim() : "?";
      return t("log.plug", { id: node?.id ?? "?", plug, state: value !== 0 ? t("log.plug_on") : t("log.plug_off") });
    }
    return null;
  }, []);

  /** Blocs DELAY du programme envoyé, indexés comme node_exec (uploadedNodesRef),
   * pour tracer leur attente dans le chronogramme. */
  const delayTable = useMemo(() => {
    const table = new Map<number, DelayInfo>();
    uploadedNodes.forEach((node, index) => {
      if (node.type !== "DELAY") return;
      const durationUs = durationMicros(node.params);
      if (durationUs === null) return;
      /* Nom donné par l'utilisateur au bloc en priorité, sinon « Délai #id ». */
      const label = node.ui?.label?.trim() || t("chrono.delay_row", { id: node.id });
      table.set(index, { label, durationUs, color: blockColorHex(node.ui?.color) });
    });
    return table;
  }, [uploadedNodes]);

  /* Prises connectées du programme envoyé, indexées comme node_exec/plug (2026-11-13).
   * Ligne du chronogramme : le nom de la prise, sinon « Prise connectée #id ». */
  const plugTable = useMemo(() => {
    const table = new Map<number, PlugInfo>();
    uploadedNodes.forEach((node, index) => {
      if (node.type !== "SMART_PLUG") return;
      const named = typeof node.params.plug === "string" ? node.params.plug.trim() : "";
      const label = named || t("chrono.plug_row", { id: node.id });
      table.set(index, { label, color: blockColorHex(node.ui?.color) });
    });
    return table;
  }, [uploadedNodes]);

  /* Couleur par canal : tous les blocs qui pilotent un même canal prennent la
   * couleur choisie sur l'un d'eux (2026-11-12). Le premier bloc coloré gagne. */
  const channelColors = useMemo(() => {
    const colors = new Map<string, string>();
    for (const node of uploadedNodes) {
      const channel = node.params.channel;
      const hex = blockColorHex(node.ui?.color);
      if (typeof channel === "string" && hex && !colors.has(channel)) colors.set(channel, hex);
    }
    return colors;
  }, [uploadedNodes]);

  const unsavedTrims = Object.values(trims).some((st) => pendingTrim(st) !== 0);

  const sendFrameToDevice = useCallback((frame: Uint8Array) => {
    if (!transportRef.current) return Promise.reject(new Error("Non connecté."));
    return transportRef.current.sendFrame(frame);
  }, []);

  /** Recalculé à chaque frappe/déplacement -- même travail que fait déjà
   * handleSendProgram juste avant d'envoyer, juste pour comparer plutôt
   * qu'expédier. Un canevas de taille réaliste (quelques dizaines de
   * blocs) rend ça négligeable ; à revoir si ça devient un vrai graphe
   * énorme. */
  const currentProgramJson = useMemo(
    () => programSignature(programName, nodes, edges, flashTable, valveTable, plugs),
    [programName, nodes, edges, flashTable, valveTable, plugs],
  );
  const programDirty = syncedProgramJson === null || currentProgramJson !== syncedProgramJson;
  /* Taille du programme telle que le firmware la vérifiera à l'envoi
   * (octets et tokens, voir model/programSize.ts). */
  const programSize = useMemo(
    () => measureProgram(buildProgram(programName, nodes, edges, flashTable, valveTable)),
    [programName, nodes, edges, flashTable, valveTable],
  );
  const programSizeLevel = sizeLevel(programSize);

  const incomingCounts = useMemo(() => {
    const m: Record<string, number> = {};
    edges.forEach((e) => {
      m[e.target] = (m[e.target] ?? 0) + 1;
    });
    return m;
  }, [edges]);

  /* Types de bloc présents sur le canevas (2026-09-22) -- sert à griser
   * les blocs `singleton` (START) dans la Palette une fois qu'un
   * exemplaire existe déjà. */
  const presentBlockTypes = useMemo(
    () => new Set(nodes.map((n) => n.data.blockType)),
    [nodes],
  );

  const validation = useMemo(() => validateGraph(nodes, edges), [nodes, edges]);

  /* Le surlignage d'erreur de compilation n'est pertinent que tant que
   * le canevas n'a pas changé depuis l'envoi refusé -- dérivé ici plutôt
   * qu'effacé par un effet séparé (pas de re-render en cascade). */
  const activeCompileErrorNodeId =
    compileErrorProgramJson === currentProgramJson ? compileErrorNodeId : null;

  const displayNodes = useMemo(
    () =>
      nodes.map((n) => ({
        ...n,
        data: {
          ...n.data,
          incomingCount: incomingCounts[n.id] ?? 0,
          onAddBranch: handleAddBranch,
          onAddBranchMenu: (sourceId: string, port: string, x: number, y: number) =>
            setAddBranchMenu({ sourceId, port, x, y }),
          unreachable: validation.unreachable.has(n.id),
          illegalCycle: validation.illegalCycle.has(n.id),
          executed: executedNodeIds.has(n.id),
          planClass: showPlanBadges ? planByNodeId[n.id]?.klass : undefined,
          planOffsetUs: showPlanBadges ? planByNodeId[n.id]?.offsetUs : undefined,
          planArmable: showPlanBadges ? planByNodeId[n.id]?.armable : undefined,
          valueSourceUnreachable: validation.valueSourceUnreachable.has(n.id),
          compileError: activeCompileErrorNodeId === n.id,
        },
      })),
    [nodes, incomingCounts, handleAddBranch, validation, executedNodeIds, planByNodeId, showPlanBadges, activeCompileErrorNodeId],
  );

  const displayEdges = useMemo(
    () => edges.map((e) => ({ ...e, type: "block" as const, data: { onDelete: deleteEdge } })),
    [edges, deleteEdge],
  );

  /* Couleur/texte de la pastille : reflète l'état moteur réel une fois
   * connecté (RUNNING/PAUSED/ERROR), pas seulement "connecté" -- sans ça
   * rien n'indiquait qu'une séquence tournait encore après START. */
  const pillState =
    deviceState !== "connected"
      ? deviceState
      : engineState === "RUNNING"
        ? waitingInput
          ? "waiting"
          : "running"
        : engineState === "PAUSED"
          ? "paused"
          : engineState === "ERROR"
            ? "error"
            : "connected";

  const selectedNode = nodes.find((n) => n.id === selectedId) ?? null;
  const contextMenuNode = contextMenu ? nodes.find((n) => n.id === contextMenu.nodeId) ?? null : null;
  const contextMenuDescriptor = contextMenuNode ? BLOCK_BY_TYPE[contextMenuNode.data.blockType] : null;

  /* Actions partagées par la barre d'outils et la barre de menus (2026-11-06). */
  const openProgram = async () => {
    const pickers = window as unknown as FilePickers;
    if (!pickers.showOpenFilePicker) {
      fileInputRef.current?.click();
      return;
    }
    try {
      const [handle] = await pickers.showOpenFilePicker({ multiple: false, types: TFPROG_TYPES });
      handleImport(await handle.getFile());
    } catch (err) {
      if ((err as Error).name !== "AbortError") throw err;
    }
  };

  /* Programme type fourni avec l'éditeur (public/examples) : chargé comme un fichier ouvert. */
  const openExample = async (file: string) => {
    if (!(await askConfirm(t("action.clear_confirm")))) return;
    try {
      const res = await fetch(`${import.meta.env.BASE_URL}examples/${file}.tfprog`);
      if (!res.ok) return;
      handleImport(new File([await res.text()], `${file}.tfprog`, { type: "application/json" }));
    } catch {
      /* hors ligne ou fichier absent : rien ne change */
    }
  };

  const newProgram = async () => {
    if (!(await askConfirm(t("action.clear_confirm")))) return;
    const fresh = newProgramGraph();
    commit(() => {
      setNodes(fresh.nodes);
      setEdges(fresh.edges);
      setSelectedId(null);
    });
  };

  /* Bouton « Enregistrer » d'un Déclencheur flash : recopie le choix dans la table des flashs du programme (2026-11-06). */
  const saveFlashOutput = useCallback((output: string, assignment: FlashAssignment | null) => {
    setFlashTable((table) => {
      const next = { ...table };
      if (assignment) next[output] = assignment;
      else delete next[output];
      return next;
    });
  }, []);

  /* Retard saisi pour une puissance d'un flash : enregistré comme une mesure saisie à la main (2026-11-07). */
  const saveFlashCalibration = useCallback(
    (profileId: string, power: string, latencyUs: number) => {
      const prof = flashLibrary.find((p) => p.id === profileId);
      if (!prof) return;
      const { lib } = withCalibration(flashLibrary, prof.id, prof.name, {
        power,
        latencyUs,
        minUs: latencyUs,
        maxUs: latencyUs,
        shots: 0,
        date: new Date().toISOString(),
        manual: true,
      });
      handleLibraryChange(lib);
    },
    [flashLibrary, handleLibraryChange],
  );

  const menuActions: AppMenuActions = {
    newProgram: () => void newProgram(),
    openExample: (file: string) => void openExample(file),
    openCarnet: () => setCarnetOpen(true),
    openDisplay: () => setEditorOpen(true),
    openEditorSettings: () => setEditorOpen(true),
    openWifi: () => setWifiOpen(true),
    openProgram: () => void openProgram(),
    save: () => void handleExport(),
    undo,
    redo,
    deleteSelected,
    hasSelection: selectedId !== null,
    openSettings: () => setSettingsOpen("visibility"),
    openBlockDefaults: () => setSettingsOpen("defaults"),
    openServoSettings: () => setSettingsOpen("servos"),
    openFlashes: () => setFlashOpen(true),
    openPlugs: () => setPlugOpen(true),
    openValves: () => setValveOpen(true),
    connected: deviceState !== "disconnected",
    firmwareBusy: firmware.progress !== null,
    requestFirmwareUpdate: () => firmware.requestUpdate(),
    connect: () => void handleConnect(),
    disconnect: () => void handleDisconnect(),
    firmwareVersion,
    appVersion: __APP_VERSION__,
  };

  useEditorShortcuts({
    deleteSelected,
    undo,
    redo,
    newProgram: () => void newProgram(),
    openProgram: () => void openProgram(),
    save: () => void handleExport(),
    openSettings: () => setSettingsOpen("visibility"),
    sendAndStart: () => {
      if (deviceState === "connected" && engineState === "IDLE") void handleSendAndStart();
    },
    stop: () => {
      if (deviceState === "connected") void handleStopDevice();
    },
  });

  return (
    <div className="app-shell">
      <AppMenuBar {...menuActions} />
      <AppDialogHost />
      <div className={`toolbar${toolbarIcons ? " icons" : ""}`}>
        <div className="brand">
          <img src="/logo.png" alt={t("app.title")} className="app-logo" />
        </div>
        <input
          className="filename-input mono"
          value={programName}
          onChange={(e) => setProgramName(e.target.value)}
        />
        {dirty && (
          <span className="dirty-dot" title={t("file.unsaved")} aria-label={t("file.unsaved")}>
            ●
          </span>
        )}
        <div className="tool-group">
          <button className="tool-btn" onClick={undo} title={t("action.undo")}>↶</button>
          <button className="tool-btn" onClick={redo} title={t("action.redo")}>↷</button>
          <button className="tool-btn" onClick={deleteSelected} disabled={!selectedId} title={t("action.delete")}>✕</button>
          <button className="tool-btn" onClick={handleAutoLayout} title={t("action.auto_layout")}>▤ {t("action.auto_layout")}</button>
          <button className="tool-btn" onClick={toggleTheme} title={t("theme.toggle")} aria-label={t("theme.toggle")}>◐</button>
        </div>
        <div className="spacer" />
        {nodes.length > MAX_PROGRAM_BLOCKS && (
          <div className="warning-pill danger" title={t("validation.too_many_blocks", { count: nodes.length, max: MAX_PROGRAM_BLOCKS })}>
            ⚠ {t("validation.too_many_blocks", { count: nodes.length, max: MAX_PROGRAM_BLOCKS })}
          </div>
        )}
        {!nodes.some((n) => n.data.blockType === "START") && (
          <div className="warning-pill danger">⚠ {t("validation.no_start")}</div>
        )}
        {!nodes.some((n) => n.data.blockType === "END") && (
          <div className="warning-pill">⚠ {t("validation.no_end")}</div>
        )}
        {validation.unreachable.size > 0 && (
          <div className="warning-pill" title={t("validation.unreachable", { count: validation.unreachable.size })}>
            ⚠ {t("validation.unreachable", { count: validation.unreachable.size })}
          </div>
        )}
        {engineState === "RUNNING" && waitingInput && (
          <div className="warning-pill danger">
            ⚠ {t("device.waiting_stop_hint")}{" "}
            <button className="tool-btn" onClick={handleStopDevice}>{t("action.stop")}</button>
          </div>
        )}
        {(lostEdges > 0 || logDropped > 0) && (
          <div className="warning-pill" title={t("device.lost_events_hint")}>
            ⚠ {t("device.lost_events", { edges: lostEdges, dropped: logDropped })}
          </div>
        )}
        {validation.durationOutOfRange.size > 0 && (
          <div className="warning-pill danger" title={t("validation.duration_out_of_range", { count: validation.durationOutOfRange.size })}>
            ⚠ {t("validation.duration_out_of_range", { count: validation.durationOutOfRange.size })}
          </div>
        )}
        {validation.loopCountInvalid.size > 0 && (
          <div className="warning-pill danger" title={t("validation.loop_count", { max: MAX_LOOP_COUNT })}>
            ⚠ {t("validation.loop_count", { max: MAX_LOOP_COUNT })}
          </div>
        )}
        {validation.shootMaxInvalid.size > 0 && (
          <div className="warning-pill danger" title={t("validation.shoot_max_min")}>
            ⚠ {t("validation.shoot_max_min")}
          </div>
        )}
        {validation.shootModePlug.size > 0 && (
          <div className="warning-pill" title={t("validation.shoot_mode_plug")}>
            ⚠ {t("validation.shoot_mode_plug")}
          </div>
        )}
        {validation.illegalCycle.size > 0 && (
          <div className="warning-pill danger" title={t("validation.illegal_cycle", { count: validation.illegalCycle.size })}>
            ⚠ {t("validation.illegal_cycle", { count: validation.illegalCycle.size })}
          </div>
        )}
        <input
          ref={fileInputRef}
          type="file"
          accept="application/json,.tfprog"
          style={{ display: "none" }}
          onChange={(e) => e.target.files?.[0] && handleImport(e.target.files[0])}
        />

        <div className="tool-group">
          <span
            className={`link-led link-led-${deviceState}`}
            role="status"
            aria-label={deviceState === "connected" ? t("device.status.connected") : deviceState === "busy" ? t("device.status.busy") : deviceState === "connecting" ? t("device.status.connecting") : t("device.status.disconnected")}
            title={deviceState === "connected" ? t("device.status.connected") : deviceState === "busy" ? t("device.status.busy") : deviceState === "connecting" ? t("device.status.connecting") : t("device.status.disconnected")}
          />
          {deviceState === "disconnected" ? (
            <button className="tool-btn plug-btn" onClick={() => void handleConnect()} title={t("action.connect")} aria-label={t("action.connect")}>
              <LinkIcon plugged={false} />
              <span className="lbl">{t("action.connect")}</span>
            </button>
          ) : (
            // Jamais désactivé, y compris pendant "connecting" -- sinon un
            // handshake qui reste bloqué (aucune réponse du port choisi)
            // n'aurait aucun moyen d'être annulé depuis l'interface.
            <button className="tool-btn plug-btn plugged" onClick={handleDisconnect} title={t("action.disconnect")} aria-label={t("action.disconnect")}>
              <LinkIcon plugged />
              <span className="lbl">{t("action.disconnect")}</span>
            </button>
          )}
          {firmware.progress !== null && <FirmwareOverlay percent={firmware.progress} />}
          <input
            ref={firmwareInputRef}
            type="file"
            accept=".bin,application/octet-stream"
            style={{ display: "none" }}
            onChange={(e) => {
              const f = e.target.files?.[0];
              e.target.value = "";
              if (f) void firmware.handleFile(f);
            }}
          />
          <span
            className={`size-meter ${programSizeLevel}`}
            title={t("size.hint", {
              bytes: programSize.bytes,
              maxBytes: FW_MAX_PROGRAM_BYTES,
              tokens: programSize.tokens,
              maxTokens: FW_MAX_PROGRAM_TOKENS,
            })}
          >
            <span className="size-meter-bar">
              <span
                className="size-meter-fill"
                style={{
                  width: `${Math.min(100, Math.max(programSize.bytes / FW_MAX_PROGRAM_BYTES, programSize.tokens / FW_MAX_PROGRAM_TOKENS) * 100)}%`,
                }}
              />
            </span>
            <span className="mono">
              {(programSize.bytes / 1024).toFixed(1)}/{FW_MAX_PROGRAM_BYTES / 1024} ko · {programSize.tokens}/{FW_MAX_PROGRAM_TOKENS} tok
            </span>
          </span>
          <button
            className={`tool-btn ${programDirty ? "dirty" : "synced"}`}
            onClick={handleSendProgram}
            disabled={deviceState !== "connected"}
            title={programDirty ? t("action.send_dirty_hint") : t("action.send_synced_hint")}
            aria-label={t("action.send")}
          >
            ⇪<span className="lbl">{t("action.send")}</span>
          </button>
          <button
            className="tool-btn"
            onClick={handleSendAndStart}
            disabled={deviceState !== "connected" || engineState !== "IDLE"}
            title={t("action.send_start_hint")}
            aria-label={t("action.send_start")}
          >
            ⇪▶<span className="lbl">{t("action.send_start")}</span>
          </button>
          <button
            className="tool-btn"
            onClick={handleDownloadProgram}
            disabled={deviceState !== "connected"}
            title={t("action.download")}
            aria-label={t("action.download")}
          >
            ⇩<span className="lbl">{t("action.download")}</span>
          </button>
          <button
            className="tool-btn"
            onClick={handleStartDevice}
            disabled={deviceState !== "connected" || engineState !== "IDLE"}
            title={t("action.start")}
          >
            ▶
          </button>
          {engineState === "PAUSED" ? (
            <button
              className="tool-btn"
              onClick={handleResumeDevice}
              disabled={deviceState !== "connected"}
              title={t("action.resume")}
              aria-label={t("action.resume")}
            >
              ⏵<span className="lbl">{t("action.resume")}</span>
            </button>
          ) : (
            <button
              className="tool-btn"
              onClick={handlePauseDevice}
              disabled={deviceState !== "connected" || engineState !== "RUNNING"}
              title={t("action.pause")}
              aria-label={t("action.pause")}
            >
              ⏸<span className="lbl">{t("action.pause")}</span>
            </button>
          )}
          <button
            className="tool-btn"
            onClick={handleStopDevice}
            disabled={deviceState !== "connected"}
            title={t("action.stop")}
          >
            ■<span className="lbl">{t("action.stop")}</span>
          </button>
          <span className="device-status-pill" data-state={pillState}>
            {deviceMessage ?? (pillState === "error" && faultKey ? t(faultKey) : t(`device.status.${pillState}`))}
          </span>
        </div>
        {unsavedTrims && (
          <div className="warning-pill" title={t("shoot.unsaved_hint")}>± {t("shoot.unsaved")}</div>
        )}
      </div>

      <div className="main-row">
        <Palette hiddenBlocks={hiddenBlocks} presentTypes={presentBlockTypes} />

        <div className="canvas-col">
        <div className="canvas-wrap" ref={wrapperRef} onDrop={onDrop} onDragOver={(e) => e.preventDefault()}>
          <ReactFlow
            nodes={displayNodes}
            edges={displayEdges}
            onNodesChange={onNodesChange}
            onEdgesChange={onEdgesChange}
            onConnect={onConnect}
            isValidConnection={isValidConnection}
            nodeTypes={nodeTypes}
            edgeTypes={edgeTypes}
            onNodeContextMenu={onNodeContextMenu}
            onNodeDragStop={onNodeDragStop}
            onPaneClick={() => setContextMenu(null)}
            onSelectionChange={({ nodes: sel }) => setSelectedId(sel[0]?.id ?? null)}
            multiSelectionKeyCode={["Shift", "Control", "Meta"]}
            selectionKeyCode={["Shift", "Control", "Meta"]}
            deleteKeyCode={null}
            /* Molette = défilement du canevas (haut/bas, Maj pour gauche/droite) ;
             * Ctrl (Cmd sur Mac) + molette = zoom. */
            panOnScroll
            zoomOnScroll={false}
            fitView
            fitViewOptions={{ padding: 0.2, maxZoom: 1 }}
            proOptions={{ hideAttribution: true }}
          >
            <Background gap={18} />
            <Controls />
            {/* Mini-carte : aperçu du programme entier, cliquable pour déplacer
             * la vue. Chaque bloc prend sa couleur de repérage, sinon celle de
             * sa catégorie. */}
            {showMiniMap && <MiniMap
              pannable
              zoomable
              nodeStrokeWidth={2}
              nodeColor={(n) => {
                const data = n.data as BlockNodeType["data"];
                const own = blockColorHex(data.ui?.color);
                if (own) return own;
                const cat = BLOCK_BY_TYPE[data.blockType]?.category;
                return cat ? `var(${CATEGORY_COLOR_VAR[cat]})` : "#94a3b8";
              }}
              ariaLabel={t("minimap.label")}
            />}
          </ReactFlow>
        </div>
        <section className="dock" aria-label="Journal et chronogramme">
          <div className="journal-slot">
            <LogPanel
              initialView={dockTab}
              connected={deviceState === "connected"}
              events={logEvents}
              onRefresh={pollLog}
              onClear={() => setLogEvents([])}
              describe={describeLogEvent}
              delays={delayTable}
              channelColors={channelColors}
              plugs={plugTable}
            />
          </div>
        </section>
        </div>

        <div className="props-col">
          {/* Propriétés et journal dans un même bloc (refonte, 2026-11-15) : même contenu, regroupé. */}
          <div className="props-group">
            <PropertiesPanel node={selectedNode} onChange={onParamChange} onUiChange={onUiChange} plugs={plugs} servos={servos} />
            {selectedNode?.data.blockType === "VALVE" && (
              <ValvePanel
                key={selectedNode.id}
                node={selectedNode}
                library={valveLibrary}
                table={valveTable}
                draft={String(selectedNode.data.params.valveDraft ?? "")}
                onDraftChange={(value) => onParamChange(selectedNode.id, "valveDraft", value)}
                onAssign={(output, profile) => {
                  setValveTable((table) => assignValve(table, output, profile));
                  /* Le modèle a quitté sa sortie : les autres blocs qui le proposaient en choix en cours reprennent
                   * l'état de leur sortie. */
                  if (profile) {
                    setNodes((ns) =>
                      ns.map((n) =>
                        n.data.blockType === "VALVE" &&
                        n.data.params.channel !== output &&
                        String(n.data.params.valveDraft ?? "").endsWith(`|${profile.id}`)
                          ? { ...n, data: { ...n.data, params: { ...n.data.params, valveDraft: "" } } }
                          : n,
                      ),
                    );
                  }
                }}
                onSetModelOpenMs={(modelId, openMs) =>
                  handleValveLibraryChange(valveLibrary.map((v) => (v.id === modelId ? { ...v, openMs } : v)))
                }
              />
            )}
          </div>
          <ShootingPanel
            nodes={nodes}
            trims={trims}
            onTrimsChange={setTrims}
            nodeIndex={uploadedIndexOf}
            synced={!programDirty}
            connected={deviceState === "connected"}
            sendFrame={sendFrameToDevice}
            flashTable={flashTable}
            valveTable={valveTable}
            selectedId={selectedId}
            onKeep={handleKeepTrim}
          />
          {selectedNode?.data.blockType === "INPUT" && (
            <InputTunerPanel
              key={`${selectedNode.id}:${String(selectedNode.data.params.channel)}`}
              node={selectedNode}
              idle={deviceState === "connected"}
              sendFrame={sendFrameToDevice}
              onChange={onParamChange}
            />
          )}
          {selectedNode?.data.blockType === "FLASH_TRIGGER" && (
            <FlashTriggerPanel
              key={selectedNode.id}
              node={selectedNode}
              library={flashLibrary}
              saved={flashTable[String(selectedNode.data.params.channel ?? "")]}
              onChange={onParamChange}
              onSave={saveFlashOutput}
              onSaveCalibration={saveFlashCalibration}
            />
          )}
          <IoMonitorPanel
            nodes={nodes}
            connected={deviceState === "connected"}
            sendFrame={sendFrameToDevice}
            plugs={plugs}
            refreshMs={ioRefresh}
            pauseWhileRunning={ioPause}
            running={engineState === "RUNNING" || engineState === "PAUSED"}
          />
        </div>
      </div>

      {contextMenu && contextMenuNode && (
        <ContextMenu
          x={contextMenu.x}
          y={contextMenu.y}
          onDuplicate={() => duplicateNode(contextMenu.nodeId)}
          onAddBranch={
            contextMenuDescriptor && contextMenuDescriptor.outs > 0
              ? () => {
                  setAddBranchMenu({
                    sourceId: contextMenu.nodeId,
                    port: contextMenuDescriptor.outPorts?.[0] ?? "out",
                    x: contextMenu.x,
                    y: contextMenu.y,
                  });
                }
              : undefined
          }
          onDelete={() => deleteNode(contextMenu.nodeId)}
          onClose={() => setContextMenu(null)}
        />
      )}

      {addBranchMenu && (
        <AddBranchMenu
          x={addBranchMenu.x}
          y={addBranchMenu.y}
          onPick={(blockType) => handleAddBranch(addBranchMenu.sourceId, addBranchMenu.port, blockType)}
          onClose={() => setAddBranchMenu(null)}
        />
      )}

      {valveOpen && (
        <ValveLibraryPanel
          library={valveLibrary}
          onLibraryChange={handleValveLibraryChange}
          table={valveTable}
          onTableChange={setValveTable}
          onClose={() => setValveOpen(false)}
        />
      )}
      {flashOpen && (
        <FlashPanel
          library={flashLibrary}
          onLibraryChange={handleLibraryChange}
          table={flashTable}
          onTableChange={setFlashTable}
          idle={deviceState === "connected"}
          sendFrame={sendFrameToDevice}
          onClose={() => setFlashOpen(false)}
        />
      )}

      {plugOpen && (
        <PlugPanel
          plugs={plugs}
          onChange={onPlugsChange}
          connected={deviceState === "connected"}
          onApply={applyPlug}
          onClose={() => setPlugOpen(false)}
        />
      )}

      {wifiOpen && (
        <WifiPanel
          connected={deviceState === "connected"}
          onLoad={loadWifi}
          onSave={saveWifi}
          onClose={() => setWifiOpen(false)}
        />
      )}
      {editorOpen && (
          <EditorSettingsPanel
            theme={theme}
            onThemeChange={changeTheme}
            dockTab={dockTab}
            onDockTabChange={changeDockTab}
            showMiniMap={showMiniMap}
            onMiniMapChange={toggleMiniMap}
            ioRefresh={ioRefresh}
            onIoRefreshChange={changeIoRefresh}
            ioPause={ioPause}
            onIoPauseChange={changeIoPause}
            toolbarIcons={toolbarIcons}
            onToolbarIconsChange={changeToolbarIcons}
            showPlanBadges={showPlanBadges}
            onShowPlanBadgesChange={changeShowPlanBadges}
            onClose={() => setEditorOpen(false)}
          />
      )}
      {carnetOpen && (
        <CarnetPanel
          sessions={carnet}
          onNoteChange={(id, note) => setCarnet((c) => c.map((s) => (s.id === id ? { ...s, note } : s)))}
          onDelete={(id) => setCarnet((c) => c.filter((s) => s.id !== id))}
          onExport={() => {
            const blob = new Blob([carnetMarkdown(carnet)], { type: "text/markdown" });
            const url = URL.createObjectURL(blob);
            const a = document.createElement("a");
            a.href = url;
            a.download = "carnet-seance.md";
            a.click();
            URL.revokeObjectURL(url);
          }}
          onClose={() => setCarnetOpen(false)}
        />
      )}
      {settingsOpen === "visibility" && (
        <BlockVisibilityPanel
          hidden={hiddenBlocks}
          onToggle={toggleHiddenBlock}
          onShowAll={showAllBlocks}
          onClose={() => setSettingsOpen(null)}
        />
      )}
      {settingsOpen === "defaults" && (
        <BlockDefaultsPanel
          defaults={blockDefaults}
          onChange={setBlockDefault}
          onReset={resetBlockDefaults}
          onClose={() => setSettingsOpen(null)}
        />
      )}
      {settingsOpen === "servos" && (
        <ServoPanel servos={servos} onUpsert={upsertServo} onRemove={removeServo} onClose={() => setSettingsOpen(null)} />
      )}
    </div>
  );
}

export default function App() {
  return (
    <ReactFlowProvider>
      <Editor />
    </ReactFlowProvider>
  );
}
