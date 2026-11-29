import React, { useState, useEffect } from "react";
import "./app.css";
import { invoke } from "@tauri-apps/api/core";
import { message } from "@tauri-apps/plugin-dialog";
import { useNavigate } from "react-router-dom";
interface PidConfig {
  kp: string;
  ki: string;
  kd: string;
  max: string;
  min: string;
}

const sessionValues = new Map<string, unknown>();

function useSessionState<T>(key: string, initial: T) {
  const [value, setValue] = useState<T>(() =>
    sessionValues.has(key) ? (sessionValues.get(key) as T) : initial,
  );
  useEffect(() => {
    sessionValues.set(key, value);
  }, [key, value]);
  return [value, setValue] as const;
}

export const RocketConfigModal: React.FC = () => {
  const [isOpen, setIsOpen] = useState<boolean>(false);
  const [activeTab, setActiveTab] = useState<string>("tab-basics");
  const [isRunning, setIsRunning] = useState<boolean>(false);
  const navigate = useNavigate();

  const [controlMechanism, setControlMechanism] = useSessionState<string>(
    "controlMechanism",
    "--fin-control",
  );
  const [totalTime, setTotalTime] = useSessionState<string>("totalTime", "30.0");
  const [timeStep, setTimeStep] = useSessionState<string>("timeStep", "0.01");
  const [windX, setWindX] = useSessionState<string>("windX", "0.0");
  const [windY, setWindY] = useSessionState<string>("windY", "5.0");

  const [pidX, setPidX] = useSessionState<PidConfig>("pidX", {
    kp: "0.5",
    ki: "0.05",
    kd: "0.1",
    max: "0.13",
    min: "-0.13",
  });
  const [pidZ, setPidZ] = useSessionState<PidConfig>("pidZ", {
    kp: "0.5",
    ki: "0.05",
    kd: "0.1",
    max: "0.13",
    min: "-0.13",
  });
  const [pidRoll, setPidRoll] = useSessionState<PidConfig>("pidRoll", {
    kp: "0.5",
    ki: "0.05",
    kd: "0.1",
    max: "0.13",
    min: "-0.13",
  });

  const getConfigString = (): string => {
    const formatPid = (p: PidConfig) =>
      `${p.kp} ${p.ki} ${p.kd} ${p.max} ${p.min}`;

    return `--total-time ${totalTime} --time-step ${timeStep} --wind-speed ${windX} ${windY} --pid-x ${formatPid(pidX)} --pid-z ${formatPid(pidZ)} --pid-roll ${formatPid(pidRoll)} ${controlMechanism}`;
  };

  async function runSimulation() {
    const pidValues = [pidX, pidZ, pidRoll].flatMap((p) => Object.values(p));
    const values = [totalTime, timeStep, windX, windY, ...pidValues];
    if (values.some((v) => v.trim() === "" || !Number.isFinite(Number(v)))) {
      await message("Every simulation setting needs a number.", {
        title: "Invalid configuration",
        kind: "error",
      });
      return;
    }

    setIsRunning(true);
    try {
      await invoke("run_simulation", { flags: getConfigString() });
      navigate("/sim");
    } catch (err) {
      await message(String(err), { title: "Simulation failed", kind: "error" });
    } finally {
      setIsRunning(false);
    }
  }

  const handlePidChange = (
    axis: "x" | "z" | "roll",
    field: keyof PidConfig,
    value: string,
  ) => {
    if (axis === "x") setPidX((prev) => ({ ...prev, [field]: value }));
    if (axis === "z") setPidZ((prev) => ({ ...prev, [field]: value }));
    if (axis === "roll") setPidRoll((prev) => ({ ...prev, [field]: value }));
  };

  return (
    <div className="sim-config-wrapper">
      <button className="ExportButton-below" onClick={() => setIsOpen(true)}>
        Configure Simulation
      </button>
      <button
        className="ExportButton-below-second"
        onClick={() => runSimulation()}
        disabled={isRunning}
      >
        {isRunning ? "Simulating..." : "Simulate"}
      </button>

      <div className={`modal-overlay ${isOpen ? "active" : ""}`}>
        <div className="modal-container">
          <div className="modal-header">
            <h2>Simulation Configuration</h2>
            <button className="close-btn" onClick={() => setIsOpen(false)}>
              &times;
            </button>
          </div>

          <div className="modal-body">
            {/* Sidebar Navigation */}
            <div className="config-sidebar">
              <button
                className={`nav-btn ${activeTab === "tab-basics" ? "active" : ""}`}
                onClick={() => setActiveTab("tab-basics")}
              >
                Basics
              </button>
              <button
                className={`nav-btn ${activeTab === "tab-sim" ? "active" : ""}`}
                onClick={() => setActiveTab("tab-sim")}
              >
                Simulation Settings
              </button>

              <div className="nav-section-title">Controller</div>
              <button
                className={`nav-btn sub-item ${activeTab === "tab-pid-x" ? "active" : ""}`}
                onClick={() => setActiveTab("tab-pid-x")}
              >
                PID X-Axis
              </button>
              <button
                className={`nav-btn sub-item ${activeTab === "tab-pid-z" ? "active" : ""}`}
                onClick={() => setActiveTab("tab-pid-z")}
              >
                PID Z-Axis
              </button>
              <button
                className={`nav-btn sub-item ${activeTab === "tab-pid-roll" ? "active" : ""}`}
                onClick={() => setActiveTab("tab-pid-roll")}
              >
                PID Roll-Axis
              </button>

              <div className="nav-section-title" style={{ marginTop: "8px" }}>
                System
              </div>
              <button
                className={`nav-btn ${activeTab === "tab-advanced" ? "active" : ""}`}
                onClick={() => setActiveTab("tab-advanced")}
              >
                Advanced
              </button>
            </div>

            <div
              className={`content-pane ${activeTab === "tab-basics" ? "active" : ""}`}
            >
              <h3>Basic Parameters</h3>
              <div className="pane-desc">
                Core setup options for your rocket flight profile.
              </div>

              <div className="form-group">
                <label>Control Mechanism</label>
                <select
                  value={controlMechanism}
                  onChange={(e) => setControlMechanism(e.target.value)}
                >
                  <option value="--fin-control">
                    Fin Actuation (--fin-control)
                  </option>
                  <option value="--tvc-control">
                    Thrust Vector Control (--tvc-control)
                  </option>
                </select>
              </div>
              <div className="form-group">
                <label>Total Time (seconds)</label>
                <input
                  type="number"
                  className="form-control"
                  value={totalTime}
                  step="0.1"
                  onChange={(e) => setTotalTime(e.target.value)}
                />
              </div>
            </div>

            <div
              className={`content-pane ${activeTab === "tab-sim" ? "active" : ""}`}
            >
              <h3>Environment Settings</h3>
              <div className="pane-desc">
                Configure atmospheric conditions and external forces.
              </div>

              <div className="form-group">
                <label>Wind Speed X, Y (m/s)</label>
                <div className="row-inputs">
                  <div className="input-col">
                    <label>X Wind</label>
                    <input
                      type="number"
                      className="form-control"
                      value={windX}
                      step="0.1"
                      onChange={(e) => setWindX(e.target.value)}
                    />
                  </div>
                  <div className="input-col">
                    <label>Y Wind</label>
                    <input
                      type="number"
                      className="form-control"
                      value={windY}
                      step="0.1"
                      onChange={(e) => setWindY(e.target.value)}
                    />
                  </div>
                </div>
              </div>
            </div>

            {/* Helper function to render PID forms cleanly */}
            {/* 3. PID X-Axis Pane */}
            <PidPane
              title="PID X-Axis"
              desc="PID controller parameters for the X stabilization axis."
              isActive={activeTab === "tab-pid-x"}
              data={pidX}
              onChange={(field, val) => handlePidChange("x", field, val)}
            />

            {/* 4. PID Z-Axis Pane */}
            <PidPane
              title="PID Z-Axis"
              desc="PID controller parameters for the Z stabilization axis."
              isActive={activeTab === "tab-pid-z"}
              data={pidZ}
              onChange={(field, val) => handlePidChange("z", field, val)}
            />

            {/* 5. PID Roll-Axis Pane */}
            <PidPane
              title="PID Roll-Axis"
              desc="PID controller parameters for the Roll stabilization axis."
              isActive={activeTab === "tab-pid-roll"}
              data={pidRoll}
              onChange={(field, val) => handlePidChange("roll", field, val)}
            />

            {/* 6. Advanced Pane */}
            <div
              className={`content-pane ${activeTab === "tab-advanced" ? "active" : ""}`}
            >
              <h3>Advanced Settings</h3>
              <div className="pane-desc">
                Low-level solver configuration parameters.
              </div>

              <div className="form-group">
                <label>Time Step (seconds)</label>
                <input
                  type="number"
                  className="form-control"
                  value={timeStep}
                  step="0.001"
                  onChange={(e) => setTimeStep(e.target.value)}
                />
              </div>
            </div>
          </div>

          {/* Footer Output */}
          <div className="modal-footer">
            <span className="output-label">Generated Config String</span>
            <div className="output-string">{getConfigString()}</div>
          </div>
        </div>
      </div>
    </div>
  );
};

