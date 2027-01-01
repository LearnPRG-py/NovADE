# NovADE

🚀🔥🧑‍🚀

NovADE is an IDE for aerospace. You describe a rocket in code, see it rendered in 3D, and analyze how it will fly, all in one app.

ADE in fact stands for Aerospace Development Environment!

It is made up of:

- **Backend (C++)**: the parser and physics.
  - **Rocket++**: a small language (`.rpp`) for describing rockets, including nose cones, body tubes, fins and motors. It compiles to a three.js model.
  - **Flight analysis**: calculates mass, center of gravity, center of pressure and stability from the design.
  - **NovaSim**: a flight simulator with thrust vector control and fin control.
- **Middleware (Rust, Tauri)**: connects the frontend to the backend. It runs the Rocket++ compiler and NovaSim, then loads the simulation results for playback.
- **Frontend (React, three.js)**: the editor, 3D viewer and simulation window.

## Work to do

1. Improve the angular models accuracy a bit more - while it works it could be better!
2. Bug testing and bug busting for the C++ and the frontend
3. Improve integration with vectorial sometime going forward - maybe even full avionics code generation??
4. Stop relying on filesystems!!!
