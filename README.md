# 🌌 3D Black Hole Gravity Simulation

A real-time **3D gravitational simulation** written in **C using SDL2 and OpenGL**.

Particles orbit a central black hole using Newtonian gravity while the player can freely move through space with FPS-style camera controls.

---

## ✨ Features

- ⚫ Central black hole
- ⭐ Thousands of orbiting particles
- 🧲 Newtonian gravitational simulation
- 🎮 Free camera movement (FPS style)
- 🖱 Mouse look
- ⚡ Adjustable particle count in real time

---

## 🎮 Controls

| Key | Action |
|----|----|
| W A S D | Move camera |
| Space | Move up |
| Ctrl | Move down |
| Mouse | Look around |
| ↑ | Increase particle count |
| ↓ | Decrease particle count |
| ESC | Exit simulation |

---

## 🛠 Built With

- **C**
- **SDL2**
- **OpenGL**
- **GLU**

---

## ⚙️ Compile

On **MSYS2 / MinGW**:

```bash
gcc blackhole3d.c -o blackhole3d -lmingw32 -lSDL2main -lSDL2 -lopengl32 -lglu32 -lm