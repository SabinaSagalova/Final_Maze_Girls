Maze Screensaver — final project (First-person + Displacement walls + Neon pastel style)

How to build (macOS, Homebrew required):
1) Install dependencies:
   brew install cmake glfw glm pkg-config

2) Build:
   ./run.sh
   or:
   mkdir -p build
   cd build
   cmake ..
   make -j$(sysctl -n hw.ncpu)
   cd ..

3) Run:
   ./build/comp_graphs_maze

Controls:
- WASD: movement
- Mouse: look around
- ESC: toggle mouse capture
- E: toggle emissive highlights
- R: toggle rim/fresnel glow
- + / - : increase/decrease parallax displacement (heightScale)
- M: regenerate maze (random)
Screensaver mode: if no keyboard/mouse input for 10 seconds, the camera will smoothly fly in a circular path.

Design:
- Pastel + neon palette: pink / magenta / violet.
- Displacement implemented via Parallax Occlusion Mapping (POM) in the fragment shader.
- Emissive hot-spots + rim glow simulate bloom-like neon highlights.

If you face build/link errors:
- Ensure Homebrew installs are under /opt/homebrew (Apple Silicon) or /usr/local (Intel). Edit CMakeLists.txt include/link paths accordingly.
- If GLFW not found, run: cmake .. -DGLFW_INCLUDE_DIR=/opt/homebrew/include -DGLFW_LIBRARY=/opt/homebrew/lib/libglfw.dylib

Issues? Paste terminal errors here — I'll help.
