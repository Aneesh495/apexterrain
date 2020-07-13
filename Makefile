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
