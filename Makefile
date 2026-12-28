.DEFAULT_GOAL := build
MODE ?= debug
ifeq ($(MODE),release)
FLAGS := --release
else ifeq ($(MODE),debug)
FLAGS := --dev
else
$(error MODE must be debug or release)
endif
OUT := build/$(MODE)
# Use Blood's own incremental dependency tracking, including package and C inputs.
.PHONY: build editor empire official check test lint probe smoke bench
build:
	mkdir -p $(OUT)
	blood build $(FLAGS) kairo.main -o $(OUT)/kairo
editor:
	mkdir -p $(OUT)
	blood build $(FLAGS) kairo.editor.main -o $(OUT)/kairo-editor
empire:
	mkdir -p $(OUT)
	blood build $(FLAGS) kairo.empire.main -o $(OUT)/kairo-empire
official: probe check test build editor empire lint
probe:
	mkdir -p build
	blood build kairo.probe.main -o build/hello-blood
	build/hello-blood
check:
	blood check
test:
	blood test $(FLAGS) --all-reaching --engine native
lint:
	blood lint
smoke: build editor empire
	KAIRO_DEMO=1 KAIRO_OFFSCREEN=1 KAIRO_FRAMES=3 KAIRO_CAPTURE=build/triangle.ppm $(OUT)/kairo
	python3 tools/check_frame.py triangle build/triangle.ppm build/triangle.png
	KAIRO_FIXED=1 KAIRO_OFFSCREEN=1 KAIRO_CAPTURE=build/first.ppm $(OUT)/kairo
	KAIRO_FIXED=1 KAIRO_OFFSCREEN=1 KAIRO_FRAMES=90 KAIRO_CAPTURE=build/cube.ppm $(OUT)/kairo
	python3 tools/check_frame.py cube build/cube.ppm build/cube.png build/first.ppm
	KAIRO_DEMO=2 KAIRO_PICK=1 KAIRO_FIXED=1 KAIRO_OFFSCREEN=1 KAIRO_FRAMES=90 KAIRO_CAPTURE=build/sandbox.ppm $(OUT)/kairo
	python3 tools/check_frame.py sandbox build/sandbox.ppm build/sandbox.png
	KAIRO_DEMO=2 KAIRO_NORMALS=1 KAIRO_FIXED=1 KAIRO_OFFSCREEN=1 KAIRO_FRAMES=90 KAIRO_CAPTURE=build/normals.ppm $(OUT)/kairo
	python3 tools/check_frame.py normals build/normals.ppm build/normals.png
	KAIRO_DEMO=3 KAIRO_OFFSCREEN=1 KAIRO_FIXED=1 KAIRO_WIDTH=1600 KAIRO_HEIGHT=1000 KAIRO_CAPTURE=build/apartment.ppm $(OUT)/kairo
	python3 tools/check_frame.py apartment build/apartment.ppm build/apartment.png
	KAIRO_DEMO=4 KAIRO_OFFSCREEN=1 KAIRO_FIXED=1 KAIRO_WIDTH=1920 KAIRO_HEIGHT=1080 KAIRO_FRAMES=90 KAIRO_CAPTURE=build/grid.ppm $(OUT)/kairo
	python3 tools/check_frame.py grid build/grid.ppm build/grid.png
	KAIRO_OFFSCREEN=1 KAIRO_FIXED=1 KAIRO_PICK=1 KAIRO_WIDTH=1440 KAIRO_HEIGHT=900 KAIRO_CAPTURE=build/editor.ppm $(OUT)/kairo-editor
	python3 tools/check_frame.py editor build/editor.ppm build/editor.png
	KAIRO_OFFSCREEN=1 KAIRO_FIXED=1 KAIRO_WIDTH=1440 KAIRO_HEIGHT=900 KAIRO_CAPTURE=build/empire.ppm $(OUT)/kairo-empire
	python3 tools/check_frame.py empire build/empire.ppm build/empire.png
	python3 tools/check_lifecycle.py $(OUT)/kairo

.PHONY: bench
bench:
	$(MAKE) MODE=release build
	KAIRO_HEADLESS=1 KAIRO_FRAMES=600 KAIRO_ENTITIES=10000 build/release/kairo
	KAIRO_OFFSCREEN=1 KAIRO_FIXED=1 KAIRO_FRAMES=600 KAIRO_DEMO=1 build/release/kairo
	KAIRO_OFFSCREEN=1 KAIRO_FIXED=1 KAIRO_FRAMES=600 build/release/kairo
	KAIRO_OFFSCREEN=1 KAIRO_FIXED=1 KAIRO_FRAMES=600 KAIRO_DEMO=2 KAIRO_WIDTH=1920 KAIRO_HEIGHT=1080 build/release/kairo
	KAIRO_OFFSCREEN=1 KAIRO_FIXED=1 KAIRO_FRAMES=600 KAIRO_DEMO=3 KAIRO_WIDTH=1920 KAIRO_HEIGHT=1080 build/release/kairo
	KAIRO_OFFSCREEN=1 KAIRO_FIXED=1 KAIRO_FRAMES=600 KAIRO_DEMO=4 KAIRO_WIDTH=1920 KAIRO_HEIGHT=1080 build/release/kairo
.DELETE_ON_ERROR:

.PHONY: window-test probe-sdl3 probe-sdl3-backend
window-test: build editor empire
	xvfb-run -a -s "-screen 0 1280x800x24" python3 tools/check_window.py $(OUT)/kairo
	xvfb-run -a -s "-screen 0 1280x800x24" python3 tools/check_editor.py $(OUT)/kairo-editor
	xvfb-run -a -s "-screen 0 1280x800x24" python3 tools/check_empire.py $(OUT)/kairo-empire
probe-sdl3:
	mkdir -p build
	glslc probes/sdl3_triangle.vert -o build/sdl3_triangle.vert.spv
	glslc probes/sdl3_triangle.frag -o build/sdl3_triangle.frag.spv
	clang -std=c11 -Wall -Wextra probes/sdl3_gpu.c -lSDL3 -o build/sdl3-probe
	build/sdl3-probe build/sdl3_triangle.vert.spv build/sdl3_triangle.frag.spv build/sdl3_triangle.ppm
	python3 tools/check_frame.py triangle build/sdl3_triangle.ppm build/sdl3_triangle.png
probe-sdl3-backend:
	mkdir -p build/sdl3
	glslc shaders/sdl3/forward.vert -o build/sdl3/forward.vert.spv
	glslc shaders/sdl3/forward.frag -o build/sdl3/forward.frag.spv
	glslc shaders/sdl3/shadow.vert -o build/sdl3/shadow.vert.spv
	glslc shaders/sdl3/shadow.frag -o build/sdl3/shadow.frag.spv
	glslc shaders/sdl3/ui.vert -o build/sdl3/ui.vert.spv
	glslc shaders/sdl3/ui.frag -o build/sdl3/ui.frag.spv
	clang -std=c11 -Wall -Wextra native/sdl3_backend.c probes/sdl3_engine_check.c -lm -lSDL3 -o build/sdl3-engine-check
	SDL_VIDEODRIVER=offscreen build/sdl3-engine-check
	python3 tools/check_frame.py triangle build/sdl3_backend_tri.ppm build/sdl3_backend_tri.png
	python3 -c 'from PIL import Image; Image.open("build/sdl3_backend_scene.ppm").save("build/sdl3_backend_scene.png")'
