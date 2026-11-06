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
import { LogPanel, type LogEvent } from "./components/LogPanel";
import { SettingsPanel } from "./components/SettingsPanel";
import { FlashPanel } from "./components/FlashPanel";
import { ShootingPanel } from "./components/ShootingPanel";
import { pendingTrim, type KeepTarget, type TrimTable } from "./model/trims";
import {
  isFlashTable,
  latencyFor,
  loadLibrary,
  saveLibrary,
  withCalibration,
  type FlashProfile,
  type FlashTable,
} from "./model/flashLibrary";
import { BLOCK_BY_TYPE, CATEGORY_COLOR_VAR } from "./model/blocks";
import { blockColorHex } from "./model/blockColors";
import { NEW_PROGRAM_FILE } from "./model/exampleProgram";
import { validateGraph, MAX_PROGRAM_BLOCKS } from "./model/validate";
import { findInsertPoint, insertBlockAt } from "./model/insertion";
import { checkFirmwareImage, runFirmwareUpdate } from "./protocol/firmwareUpdate";
import { ProgressRing } from "./components/ProgressRing";
import { MenuBar, type MenuGroup } from "./components/MenuBar";
import { AppDialogHost } from "./components/AppDialogHost";
import { IconChip, IconFlash, IconInfo, IconNew, IconOpen, IconPlug, IconRedo, IconSave, IconSettings, IconTrash, IconUndo } from "./ui/icons";
import { askConfirm, showMessage } from "./ui/dialog";
import { autoLayout } from "./model/autoLayout";
import { useHiddenBlocks } from "./model/blockVisibility";
import { SerialTransport, isWebSerialSupported } from "./protocol/serialTransport";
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
  getLogFrame,
  EXPECTED_PROTOCOL_VERSION,
} from "./protocol/commands";
import {
  programToFlow,
  flowToProgram,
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
function programSignature(name: string, nodes: BlockNodeType[], edges: Edge[], flashes: FlashTable): string {
  const { metadata: _metadata, ...rest } = buildProgram(name, nodes, edges, flashes);
  return JSON.stringify(rest);
}

/** Le programme tel qu'il s'enregistre et s'envoie (2026-11-02) : celui du
 * canevas, plus la table des flashs, et pour chaque Délai calculé le
 * retard du flash qu'il compense ("flash_latency", ajouté par le firmware
 * à la correction saisie). */
function buildProgram(name: string, nodes: BlockNodeType[], edges: Edge[], flashes: FlashTable): ProgramFile {
  const program = flowToProgram(name, nodes, edges);
  program.nodes = program.nodes.map((n) => {
    if (n.type !== "DELAY_CALC") return n;
    const flash = String(n.params.flash ?? "none");
    const latency = flash !== "none" ? flashes[flash]?.latencyUs ?? 0 : 0;
    return { ...n, params: { ...n.params, flash_latency: latency } };
  });
  if (Object.keys(flashes).length > 0) program.flashes = flashes;
  return program;
}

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
  const [settingsOpen, setSettingsOpen] = useState(false);
  /* Version du firmware lue à la connexion (GET_INFO), affichée dans Aide (2026-11-06). */
  const [firmwareVersion, setFirmwareVersion] = useState<string | null>(null);
  /* Flashs (2026-11-02) : bibliothèque de ce navigateur, table du
   * programme (enregistrée avec lui), et corrections en direct du panneau
   * Prise de vue -- voir model/flashLibrary.ts et ShootingPanel.tsx. */
  const [flashOpen, setFlashOpen] = useState(false);
  const [flashLibrary, setFlashLibrary] = useState<FlashProfile[]>(() => loadLibrary());
  const [flashTable, setFlashTable] = useState<FlashTable>(() =>
    isFlashTable(initialProgram.flashes) ? initialProgram.flashes : {},
  );
  const [trims, setTrims] = useState<TrimTable>({});
  const { hidden: hiddenBlocks, toggle: toggleHiddenBlock, showAll: showAllBlocks } = useHiddenBlocks();
  const { screenToFlowPosition } = useReactFlow();
  const wrapperRef = useRef<HTMLDivElement>(null);

  const transportRef = useRef<SerialTransport | null>(null);
  const [deviceState, setDeviceState] = useState<DeviceState>("disconnected");
  const [deviceMessage, setDeviceMessage] = useState<string | null>(null);
  const [engineState, setEngineState] = useState<EngineState>(null);
  /* Vrai quand le moteur attend une entrée (GET_STATUS, 2026-11-06) : la séquence
   * reste « en cours » tant que l'entrée n'arrive pas. */
  const [waitingInput, setWaitingInput] = useState(false);
  const previousEngineStateRef = useRef<EngineState>(null);
  const [logEvents, setLogEvents] = useState<LogEvent[]>([]);
  /** Blocs déjà exécutés au moins une fois pendant la séquence en cours
   * (docs/11-reference-blocs.md: plusieurs blocs peuvent partager un même
   * canal, donc c'est volontairement approximatif, pas une trace précise
   * par bloc). Reste vert jusqu'au prochain START -- voir handleStartDevice. */
  const [executedNodeIds, setExecutedNodeIds] = useState<Set<string>>(new Set());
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
  useEffect(() => { flashTableRef.current = flashTable; }, [flashTable]);
  useEffect(() => { trimsRef.current = trims; }, [trims]);
  useEffect(() => { saveLibrary(flashLibrary); }, [flashLibrary]);
  /** Snapshot of `program.nodes` from the last successful UPLOAD_PROGRAM
   * (Envoyer) -- GET_LOG's node_exec events carry a compiled node index,
   * which is only meaningful against the exact array that was compiled
   * (tf_program_compiler.c preserves nodes[] order 1:1), not against
   * whatever the canvas currently looks like if it's been edited since. */
  const uploadedNodesRef = useRef<ProgramFile["nodes"]>([]);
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
      const reply = await transport.sendFrame(getLogFrame());
      if (!reply.ok || !Array.isArray(reply.events)) return;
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
          previousEngineStateRef.current = nextState;
          setEngineState(nextState);
          setWaitingInput(reply.waiting_input === true);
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
      saveJSON("draft", buildProgram(programName, nodes, edges, flashTable));
    }, 500);
    return () => clearTimeout(id);
  }, [nodes, edges, programName, flashTable]);

  const undoStack = useRef<Snapshot[]>([]);
  const redoStack = useRef<Snapshot[]>([]);

  /* Modifications non enregistrées (2026-11-06) : passe à vrai à chaque
   * modification, et revient à faux après un export ou un import. Sert au
   * point orange dans le nom du programme et à l'avertissement de fermeture. */
  const [dirty, setDirty] = useState(false);

  const commit = useCallback((apply: () => void) => {
    undoStack.current.push({ nodes: nodesRef.current, edges: edgesRef.current });
    redoStack.current = [];
    setDirty(true);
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
          data: { blockType, params: defaultParamsFor(blockType) },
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
          data: { blockType, params: defaultParamsFor(blockType) },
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
  useEffect(() => {
    const handler = (e: KeyboardEvent) => {
      const target = e.target as HTMLElement | null;
      const tag = target?.tagName;
      if (tag === "INPUT" || tag === "TEXTAREA" || tag === "SELECT" || target?.isContentEditable) return;

      if (e.key === "Delete" || e.key === "Backspace") {
        e.preventDefault();
        deleteSelected();
        return;
      }
      if (e.ctrlKey || e.metaKey) {
        if (e.key === "z" && !e.shiftKey) {
          e.preventDefault();
          undo();
        } else if (e.key === "y" || (e.key === "z" && e.shiftKey)) {
          e.preventDefault();
          redo();
        }
      }
    };
    window.addEventListener("keydown", handler);
    return () => window.removeEventListener("keydown", handler);
  }, [deleteSelected, undo, redo]);

  const handleAutoLayout = useCallback(() => {
    commit(() => {
      setNodes((ns) => autoLayout(ns, edgesRef.current));
    });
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
      setNodes((ns) =>
        ns.map((n) => (n.id === nodeId ? { ...n, data: { ...n.data, params: { ...n.data.params, [key]: value } } } : n)),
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
      setNodes((ns) =>
        ns.map((n) => (n.id === nodeId ? { ...n, data: { ...n.data, ui: { ...n.data.ui, ...patch } } } : n)),
      );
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
    const program = buildProgram(programName, nodesRef.current, edgesRef.current, flashTableRef.current);
    const json = JSON.stringify(program, null, 2);
    const pickers = window as unknown as FilePickers;
    if (pickers.showSaveFilePicker) {
      try {
        const handle = await pickers.showSaveFilePicker({ suggestedName: `${programName}.tfprog`, types: TFPROG_TYPES });
        const writable = await handle.createWritable();
        await writable.write(json);
        await writable.close();
        setDirty(false);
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
    setDirty(false);
  }, [programName]);

  const fileInputRef = useRef<HTMLInputElement>(null);

  /* Mise à jour firmware par USB (2026-11-06, docs/04 §4.8). */
  const firmwareInputRef = useRef<HTMLInputElement>(null);
  const [firmwareProgress, setFirmwareProgress] = useState<number | null>(null);

  const handleFirmwareFile = useCallback(async (file: File) => {
    const transport = transportRef.current;
    if (!transport?.connected) return;
    const image = new Uint8Array(await file.arrayBuffer());
    const problem = checkFirmwareImage(image);
    if (problem) {
      await showMessage(t("firmware.invalid", { problem }));
      return;
    }
    if (!(await askConfirm(t("firmware.confirm", { name: file.name, size: image.length })))) return;
    /* Arrêt forcé avant l'écriture : la carte refuse la mise à jour pendant
     * une séquence (« sequence active »). */
    const stop = await transport.sendFrame(stopFrame());
    if (!stop.ok) {
      await showMessage(t("firmware.failed", { error: String(stop.error ?? "ARRÊT refusé") }));
      return;
    }
    setFirmwareProgress(0);
    try {
      await runFirmwareUpdate(
        image,
        (frame) => transport.sendFrame(frame),
        (done, total) => setFirmwareProgress(Math.round((done * 100) / total)),
      );
      /* La carte redémarre : le port USB disparaît, l'ancienne liaison n'est
       * plus valable. On la ferme proprement et on repart en déconnecté. */
      await transport.disconnect();
      setDeviceState("disconnected");
      setDeviceMessage(null);
      await showMessage(t("firmware.done"));
    } catch (err) {
      await showMessage(t("firmware.failed", { error: err instanceof Error ? err.message : String(err) }));
    } finally {
      setFirmwareProgress(null);
    }
  }, []);

  const handleImport = useCallback(
    (file: File) => {
      const reader = new FileReader();
      reader.onload = () => {
        try {
          const program = JSON.parse(String(reader.result));
          const { nodes: n, edges: e } = programToFlow(program);
          commit(() => {
            setNodes(n);
            setEdges(e);
            setProgramName(program.name ?? "programme");
            setSelectedId(null);
          });
          setFlashTable(isFlashTable(program.flashes) ? program.flashes : {});
          setDirty(false);
        } catch {
          void showMessage(t("error.import_failed"));
        }
      };
      reader.readAsText(file);
    },
    [commit, setNodes, setEdges],
  );

  const handleConnect = useCallback(async () => {
    if (!isWebSerialSupported()) {
      setDeviceMessage(t("error.web_serial_unsupported"));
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
      await transport.connect();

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
  }, []);

  const handleDisconnect = useCallback(async () => {
    await transportRef.current?.disconnect();
    setFirmwareVersion(null);
    setDeviceState("disconnected");
    setDeviceMessage(null);
  }, []);

  const handleSendProgram = useCallback(async () => {
    const transport = transportRef.current;
    if (!transport?.connected) return;
    /* Un envoi efface sur le contrôleur toute correction de Prise de vue :
     * demander d'abord si certaines ne sont pas gardées. */
    const unsaved = Object.values(trimsRef.current).some((s) => pendingTrim(s) !== 0);
    if (unsaved && !(await askConfirm(t("shoot.confirm_send")))) return;
    setDeviceState("busy");
    setDeviceMessage(null);
    try {
      const program = buildProgram(programName, nodesRef.current, edgesRef.current, flashTableRef.current);
      const reply = await transport.sendFrame(uploadProgramFrame(program));
      if (reply.ok) {
        uploadedNodesRef.current = program.nodes;
        setTrims({});
        setSyncedProgramJson(programSignature(programName, nodesRef.current, edgesRef.current, flashTableRef.current));
        setCompileErrorNodeId(null);
      } else if (typeof reply.node_index === "number") {
        /* node_index is the compiled IR index -- the same order as
         * program.nodes (flowToProgram preserves array order 1:1,
         * relied on already by GET_LOG's node_exec mapping). */
        const badNodeId = program.nodes[reply.node_index]?.id;
        setCompileErrorNodeId(badNodeId !== undefined ? String(badNodeId) : null);
        setCompileErrorProgramJson(programSignature(programName, nodesRef.current, edgesRef.current, flashTableRef.current));
      }
      setDeviceMessage(reply.ok ? t("device.upload_ok") : t("error.send_failed", { message: String(reply.error ?? "?") }));
    } catch (err) {
      setDeviceMessage(t("error.send_failed", { message: err instanceof Error ? err.message : String(err) }));
    } finally {
      setDeviceState("connected");
    }
  }, [programName]);

  const handleDownloadProgram = useCallback(async () => {
    const transport = transportRef.current;
    if (!transport?.connected) return;
    setDeviceState("busy");
    setDeviceMessage(null);
    try {
      const reply = await transport.sendFrame(downloadProgramFrame());
      if (reply.ok && isValidProgramFile(reply.program)) {
        const program = reply.program;
        const { nodes: n, edges: e } = programToFlow(program);
        const name = program.name ?? "programme";
        commit(() => {
          setNodes(n);
          setEdges(e);
          setProgramName(name);
          setSelectedId(null);
        });
        uploadedNodesRef.current = program.nodes;
        const flashes = isFlashTable(program.flashes) ? program.flashes : {};
        setFlashTable(flashes);
        setTrims({});
        /* Same shape as currentProgramJson will settle to once nodes/edges/
         * programName above actually commit, so the button reads "synced"
         * immediately rather than flashing red for one render. */
        setSyncedProgramJson(programSignature(name, n, e, flashes));
        setDeviceMessage(t("device.download_ok"));
      } else {
        setDeviceMessage(t("error.send_failed", { message: String(reply.error ?? "?") }));
      }
    } catch (err) {
      setDeviceMessage(t("error.send_failed", { message: err instanceof Error ? err.message : String(err) }));
    } finally {
      setDeviceState("connected");
    }
  }, [commit, setNodes, setEdges]);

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
      setDeviceMessage(reply.ok ? t("device.start_ok") : t("error.send_failed", { message: String(reply.error ?? "?") }));
    } catch (err) {
      setDeviceMessage(t("error.send_failed", { message: err instanceof Error ? err.message : String(err) }));
    } finally {
      setDeviceState("connected");
    }
  }, []);

  const handleStopDevice = useCallback(async () => {
    const transport = transportRef.current;
    if (!transport?.connected) return;
    setDeviceState("busy");
    setDeviceMessage(null);
    try {
      const reply = await transport.sendFrame(stopFrame());
      setDeviceMessage(reply.ok ? t("device.stop_ok") : t("error.send_failed", { message: String(reply.error ?? "?") }));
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
      setDeviceMessage(reply.ok ? t("device.pause_ok") : t("error.send_failed", { message: String(reply.error ?? "?") }));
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
      setDeviceMessage(reply.ok ? t("device.resume_ok") : t("error.send_failed", { message: String(reply.error ?? "?") }));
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
        if (prof && lat) next[out] = { ...entry, name: prof.name, latencyUs: lat.latencyUs, estimated: lat.estimated };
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
        if (node.data.blockType === "DELAY") {
          const mult = p.unit === "s" ? 1e6 : p.unit === "ms" ? 1e3 : 1;
          const us = Math.max(0, Math.round(Number(p.duration) * mult + amount));
          onParamChange(nodeId, "duration", us / mult);
        } else {
          onParamChange(nodeId, "correction", Number(p.correction ?? 0) - amount);
        }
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
    [onParamChange, flashLibrary, handleLibraryChange],
  );

  /** Texte du Journal pour une mesure de Chronomètre ou un Délai calculé,
   * résolu contre le programme envoyé (comme node_exec). */
  const describeLogEvent = useCallback((e: LogEvent): string | null => {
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
    return null;
  }, []);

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
    () => programSignature(programName, nodes, edges, flashTable),
    [programName, nodes, edges, flashTable],
  );
  const programDirty = syncedProgramJson === null || currentProgramJson !== syncedProgramJson;
  /* Taille du programme telle que le firmware la vérifiera à l'envoi
   * (octets et tokens, voir model/programSize.ts). */
  const programSize = useMemo(
    () => measureProgram(buildProgram(programName, nodes, edges, flashTable)),
    [programName, nodes, edges, flashTable],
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
          valueSourceUnreachable: validation.valueSourceUnreachable.has(n.id),
          compileError: activeCompileErrorNodeId === n.id,
        },
      })),
    [nodes, incomingCounts, handleAddBranch, validation, executedNodeIds, activeCompileErrorNodeId],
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

  const newProgram = async () => {
    if (!(await askConfirm(t("action.clear_confirm")))) return;
    const fresh = newProgramGraph();
    commit(() => {
      setNodes(fresh.nodes);
      setEdges(fresh.edges);
      setSelectedId(null);
    });
  };

  const menus: MenuGroup[] = [
    {
      label: t("menu.file"),
      items: [
        { label: t("menu.new"), icon: <IconNew />, shortcut: "Ctrl+N", onSelect: () => void newProgram() },
        { label: t("menu.open"), icon: <IconOpen />, shortcut: "Ctrl+O", onSelect: () => void openProgram() },
        { label: t("menu.save"), icon: <IconSave />, shortcut: "Ctrl+S", onSelect: () => void handleExport() },
      ],
    },
    {
      label: t("menu.edit"),
      items: [
        { label: t("action.undo"), icon: <IconUndo />, shortcut: "Ctrl+Z", onSelect: undo },
        { label: t("action.redo"), icon: <IconRedo />, shortcut: "Ctrl+Y", onSelect: redo },
        { label: t("action.delete"), icon: <IconTrash />, shortcut: "Suppr", onSelect: deleteSelected, disabled: !selectedId, separatorBefore: true },
      ],
    },
    {
      label: t("menu.config"),
      items: [
        { label: t("action.settings"), icon: <IconSettings />, shortcut: "Ctrl+,", onSelect: () => setSettingsOpen(true) },
        { label: t("action.flashes"), icon: <IconFlash />, onSelect: () => setFlashOpen(true) },
        {
          label: t("firmware.button"),
          icon: <IconChip />,
          onSelect: () => {
            if (deviceState === "disconnected") {
              void showMessage(t("firmware.need_connection"));
              return;
            }
            firmwareInputRef.current?.click();
          },
          disabled: firmwareProgress !== null,
          separatorBefore: true,
        },
        deviceState === "disconnected"
          ? { label: t("action.connect"), icon: <IconPlug />, onSelect: () => void handleConnect(), separatorBefore: true }
          : { label: t("action.disconnect"), icon: <IconPlug />, onSelect: () => void handleDisconnect(), separatorBefore: true },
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
                app: __APP_VERSION__,
                firmware: firmwareVersion ?? t("menu.not_connected"),
                protocol: EXPECTED_PROTOCOL_VERSION,
              }),
            ),
        },
      ],
    },
  ];

  /* Raccourcis de fichier et de réglages (2026-11-06). Ignorés dans un champ de saisie. */
  const shortcutActions = useRef({ newProgram, openProgram, handleExport });
  useEffect(() => {
    shortcutActions.current = { newProgram, openProgram, handleExport };
  });
  useEffect(() => {
    const onKey = (e: KeyboardEvent) => {
      const target = e.target as HTMLElement | null;
      const tag = target?.tagName;
      if (tag === "INPUT" || tag === "TEXTAREA" || tag === "SELECT" || target?.isContentEditable) return;
      if (!(e.ctrlKey || e.metaKey) || e.altKey) return;
      if (e.key === ",") {
        e.preventDefault();
        setSettingsOpen(true);
        return;
      }
      const k = e.key.toLowerCase();
      if (k === "n" && !e.shiftKey) {
        e.preventDefault();
        void shortcutActions.current.newProgram();
      } else if (k === "o" && !e.shiftKey) {
        e.preventDefault();
        void shortcutActions.current.openProgram();
      } else if (k === "s" && !e.shiftKey) {
        e.preventDefault();
        void shortcutActions.current.handleExport();
      }
    };
    window.addEventListener("keydown", onKey);
    return () => window.removeEventListener("keydown", onKey);
  }, []);

  return (
    <div className="app-shell">
      <MenuBar menus={menus} />
      <AppDialogHost />
      <div className="toolbar">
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
          {deviceState === "disconnected" ? (
            <button className="tool-btn" onClick={handleConnect}>{t("action.connect")}</button>
          ) : (
            // Jamais désactivé, y compris pendant "connecting" -- sinon un
            // handshake qui reste bloqué (aucune réponse du port choisi)
            // n'aurait aucun moyen d'être annulé depuis l'interface.
            <button className="tool-btn" onClick={handleDisconnect}>
              {t("action.disconnect")}
            </button>
          )}
          {firmwareProgress !== null && (
            <div className="firmware-overlay" role="dialog" aria-modal="true" aria-label={t("firmware.button")}>
              <div className="firmware-dialog">
                <div className="firmware-ring-wrap">
                  <ProgressRing percent={firmwareProgress} size={160} />
                  <span className="firmware-ring-pct">{firmwareProgress} %</span>
                </div>
                <p>{t("firmware.wait")}</p>
              </div>
            </div>
          )}
          <input
            ref={firmwareInputRef}
            type="file"
            accept=".bin,application/octet-stream"
            style={{ display: "none" }}
            onChange={(e) => {
              const f = e.target.files?.[0];
              e.target.value = "";
              if (f) void handleFirmwareFile(f);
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
          >
            ⇪ {t("action.send")}
          </button>
          <button
            className="tool-btn"
            onClick={handleDownloadProgram}
            disabled={deviceState !== "connected"}
            title={t("action.download")}
          >
            ⇩ {t("action.download")}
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
            >
              ⏵ {t("action.resume")}
            </button>
          ) : (
            <button
              className="tool-btn"
              onClick={handlePauseDevice}
              disabled={deviceState !== "connected" || engineState !== "RUNNING"}
              title={t("action.pause")}
            >
              ⏸ {t("action.pause")}
            </button>
          )}
          <button
            className="tool-btn"
            onClick={handleStopDevice}
            disabled={deviceState !== "connected"}
            title={t("action.stop")}
          >
            ■
          </button>
          <span className="device-status-pill" data-state={pillState}>
            {deviceMessage ?? t(`device.status.${pillState}`)}
          </span>
        </div>
        {unsavedTrims && (
          <div className="warning-pill" title={t("shoot.unsaved_hint")}>± {t("shoot.unsaved")}</div>
        )}
      </div>

      <div className="main-row">
        <Palette hiddenBlocks={hiddenBlocks} presentTypes={presentBlockTypes} />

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
            proOptions={{ hideAttribution: true }}
          >
            <Background gap={18} />
            <Controls />
            {/* Mini-carte : aperçu du programme entier, cliquable pour déplacer
             * la vue. Chaque bloc prend sa couleur de repérage, sinon celle de
             * sa catégorie. */}
            <MiniMap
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
            />
          </ReactFlow>
        </div>

        <div className="props-col">
          <PropertiesPanel node={selectedNode} onChange={onParamChange} onUiChange={onUiChange} />
          {selectedNode?.data.blockType === "INPUT" && (
            <InputTunerPanel
              key={`${selectedNode.id}:${String(selectedNode.data.params.channel)}`}
              node={selectedNode}
              idle={deviceState === "connected"}
              sendFrame={sendFrameToDevice}
              onChange={onParamChange}
            />
          )}
          <IoMonitorPanel nodes={nodes} connected={deviceState === "connected"} sendFrame={sendFrameToDevice} />
          <ShootingPanel
            nodes={nodes}
            trims={trims}
            onTrimsChange={setTrims}
            nodeIndex={uploadedIndexOf}
            synced={!programDirty}
            connected={deviceState === "connected"}
            sendFrame={sendFrameToDevice}
            flashTable={flashTable}
            onKeep={handleKeepTrim}
          />
          <LogPanel
            connected={deviceState === "connected"}
            events={logEvents}
            onRefresh={pollLog}
            onClear={() => setLogEvents([])}
            describe={describeLogEvent}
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

      {settingsOpen && (
        <SettingsPanel
          hidden={hiddenBlocks}
          onToggle={toggleHiddenBlock}
          onShowAll={showAllBlocks}
          onClose={() => setSettingsOpen(false)}
        />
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
