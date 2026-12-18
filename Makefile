DIRECTORIES := module1-zohaib module2-yasir module3-242788 common app tests experiments logs xv6 docs
FILES := LICENSE README.md .gitignore Makefile

CXX := g++
CPPFLAGS := -D_POSIX_C_SOURCE=200809L
CXXFLAGS := -std=c++17 -Wall -Wextra -Wpedantic -pthread
MODULES := collector parser storage
vpath %.cpp module1-zohaib module2-yasir module3-242788
PARENTS := $(addprefix build/,$(MODULES))
WORKERS := $(addsuffix _worker,$(PARENTS))

.PHONY: all help check test-m1 clean run test-m2 test-m3 test-m4 test-m5 experiments graphs test-m6

all: $(PARENTS) $(WORKERS) build/launcher

run: all
	sh run.sh

help:
	@echo "make pause-experiment   Measure individual and group stopping times"
	@echo "make test-extra         Run M1–M7 and pause/resume tests"
	@echo "make gui          Build Qt dashboard and pipeline"
	@echo "make run-gui      Open the Qt dashboard"
	@echo "make test-m7      Run M1–M6 and offscreen dashboard integration"
	@echo "make experiments  Recompute M6 CSVs and print worked traces"
	@echo "make graphs       Regenerate CSVs and SVG graphs"
	@echo "make test-m6      Run M1 through M6 tests"
	@echo "make test-m5  Run M1 through M5 and synchronization tests"
	@echo "make run      Launch the sample pipeline"
	@echo "make test-m2  Run process and IPC tests"
	@echo "make test-m3  Run process, IPC and signal tests"
	@echo "make test-m4  Run M1 through M4 and repeated thread workloads"
	@echo "make          Build all three parents and workers"
	@echo "make check    Verify foundation files and directory placeholders"
	@echo "make test-m1  Build and test process management"
	@echo "make clean    Remove generated binaries and objects"

clean:
	$(RM) -r build/gui build/qmake
	$(RM) build/group_test build/pause_experiment $(PARENTS) $(WORKERS) build/process.o build/ipc.o build/signals.o build/threads.o build/queue.o build/sync.o build/scheduling.o build/ipc_test build/launcher build/flush_failure build/thread_injection build/sync_test build/sync_injection build/experiments build/algorithms_test

build:
	mkdir -p build

COMMON := build/process.o build/ipc.o build/signals.o build/threads.o build/queue.o build/sync.o build/scheduling.o
HEADERS := common/pause.h common/dashboard.h  common/process.h common/ipc.h common/signals.h common/threads.h common/queue.h common/sync.h common/options.h common/scheduling.h

build/%.o: common/%.cpp $(HEADERS) | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -c $< -o $@

$(PARENTS): build/%: %.cpp $(COMMON) $(HEADERS) | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(COMMON) -o $@

$(WORKERS): build/%_worker: %_worker.cpp $(COMMON) $(HEADERS) | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< $(COMMON) -o $@

test-m1: all
	@CXX="$(CXX)" CPPFLAGS="$(CPPFLAGS)" CXXFLAGS="$(CXXFLAGS)" timeout 60 sh tests/test_m1.sh

check:
	@set -e; for file in $(FILES); do \
		test -s "$$file" || { echo "Missing or empty: $$file"; exit 1; }; \
	done
	@for dir in $(DIRECTORIES); do \
		test -f "$$dir/.gitkeep" || { echo "Missing: $$dir/.gitkeep"; exit 1; }; \
	done
	@echo "Foundation check passed."

build/ipc_test: tests/ipc_test.cpp build/ipc.o build/signals.o common/ipc.h | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< build/ipc.o build/signals.o -Wl,--wrap=read,--wrap=write -o $@

test-m2: test-m1 build/ipc_test
	timeout 15 build/ipc_test
	timeout 60 sh tests/test_m2.sh

build/launcher: launcher.cpp common/group.h common/pause.h common/options.h build/signals.o common/signals.h | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< build/signals.o -o $@

build/flush_failure: module3-242788/storage.cpp tests/flush_failure.cpp $(COMMON) $(HEADERS) | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< tests/flush_failure.cpp $(COMMON) -Wl,--wrap=fsync -o $@

test-m3: test-m2 build/flush_failure
	timeout 60 sh tests/test_m3.sh

build/thread_injection: module1-zohaib/collector.cpp tests/thread_injection.cpp $(COMMON) $(HEADERS) | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< tests/thread_injection.cpp $(COMMON) -Wl,--wrap=pthread_create,--wrap=write -o $@

test-m4: test-m3 build/thread_injection
	timeout 120 sh tests/test_m4.sh

build/storage build/flush_failure: module3-242788/cache.h

build/sync_test: tests/sync_test.cpp build/queue.o build/sync.o build/scheduling.o common/queue.h common/sync.h module3-242788/cache.h | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< build/queue.o build/sync.o build/scheduling.o -Wl,--wrap=sem_post -o $@

SYNC_WRAPS := pthread_mutex_init pthread_mutex_destroy sem_init sem_destroy sem_wait sem_timedwait write kill
build/sync_injection: module1-zohaib/collector.cpp tests/sync_injection.cpp $(COMMON) $(HEADERS) | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< tests/sync_injection.cpp $(COMMON) $(foreach f,$(SYNC_WRAPS),-Wl,--wrap=$(f)) -o $@

test-m5: test-m4 build/sync_test build/sync_injection
	timeout 30 build/sync_test
	timeout 90 sh tests/test_m5.sh

build/experiments: experiments/run.cpp build/scheduling.o build/sync.o module3-242788/cache.h | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< build/scheduling.o build/sync.o -o $@

experiments: build/experiments
	./build/experiments

graphs: experiments
	python3 experiments/plot.py
	cp experiments/graphs/*.svg graphs/

build/algorithms_test: tests/algorithms_test.cpp build/scheduling.o build/sync.o module3-242788/cache.h common/options.h | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< build/scheduling.o build/sync.o -o $@

test-m6: test-m5 build/algorithms_test graphs
	timeout 15 build/algorithms_test
	timeout 30 python3 tests/check_results.py
	timeout 100 python3 tests/test_m6.py
	B7_COLLECTOR=rr B7_QUANTUM=2 B7_PARSER=priority B7_CACHE=lru timeout 60 sh tests/test_m3.sh

.PHONY: gui run-gui test-m7
gui: all
	cmake -S app -B build/gui -DCMAKE_BUILD_TYPE=Release
	+cmake --build build/gui

run-gui: gui
	./build/gui/dashboard

test-m7: test-m6 gui
	QT_QPA_PLATFORM=offscreen timeout 90 build/gui/dashboard_test

.PHONY: pause-experiment test-extra
build/pause_experiment: extra-feature/pause.cpp common/group.h common/pause.h | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< -o $@

pause-experiment: build/pause_experiment
	timeout 180 ./build/pause_experiment
	python3 experiments/plot.py
	cp experiments/graphs/*.svg graphs/
	cat experiments/pause_results.csv

build/group_test: tests/group_test.cpp common/group.h common/pause.h build/signals.o | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $< build/signals.o -Wl,--wrap=killpg -o $@

test-extra: test-m7 build/group_test build/pause_experiment
	./build/group_test
	timeout 120 python3 tests/test_pause.py
