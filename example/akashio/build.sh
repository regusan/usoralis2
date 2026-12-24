#!/usr/bin/env bash
set -eu
cd "$(dirname "$0")"
: "${US2_ROOT:=$(cd ../.. && pwd)}"
: "${CXX:=g++-16}"
: "${GLM_ROOT:=$US2_ROOT/third_party/glm}"
"$CXX" -std=c++26 -freflection -O3 -ffp-contract=off -DNDEBUG -static-libstdc++ -static-libgcc -pthread -I"$US2_ROOT/include" -I"$GLM_ROOT" main.cpp "$US2_ROOT/src/Renderer.cpp" -o akashio
