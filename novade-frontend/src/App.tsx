import { useState, useEffect, useRef } from "react";
import { invoke } from "@tauri-apps/api/core";
import Editor from "@monaco-editor/react";
import * as THREE from "three";
import { STLExporter } from "three/addons/exporters/STLExporter.js";
import { RocketConfigModal } from "./sim_config.tsx";
import { Sim } from "./SimWindow.tsx";
import { message } from "@tauri-apps/plugin-dialog";

async function showAlert() {
  await message(
    "Use Vectorial's VectorialTVC() class to program with vectorial. More features for vectorial integration comming soon! \n 1. Use the class constructor to pass in config in void start() {} You can see the config here in the TVC config section. \n 2. Use UpdateTVC() to run a TVC loop in Void Update() {}. \n 3. Use GetAngles() to get the current TVC angles for logging.",
    {
      title: "Vectorial integration",
      kind: "info",
    },
  );
}

import "./App.css";

function App() {
  const defaultCodeValue = `# This is fully custom made by gemini
Rocket {
    NoseCone {
        Type: "Ogive"
        Diameter: 54mm
        Length: 10cm
        Material: 1200kg/m^3
        Thickness: 2mm
        Shoulder {
            Diameter: 50mm
            Length: 50mm
        }
        Parachute {
            Diameter: 600mm
            Thickness: 0.1mm
            Material: 1100kg/m^3
        }
    }

    BodyTube {
        Diameter: 54mm
        Length: 800mm
        Thickness: 2mm
        Material: 1200kg/m^3
    }

    Fins {
        Count: 3
        Material: 700kg/m^3
        Thickness: 3mm
        Position_From_Bottom: 0mm
        Shape {
            Type: "Trapezoid"
            RootChord: 120mm
            TipChord: 60mm
            Height: 70mm
            Side2: 80mm
        }
    }

    Motor {
        Name: "Cesaroni H100"
        TotalImpulse: 240Ns
        BurnTime: 2.4s
        MassWithFuel: 0.25kg
        DryMass: 0.12kg
        Position_From_Bottom: 0mm
        Shape {
            Type: "Cylinder"
            Diameter: 29mm
            Length: 200mm
        }
        Curve [
            {
                time: 0.0s, force: 0N
            }
            {
                time: 0.1s, force: 120N
            }
            {
                time: 1.2s, force: 100N
            }
            {
                time: 2.4s, force: 0N
            }
        ]
    }

    AvBay {
        Shape {
            Type: "Cylinder"
            Diameter: 50mm
            Length: 150mm
        }
        Material: 1100kg/m^3
        Position_From_Top: 300mm
    }
}
  `;
  const delay = (ms: number | undefined) =>
    new Promise((resolve) => setTimeout(resolve, ms));
  const canvasRef = useRef<HTMLCanvasElement>(null);
  const sceneRef = useRef<THREE.Scene | null>(null);
  const rocketGroupRef = useRef<THREE.Group | null>(null);
  const orbitTargetRef = useRef<THREE.Vector3 | null>(null);
  const orbitRadiusRef = useRef<number | null>(null);
  useEffect(() => {
    if (!canvasRef.current) return;
    const canvas = canvasRef.current;
    const renderer = new THREE.WebGLRenderer({ canvas, antialias: true });
    const scene = new THREE.Scene();
    sceneRef.current = scene;

    const camera = new THREE.PerspectiveCamera(
      50,
      canvas.clientWidth / canvas.clientHeight,
      0.01,
      100,
    );

    // Basic Lighting setup
    const light = new THREE.DirectionalLight(0xffffff, 1);
    light.position.set(1, 2, 1);
    scene.add(light);
    scene.add(new THREE.AmbientLight(0x404040));

    function resize() {
      const width = canvas.parentElement?.clientWidth || canvas.clientWidth;
      const height = canvas.parentElement?.clientHeight || canvas.clientHeight;
      renderer.setSize(width, height, false);
      camera.aspect = width / height;
      camera.updateProjectionMatrix();
    }

    const resizeObserver = new ResizeObserver(resize);
    if (canvas.parentElement) {
      resizeObserver.observe(canvas.parentElement);
    }
    resize();

    let frameId: number;
    let theta = 0;

    function animate() {
      frameId = requestAnimationFrame(animate);
      theta += 0.005;

      const target = orbitTargetRef.current ?? new THREE.Vector3(0, 0.5, 0);
      const radius = orbitRadiusRef.current ?? 2;

      camera.position.x = target.x + radius * Math.cos(theta);
      camera.position.y = target.y + radius * 0.4;
      camera.position.z = target.z + radius * Math.sin(theta);
      camera.lookAt(target);

      renderer.render(scene, camera);
    }

    animate();
    return () => {
      cancelAnimationFrame(frameId);
      resizeObserver.disconnect();
      renderer.dispose();
    };
  }, []);
  const [_editorValue, setEditorValue] = useState(defaultCodeValue);
  const [terminalOutput, setTerminalOutput] = useState("Ready.");

  async function onCompile(source: String) {
    console.log("Called!");
    setTerminalOutput("Compiling...");
    try {
      console.log("Log fetched!");
      const log = await invoke<string>("run_compiler", { source });
      setTerminalOutput(log || "Compiled successfully.");

      const res = await fetch(`./out.js`);
      console.log("Fetched!");
      const code = await res.text();
      console.log(code);
      const fn = new Function(
        "THREE",
        code.replace("export function", "function") +
          "\nreturn buildRocket(THREE);",
      );
      const rocket = fn(THREE);
      rocket.rotateX(Math.PI);
      rocket.position.y += 0.85;

      if (rocketGroupRef.current) {
        sceneRef.current?.remove(rocketGroupRef.current);
      }
      rocketGroupRef.current = rocket;
      sceneRef.current?.add(rocket);

      const box = new THREE.Box3().setFromObject(rocket);
      const center = box.getCenter(new THREE.Vector3());
      const size = box.getSize(new THREE.Vector3());
      const maxDim = Math.max(size.x, size.y, size.z);

      orbitTargetRef.current = center;
      orbitRadiusRef.current = maxDim * 1.5;

      if (rocketGroupRef.current) {
        sceneRef.current?.remove(rocketGroupRef.current);
      }
      rocketGroupRef.current = rocket;
      sceneRef.current?.add(rocket);
    } catch (err) {
      setTerminalOutput(String(err));
    }
  }

  useEffect(() => {
    onCompile(defaultCodeValue);
  }, []);

  async function exportAllSTLs(rocket: THREE.Group) {
    const exporter = new STLExporter();
    rocket.updateMatrixWorld(true);

    const meshes: THREE.Mesh[] = [];
    rocket.traverse((child) => {
      if ((child as THREE.Mesh).isMesh) {
        meshes.push(child as THREE.Mesh);
      }
    });

    for (const mesh of meshes) {
      const result = exporter.parse(mesh, { binary: true });
      const blob = new Blob([result], { type: "application/octet-stream" });
      const link = document.createElement("a");
      link.href = URL.createObjectURL(blob);
      link.download = `${mesh.name || "part"}.stl`;
      document.body.appendChild(link);
      link.click();
      document.body.removeChild(link);
      URL.revokeObjectURL(link.href);

      await new Promise((resolve) => setTimeout(resolve, 300));
    }
  }
  return (
    <div className="full_thingy">
      <div className="topbar"></div>
      <div className="kartoffelpuffer">
        <div className="editor">
          <Editor
            beforeMount={(monaco) => {
              monaco.languages.register({ id: "novade" });
              monaco.languages.setMonarchTokensProvider("novade", {
                keywords: [
                  "Rocket",
                  "NoseCone",
                  "BodyTube",
                  "Fins",
                  "Motor",
                  "Shape",
                  "Curve",
                  "Shoulder",
                  "Parachute",
                ],
                tokenizer: {
                  root: [
                    [/[A-Z][a-zA-Z_]*(?=\s*\{)/, "keyword"],
                    [/[a-zA-Z_]+(?=:)/, "attribute"],
                    [/[{}]/, "@brackets"],
                    [/[\[\]]/, "delimiter.bracket"],
                    [/".*?"/, "string"],
                    [/-?\d+\.?\d*(mm|cm|kg|s|N|Ns)?/, "number"],
                  ],
                },
              });
              monaco.editor.defineTheme("novade-dark", {
                base: "vs-dark",
                inherit: true,
                rules: [
                  { token: "keyword", foreground: "569CD6" },
                  { token: "attribute", foreground: "CE9178" },
                  { token: "brackets", foreground: "C586C0" },
                  { token: "number", foreground: "B5CEA8" },
                  { token: "string", foreground: "D7BA7D" },
                ],
                colors: {},
              });
              monaco.languages.registerCompletionItemProvider("novade", {
                provideCompletionItems: (
                  model: { getWordUntilPosition: (arg0: any) => any },
                  position: { lineNumber: any },
                ) => {
                  const word = model.getWordUntilPosition(position);
                  const range = {
                    startLineNumber: position.lineNumber,
                    endLineNumber: position.lineNumber,
                    startColumn: word.startColumn,
                    endColumn: word.endColumn,
                  };

                  const keywords = [
                    "Rocket",
                    "NoseCone",
                    "BodyTube",
                    "Fins",
                    "Motor",
                    "Shape",
                    "Curve",
                    "Shoulder",
                    "Parachute",
                    "AvBay",
                  ];
                  const typeValues = ["Ogive", "Trapezoid", "Cylinder"];
                  const fields = [
                    "Type",
                    "Diameter",
                    "Length",
                    "Material",
                    "Thickness",
                    "Count",
                    "Position_From_Bottom",
                    "Position_From_Top",
                    "RootChord",
                    "TipChord",
                    "Height",
                    "Side2",
                    "Name",
                    "TotalImpulse",
                    "BurnTime",
                    "MassWithFuel",
                    "DryMass",
                    "time",
                    "force",
                  ];

                  const suggestions = [
                    ...keywords.map((label) => ({
                      label,
                      kind: monaco.languages.CompletionItemKind.Class,
                      insertText: `${label} {\n\t$0\n}`,
                      insertTextRules:
                        monaco.languages.CompletionItemInsertTextRule
                          .InsertAsSnippet,
                      range,
                    })),
                    ...typeValues.map((label) => ({
                      label,
                      kind: monaco.languages.CompletionItemKind.EnumMember,
                      insertText: `"${label}"`,
                      range,
                    })),
                    ...fields.map((label) => ({
                      label,
                      kind: monaco.languages.CompletionItemKind.Property,
                      insertText: `${label}: `,
                      range,
                    })),
                  ];

                  return { suggestions };
                },
              });
              monaco.languages.setLanguageConfiguration("novade", {
                brackets: [
                  ["{", "}"],
                  ["[", "]"],
                ],
                autoClosingPairs: [
                  { open: "{", close: "}" },
                  { open: "[", close: "]" },
                  { open: '"', close: '"' },
                ],
              });
              monaco.languages.registerCompletionItemProvider("novade", {
                triggerCharacters: [
                  "0",
                  "1",
                  "2",
                  "3",
                  "4",
                  "5",
                  "6",
                  "7",
                  "8",
                  "9",
                ],
                provideCompletionItems: (
                  model: {
                    getValueInRange: (arg0: {
                      startLineNumber: any;
                      startColumn: number;
                      endLineNumber: any;
                      endColumn: any;
                    }) => any;
                  },
                  position: { lineNumber: any; column: any },
                ) => {
                  const textUntilPosition = model.getValueInRange({
                    startLineNumber: position.lineNumber,
                    startColumn: 1,
                    endLineNumber: position.lineNumber,
                    endColumn: position.column,
                  });

                  // only suggest units if we're immediately after a number
                  if (!/\d$/.test(textUntilPosition)) {
                    return { suggestions: [] };
                  }

                  const range = {
                    startLineNumber: position.lineNumber,
                    endLineNumber: position.lineNumber,
                    startColumn: position.column,
                    endColumn: position.column,
                  };

                  const units = ["mm", "cm", "kg", "s", "N", "Ns", "kg/m^3"];
                  return {
                    suggestions: units.map((label) => ({
                      label,
                      kind: monaco.languages.CompletionItemKind.Unit,
                      insertText: label,
                      range,
                    })),
                  };
                },
              });
            }}
            height="100%"
            width="100%"
            defaultValue={defaultCodeValue}
            language="novade"
            theme="novade-dark"
            onChange={async (value) => {
              setEditorValue(value ?? "");
              await delay(200);
              onCompile(value ?? "");
            }}
          />
        </div>
        <div className="out">
          <div className="preview">
            <button
              onClick={() =>
                rocketGroupRef.current && exportAllSTLs(rocketGroupRef.current)
              }
              className="ExportButton"
            >
              Export to STL
            </button>
            <RocketConfigModal />
            <button
              className="ExportButton-vectorial"
              onClick={() => {
                showAlert();
              }}
            >
              Program with Vectorial
            </button>
            <canvas className="webgl_canvas" ref={canvasRef}></canvas>
          </div>
          <div className="terminal">{terminalOutput}</div>
        </div>
      </div>
    </div>
  );
}

export default App;
