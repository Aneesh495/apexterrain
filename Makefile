BUILD ?= build
CXX ?= clang++
CXXFLAGS ?= -O3 -std=c++23 -Wall -Wextra -Wpedantic -Wshadow -ffp-contract=off
CPPFLAGS += -Iinclude
.DEFAULT_GOAL := build
.PHONY: bootstrap doctor
bootstrap: doctor
doctor:
	@$(CXX) --version | head -1
	@uname -sm
	@pkg-config --modversion raylib
	@df -k .

CORE := track vehicle vehicles tire driveline race ai campaign storage
GAME := game audio menus hud presentation
CORE_OBJECTS := $(CORE:%=$(BUILD)/%.o)
GAME_OBJECTS := $(GAME:%=$(BUILD)/%.o)
RAYLIB_CFLAGS := $(shell pkg-config --cflags raylib 2>/dev/null)
RAYLIB_LIBS := $(shell pkg-config --libs raylib 2>/dev/null)
ifeq ($(shell uname -s),Darwin)
RAYLIB_LIBS := $(shell pkg-config --variable=libdir raylib 2>/dev/null)/libraylib.a -framework Cocoa -framework OpenGL -framework IOKit -framework CoreVideo -framework CoreAudio -framework AudioToolbox -framework CoreFoundation -framework QuartzCore -framework Metal
endif

.PHONY: build race demo
build: $(BUILD)/gravel-circuit
race: $(BUILD)/gravel-circuit
	$(BUILD)/gravel-circuit
demo: race

$(BUILD)/.ready:
	mkdir -p $(BUILD)
	touch $@

$(GAME_OBJECTS): CPPFLAGS += $(RAYLIB_CFLAGS)
$(BUILD)/%.o: src/%.cpp | $(BUILD)/.ready
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -MMD -MP -c $< -o $@
$(BUILD)/gravel-circuit: $(CORE_OBJECTS) $(GAME_OBJECTS)
	$(CXX) $(LDFLAGS) $^ $(RAYLIB_LIBS) -o $@

-include $(wildcard $(BUILD)/*.d)

.PHONY: track-cook campaign-smoke telemetry playtest bench stress data
build: $(BUILD)/apex-tool
$(BUILD)/apex-tool: $(CORE_OBJECTS) $(BUILD)/tool.o $(BUILD)/career_tool.o
	$(CXX) $(CXXFLAGS) $(LDFLAGS) $^ -o $@
track-cook: $(BUILD)/apex-tool
	$(BUILD)/apex-tool cook $(BUILD)/cooked
data: track-cook
campaign-smoke: $(BUILD)/apex-tool
	$(BUILD)/apex-tool career-smoke "$$(mktemp -d "$(BUILD)/campaign.XXXXXX")"
telemetry: $(BUILD)/apex-tool
	$(BUILD)/apex-tool profiles $(BUILD)/telemetry
playtest: $(BUILD)/gravel-circuit
	$(BUILD)/gravel-circuit --state "$(BUILD)/playtest-state" --capture "$(BUILD)/playtest"
bench: $(BUILD)/apex-tool
	$(BUILD)/apex-tool bench $(BUILD)/benchmark
stress: $(BUILD)/apex-tool
	$(BUILD)/apex-tool soak $(BUILD)/soak $(or $(SECONDS),7200)

.PHONY: physics-check test
$(BUILD)/physics-tests: $(CORE_OBJECTS) tests/physics.cpp tests/contact_reference.hpp
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $(LDFLAGS) $(filter-out %.hpp,$^) -o $@
physics-check: $(BUILD)/physics-tests
	$(BUILD)/physics-tests
test: $(BUILD)/physics-tests $(BUILD)/apex-tool
	$(BUILD)/physics-tests "$(BUILD)/test-state"
	sh tests/import_ghost.sh "$(BUILD)/apex-tool"
	sh tests/test_cli_counts.sh "$(BUILD)/apex-tool"
	python3 tests/test_verify_tables.py

.PHONY: acceptance verify
acceptance:
	python3 tools/run_career.py --run-id "$(RUN_ID)" $(GPU) $(if $(JOBS),--jobs "$(JOBS)")
verify:
	python3 tools/verify.py "$(EVIDENCE)" --repo . --expected "$$(git rev-parse "$(or $(EXPECTED),HEAD)^{commit}")" $(if $(VERIFY_BUILD_DIR),--verify-build-dir "$(VERIFY_BUILD_DIR)")

.PHONY: headless release
headless: $(BUILD)/apex-tool
release: build
	python3 tools/package.py --build "$(BUILD)" --output "$(or $(DIST),dist)"

.PHONY: docs
docs:
	sh docs/render.sh

CAREER_EVIDENCE ?= $(BUILD)/career
.PHONY: career-audit career-playthrough course-check career-verify career-demo
career-audit: $(BUILD)/apex-tool
	$(BUILD)/apex-tool career-audit "$(CAREER_EVIDENCE)"
career-playthrough: $(BUILD)/apex-tool
	$(BUILD)/apex-tool career-playthrough "$(CAREER_EVIDENCE)/witness-$(or $(WITNESS),0)" "$(or $(WITNESS),0)"
course-check: $(BUILD)/apex-tool
	$(BUILD)/apex-tool course-check "$(CAREER_EVIDENCE)"
career-verify:
	python3 tools/career_verify.py "$(EVIDENCE)" --expected "$(or $(EXPECTED),HEAD)"
career-demo: $(BUILD)/apex-tool
	$(BUILD)/apex-tool career-demo "$(CAREER_EVIDENCE)/comparison"
