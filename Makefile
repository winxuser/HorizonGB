CC ?= cc
CFLAGS ?= -O2 -std=c11 -Wall -Wextra -Wpedantic
CPPFLAGS += -Iinclude
CORE := $(wildcard source/core/*.c)
.PHONY: all test clean 3ds preview sanitize
all: build/horizongb
build:
	mkdir -p $@
build/horizongb: $(CORE) source/platform/desktop.c include/hgb.h source/core/internal.h | build
	$(CC) $(CPPFLAGS) $(CFLAGS) $(CORE) source/platform/desktop.c -o $@
build/tests: $(CORE) tests/test_core.c source/frontend/library.c include/hgb_frontend.h include/hgb.h source/core/internal.h | build
	$(CC) $(CPPFLAGS) $(CFLAGS) $(CORE) source/frontend/library.c tests/test_core.c -o $@
test: build/tests
	./build/tests
3ds:
	$(MAKE) -f Makefile.3ds
clean:
	rm -rf build build-3ds HorizonGB.3dsx HorizonGB.elf HorizonGB.smdh

# Host-only renderer smoke test. The shim is NOT linked into the actual 3DS app.
build/mock-ui: $(CORE) source/frontend/library.c source/platform/3ds.c tests/mock_3ds/preview.c tests/mock_3ds/3ds.h | build
	$(CC) $(CPPFLAGS) -Itests/mock_3ds $(CFLAGS) $(CORE) source/frontend/library.c tests/mock_3ds/preview.c -o $@
preview: build/mock-ui
	python3 tests/make_demo.py build/demo.gbc --gbc
	./build/mock-ui
	@echo "Preview images: build/library-top.ppm, build/library-bottom.ppm, build/game-top.ppm, build/game-bottom.ppm"
sanitize: | build
	$(CC) $(CPPFLAGS) -std=c11 -g -O1 -fsanitize=address,undefined -fno-omit-frame-pointer $(CORE) source/frontend/library.c tests/test_core.c -o build/tests-sanitize
	./build/tests-sanitize

.PHONY: test-batch
test-batch: | build
	$(CC) $(CPPFLAGS) $(CFLAGS) $(CORE) tests/test_batch.c -o build/test-batch
	./build/test-batch

.PHONY: test-display
test-display: | build
	$(CC) $(CPPFLAGS) -Itests/mock_3ds $(CFLAGS) $(CORE) source/frontend/library.c tests/mock_3ds/display.c -o build/display
	./build/display

.PHONY: test-motion
test-motion: | build
	$(CC) $(CPPFLAGS) $(CFLAGS) $(CORE) tests/test_motion.c -Wl,--wrap=rename -o build/test-motion
	./build/test-motion
