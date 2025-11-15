#!/bin/bash
# Run the Maze Screensaver (build must be done)
cd "$(dirname "$0")"
if [ ! -f build/comp_graphs_maze ]; then
  echo "Binary not found. Building..."
  mkdir -p build
  cd build
  cmake ..
  make -j$(sysctl -n hw.ncpu)
  cd ..
fi
echo "Running..."
./build/comp_graphs_maze
