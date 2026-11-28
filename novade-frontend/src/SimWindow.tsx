import { useState, useEffect, useRef } from "react";
import * as THREE from "three";
import { invoke } from "@tauri-apps/api/core";
import { message } from "@tauri-apps/plugin-dialog";

import "./sim.css";

function Sim() {
  const [time, settime] = useState<number>(0);
  const [playing, setplaying] = useState<boolean>(false);
  const lastRef = useRef<number>(0);
  const [speed, setspeed] = useState<number>(1.0);
  const [max_time, setmax_time] = useState<number>(0);
  const [sim_step, setsim_step] = useState<number>(0.01);

  const canvasRef = useRef(null);
  const rocketRef = useRef<THREE.Group | null>(null);

  useEffect(() => {
    let cancelled = false;
    async function loadSim() {
      try {
        await invoke("load_sim");
        const step = await invoke<number>("get_timestep");
        const end = await invoke<number>("get_sim_end");
        if (cancelled) return;
        setsim_step(step);
        setmax_time(end);
      } catch (err) {
        if (cancelled) return;
        await message(String(err), {
          title: "Couldn't load simulation",
          kind: "error",
        });
      }
    }
    loadSim();
    return () => {
      cancelled = true;
    };
  }, []);

  // 3JS Init
  useEffect(() => {
    const canvas = canvasRef.current;
    if (!canvas) return;
    drawThree(canvas);
  }, []);

  async function drawThree(canvas: HTMLCanvasElement) {
    const scene = new THREE.Scene();
    scene.background = new THREE.Color(0x1a1a24);

    const renderer = new THREE.WebGLRenderer({
      canvas: canvas,
      antialias: true,
    });

    const width = canvas.clientWidth || window.innerWidth;
    const height = canvas.clientHeight || window.innerHeight;
    renderer.setSize(width, height, false);

    const camera = new THREE.PerspectiveCamera(60, width / height, 0.1, 1000);

    // Lights
    const ambientLight = new THREE.AmbientLight(0xffffff, 0.7);
    scene.add(ambientLight);

    const directionalLight = new THREE.DirectionalLight(0xffffff, 1.0);
    directionalLight.position.set(10, 20, 10);
    scene.add(directionalLight);

    // Ground (Green launchpad area)
    const planeGeo = new THREE.PlaneGeometry(200, 200);
    const planeMat = new THREE.MeshStandardMaterial({
      color: 0x3a5a40, // A nice natural deep green (you can tweak this hex code!)
      roughness: 0.8,
      metalness: 0.1,
    });
    const plane = new THREE.Mesh(planeGeo, planeMat);
    plane.rotation.x = -Math.PI / 2;
    scene.add(plane);

    // Rocket
    try {
      const res = await fetch(`./out.js`);
      console.log("Fetched!");
      const code = await res.text();
      const fn = new Function(
        "THREE",
        code.replace("export function", "function") +
          "\nreturn buildRocket(THREE);",
      );
      const rocket = fn(THREE);
      rocket.rotateX(Math.PI);
      rocket.position.y += 0.85;
      scene.add(rocket);

      // Save rocket ref.
      rocketRef.current = rocket;
    } catch (err) {
      console.error("Failed to load rocket:", err);
    }

    const cameraOffset = new THREE.Vector3(-1, 0.5, -1);

    // Animation loop runs smoothly without recreating anything
    function animate() {
      requestAnimationFrame(animate);

      if (rocketRef.current) {
        camera.position.copy(rocketRef.current.position).add(cameraOffset);
        camera.lookAt(rocketRef.current.position);
      }

      renderer.render(scene, camera);
    }

    animate();
  }

  // 2. Update rocket position/rotation whenever `time` changes
  useEffect(() => {
    if (!rocketRef.current) return;

    // TODO: Query your Rust/CSV data source here using `time`
  }, [time]);

  const clampNumber = (val: number, min: number, max: number) =>
    Math.min(Math.max(val, min), max);

  useEffect(() => {
    if (!playing) return;
    let id: number;
    lastRef.current = performance.now();
    const tick = (now: number) => {
      const dt = ((now - lastRef.current) * speed) / 1000;
      lastRef.current = now;
      settime((t) => clampNumber(t + dt, 0, max_time));
      id = requestAnimationFrame(tick);
    };
    id = requestAnimationFrame(tick);
    return () => cancelAnimationFrame(id);
  }, [playing, speed, max_time]);

  useEffect(() => {
    if (playing && time >= max_time) setplaying(false);
  }, [time, playing, max_time]);

  function step_time(mult: number) {
    settime((prevTime) =>
      clampNumber(prevTime + sim_step * mult, 0.0, max_time),
    );
  }

  function handle_speed_change(newSpeed: number) {
    let set_speed = clampNumber(newSpeed, 0.0, 1000.0);
    setspeed(set_speed);
  }

  const handleSliderChange = (event: React.ChangeEvent<HTMLInputElement>) => {
    settime(Number(event.target.value));
  };

  return (
    <div className="fullthingy">
      <div className="topbar"></div>
      <div className="maincontent">
        <div className="sidebar">
          <div className="sidenav">
            <button className="infobutton"></button>
            <button className="graphbutton"></button>
            <button className="homebutton"></button>
          </div>
          <div className="infopane">
            <h1 className="dataheader">Position</h1>
            <div className="position">
              <span className="axistitle">X</span>
              <span className="axistitle">Y</span>
              <span className="axistitle">Z</span>
              <span className="axisvalue">X.XXX</span>
              <span className="axisvalue">Y.YYY</span>
              <span className="axisvalue">Z.ZZZ</span>
            </div>
            <h1 className="dataheader">Velocity</h1>
            <div className="velocity">
              <span className="axistitle">X</span>
              <span className="axistitle">Y</span>
              <span className="axistitle">Z</span>
              <span className="axisvalue">X.XXX</span>
              <span className="axisvalue">Y.YYY</span>
              <span className="axisvalue">Z.ZZZ</span>
            </div>
            <h1 className="dataheader">Rotation</h1>
            <div className="rotation">
              <span className="axistitle">X</span>
              <span className="axistitle">Y</span>
              <span className="axistitle">Z</span>
              <span className="axisvalue">X.XXX</span>
              <span className="axisvalue">Y.YYY</span>
              <span className="axisvalue">Z.ZZZ</span>
            </div>
          </div>
          <div className="graphpane">
            <div className="xDropdown">
              <button className="dropbtn">X-Axis</button>
              <div className="options">
                <span className="dropdownoption">Time</span>
                <span className="dropdownoption">All</span>
                <span className="dropdownoption">Other</span>
                <span className="dropdownoption">CSV</span>
                <span className="dropdownoption">Things</span>
              </div>
            </div>
            <div className="yDropdown">
              <button className="dropbtn">Y-Axis</button>
              <div className="options">
                <span className="dropdownoption">Time</span>
                <span className="dropdownoption">All</span>
                <span className="dropdownoption">Other</span>
                <span className="dropdownoption">CSV</span>
                <span className="dropdownoption">Things</span>
              </div>
            </div>
            <canvas className="GraphCanvas"></canvas>
          </div>
        </div>
        <canvas ref={canvasRef} className="ThreeCanvas"></canvas>
      </div>
      <div className="timeline">
        <div className="controls">
          <button className="stepb" onClick={() => step_time(-1)}></button>
          <button
            className="pause"
            onClick={() => setplaying((p) => !p)}
          ></button>
          <button className="stepf" onClick={() => step_time(1)}></button>
          <input
            type="number"
            className="speed"
            value={speed}
            onChange={(e) => handle_speed_change(Number(e.target.value))}
          />
        </div>
        <input
          type="range"
          className="simtimeline"
          min={0}
          max={max_time}
          value={time}
          onChange={handleSliderChange}
          step={sim_step}
        />
        <span className="time">T = {time.toFixed(3)}</span>
      </div>
    </div>
  );
}

export default Sim;
