CC ?= cc
CFLAGS ?= -O2
FLAGS = -std=c11 -D_POSIX_C_SOURCE=200809L -Wall -Wextra -Wpedantic -Iinclude $(CFLAGS)
GTK = `pkg-config --cflags --libs gtk+-3.0 cairo`
COMMON = src/system/event.c
CORE = src/system/manager.c src/core/anonymous.c src/core/pipeline.c src/core/errors.c
PEER = src/core/peer.c
UI = src/gui/window.c src/controllers/controller.c src/visualization/canvas.c src/gui/monitor.c
HEADERS = include/ipc.h include/peer.h
all: bin/ipc_worker bin/ipc_studio bin/ipc_fifo_peer
core: bin/ipc_worker
bin/ipc_worker: src/workers/worker.c $(COMMON) $(CORE) include/ipc.h
	mkdir -p bin
	$(CC) $(FLAGS) -o $@ src/workers/worker.c $(COMMON) $(CORE)
bin/ipc_studio: src/main.c $(UI) $(COMMON) $(PEER) $(HEADERS) include/app.h
	mkdir -p bin
	$(CC) $(FLAGS) -o $@ src/main.c $(UI) $(COMMON) $(PEER) $(GTK) -lm
bin/ipc_fifo_peer: src/gui/peer_window.c $(PEER) $(COMMON) $(HEADERS)
	mkdir -p bin
	$(CC) $(FLAGS) -o $@ src/gui/peer_window.c $(PEER) $(COMMON) $(GTK)
bin/test_core: tests/test_core.c $(COMMON) $(PEER) $(HEADERS)
	mkdir -p bin
	$(CC) $(FLAGS) -o $@ tests/test_core.c $(COMMON) $(PEER)
run: all
	./bin/ipc_studio
debug:
	$(MAKE) clean
	$(MAKE) CFLAGS="-g -O0" all
test-core: core bin/test_core
	./bin/test_core
bin/test_gui: tests/test_gui.c $(UI) $(COMMON) $(PEER) $(HEADERS) include/app.h
	mkdir -p bin
	$(CC) $(FLAGS) -o $@ tests/test_gui.c $(UI) $(COMMON) $(PEER) $(GTK) -lm
test: all test-core bin/test_gui
	@if [ -n "$$DISPLAY" ]; then G_DEBUG=fatal-warnings ./bin/test_gui; else echo "SKIP GTK (DISPLAY unset)"; fi
check-env:
	sh scripts/check_environment.sh
clean:
	rm -f bin/ipc_worker bin/ipc_fifo_peer bin/ipc_studio bin/test_core bin/test_gui
.PHONY: all run debug clean check-env test test-core core