/* Reusable Sub-Component for the distinct PID panes */
interface PidPaneProps {
  title: string;
  desc: string;
  isActive: boolean;
  data: PidConfig;
  onChange: (field: keyof PidConfig, val: string) => void;
}

const PidPane: React.FC<PidPaneProps> = ({
  title,
  desc,
  isActive,
  data,
  onChange,
}) => {
  if (!isActive) return null;

  return (
    <div className="content-pane active">
      <h3>{title}</h3>
      <div className="pane-desc">{desc}</div>

      <div className="form-group">
        <label>Gains (Row 1)</label>
        <div className="row-inputs">
          <div className="input-col">
            <label>Proportional (Kp)</label>
            <input
              type="number"
              className="form-control"
              value={data.kp}
              step="0.01"
              onChange={(e) => onChange("kp", e.target.value)}
            />
          </div>
          <div className="input-col">
            <label>Integral (Ki)</label>
            <input
              type="number"
              className="form-control"
              value={data.ki}
              step="0.01"
              onChange={(e) => onChange("ki", e.target.value)}
            />
          </div>
          <div className="input-col">
            <label>Derivative (Kd)</label>
            <input
              type="number"
              className="form-control"
              value={data.kd}
              step="0.01"
              onChange={(e) => onChange("kd", e.target.value)}
            />
          </div>
        </div>
      </div>

      <div className="form-group" style={{ marginTop: "20px" }}>
        <label>Actuation Limits (Row 2)</label>
        <div className="row-inputs">
          <div className="input-col">
            <label>Maximum Actuation</label>
            <input
              type="number"
              className="form-control"
              value={data.max}
              step="0.01"
              onChange={(e) => onChange("max", e.target.value)}
            />
          </div>
          <div className="input-col">
            <label>Minimum Actuation</label>
            <input
              type="number"
              className="form-control"
              value={data.min}
              step="0.01"
              onChange={(e) => onChange("min", e.target.value)}
            />
          </div>
        </div>
      </div>
    </div>
  );
};
