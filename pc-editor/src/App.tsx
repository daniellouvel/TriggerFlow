import { useCallback, useMemo, useRef, useState, useEffect } from "react";
import {
  ReactFlow,
  ReactFlowProvider,
  Background,
  Controls,
  addEdge,
  useNodesState,
  useEdgesState,
  useReactFlow,
  type Connection,
  type Edge,
  type NodeTypes,
} from "@xyflow/react";
import "@xyflow/react/dist/style.css";
import "./editor.css";

import { BlockNode } from "./components/BlockNode";
import { Palette } from "./components/Palette";
import { PropertiesPanel } from "./components/PropertiesPanel";
import { BLOCK_BY_TYPE } from "./model/blocks";
import { TWO_VALVE_EXAMPLE } from "./model/exampleProgram";
import { validateGraph } from "./model/validate";
import {
  programToFlow,
  flowToProgram,
  nextNodeId,
  defaultParamsFor,
  type BlockNode as BlockNodeType,
} from "./model/graphAdapter";
import { t } from "./i18n";

const nodeTypes: NodeTypes = { block: BlockNode };

type Snapshot = { nodes: BlockNodeType[]; edges: Edge[] };

function Editor() {
  const initial = useMemo(() => programToFlow(TWO_VALVE_EXAMPLE), []);
  const [nodes, setNodes, onNodesChange] = useNodesState<BlockNodeType>(initial.nodes);
  const [edges, setEdges, onEdgesChange] = useEdgesState(initial.edges);
  const [selectedId, setSelectedId] = useState<string | null>(null);
  const [programName, setProgramName] = useState(TWO_VALVE_EXAMPLE.name);
  const { screenToFlowPosition } = useReactFlow();
  const wrapperRef = useRef<HTMLDivElement>(null);

  const nodesRef = useRef(nodes);
  const edgesRef = useRef(edges);
  useEffect(() => { nodesRef.current = nodes; }, [nodes]);
  useEffect(() => { edgesRef.current = edges; }, [edges]);

  const undoStack = useRef<Snapshot[]>([]);
  const redoStack = useRef<Snapshot[]>([]);

  const commit = useCallback((apply: () => void) => {
    undoStack.current.push({ nodes: nodesRef.current, edges: edgesRef.current });
    redoStack.current = [];
    apply();
  }, []);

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
    (sourceId: string, port: string) => {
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
          data: { blockType: "DELAY", params: defaultParamsFor("DELAY") },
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

  const onDrop = useCallback(
    (event: React.DragEvent) => {
      event.preventDefault();
      const blockType = event.dataTransfer.getData("application/tf-block-type");
      if (!blockType || !BLOCK_BY_TYPE[blockType]) return;
      const position = screenToFlowPosition({ x: event.clientX, y: event.clientY });
      commit(() => {
        const id = String(nextNodeId(nodesRef.current));
        const newNode: BlockNodeType = {
          id,
          type: "block",
          position,
          data: { blockType, params: defaultParamsFor(blockType) },
        };
        setNodes((ns) => [...ns, newNode]);
        setSelectedId(id);
      });
    },
    [commit, screenToFlowPosition, setNodes],
  );

  const deleteSelected = useCallback(() => {
    if (!selectedId) return;
    commit(() => {
      setNodes((ns) => ns.filter((n) => n.id !== selectedId));
      setEdges((es) => es.filter((e) => e.source !== selectedId && e.target !== selectedId));
      setSelectedId(null);
    });
  }, [selectedId, commit, setNodes, setEdges]);

  const onParamChange = useCallback(
    (nodeId: string, key: string, value: string | number) => {
      setNodes((ns) =>
        ns.map((n) => (n.id === nodeId ? { ...n, data: { ...n.data, params: { ...n.data.params, [key]: value } } } : n)),
      );
    },
    [setNodes],
  );

  const handleExport = useCallback(() => {
    const program = flowToProgram(programName, nodesRef.current, edgesRef.current);
    const blob = new Blob([JSON.stringify(program, null, 2)], { type: "application/json" });
    const url = URL.createObjectURL(blob);
    const a = document.createElement("a");
    a.href = url;
    a.download = `${programName}.tfprog`;
    a.click();
    URL.revokeObjectURL(url);
  }, [programName]);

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
        } catch {
          alert(t("error.import_failed"));
        }
      };
      reader.readAsText(file);
    },
    [commit, setNodes, setEdges],
  );

  const incomingCounts = useMemo(() => {
    const m: Record<string, number> = {};
    edges.forEach((e) => { m[e.target] = (m[e.target] ?? 0) + 1; });
    return m;
  }, [edges]);

  const validation = useMemo(() => validateGraph(nodes, edges), [nodes, edges]);

  const displayNodes = useMemo(
    () =>
      nodes.map((n) => ({
        ...n,
        data: {
          ...n.data,
          incomingCount: incomingCounts[n.id] ?? 0,
          onAddBranch: handleAddBranch,
          unreachable: validation.unreachable.has(n.id),
        },
      })),
    [nodes, incomingCounts, handleAddBranch, validation],
  );

  const selectedNode = nodes.find((n) => n.id === selectedId) ?? null;

  return (
    <div className="app-shell">
      <div className="toolbar">
        <div className="brand">
          <span className="bolt">⚡</span> {t("app.title")}
        </div>
        <input
          className="filename-input mono"
          value={programName}
          onChange={(e) => setProgramName(e.target.value)}
        />
        <div className="tool-group">
          <button className="tool-btn" onClick={undo} title={t("action.undo")}>↶</button>
          <button className="tool-btn" onClick={redo} title={t("action.redo")}>↷</button>
          <button className="tool-btn" onClick={deleteSelected} disabled={!selectedId} title={t("action.delete")}>✕</button>
        </div>
        <div className="spacer" />
        {validation.unreachable.size > 0 && (
          <div className="warning-pill" title={t("validation.unreachable", { count: validation.unreachable.size })}>
            ⚠ {t("validation.unreachable", { count: validation.unreachable.size })}
          </div>
        )}
        <button className="tool-btn" onClick={handleExport}>{t("action.export")}</button>
        <label className="tool-btn file-label">
          {t("action.import")}
          <input
            type="file"
            accept="application/json,.tfprog"
            style={{ display: "none" }}
            onChange={(e) => e.target.files?.[0] && handleImport(e.target.files[0])}
          />
        </label>
      </div>

      <div className="main-row">
        <Palette />

        <div className="canvas-wrap" ref={wrapperRef} onDrop={onDrop} onDragOver={(e) => e.preventDefault()}>
          <ReactFlow
            nodes={displayNodes}
            edges={edges}
            onNodesChange={onNodesChange}
            onEdgesChange={onEdgesChange}
            onConnect={onConnect}
            isValidConnection={isValidConnection}
            nodeTypes={nodeTypes}
            onSelectionChange={({ nodes: sel }) => setSelectedId(sel[0]?.id ?? null)}
            fitView
            proOptions={{ hideAttribution: true }}
          >
            <Background gap={18} />
            <Controls />
          </ReactFlow>
        </div>

        <div className="props-col">
          <PropertiesPanel node={selectedNode} onChange={onParamChange} />
        </div>
      </div>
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
