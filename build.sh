#!/bin/bash

mkdir -p build
cmake -g "Ninja" -S . -B build
cmake --build build
./build/hsm_demo