CC = /usr/bin/clang
CXX = /usr/bin/clang++
CFLAGS = -O3 -ffast-math -pthread -Wall -Wextra -Wno-unused-parameter -Inative_cli
CXXFLAGS = -std=c++17 -O3 -ffast-math -pthread -Wall -Wextra -Wno-unused-parameter -Inative_cli
LDFLAGS = -lm -lpthread -lz

BUILD_DIR = native_cli/.build

C_SRCS = \
	native_cli/ff_platform.c \
	native_cli/ff_scene.c \
	native_cli/ff_v3_kernel.c \
	native_cli/ff_bounds.c \
	native_cli/ff_accel.c \
	native_cli/ff_kernel.c \
	native_cli/ff_json.c \
	native_cli/ff_png.c \
	native_cli/ff_rig.c \
	native_cli/ff_compiler.c \
	native_cli/ff_solver.c \
	native_cli/ff_server.c \
	native_cli/ff_main.c

CXX_SRCS = \
	native_cli/ff_vfx.cpp \
	native_cli/ff_creature.cpp

OBJC_SRCS =
UNAME_S := $(shell uname -s)
ifeq ($(UNAME_S),Darwin)
OBJC_SRCS += native_cli/ff_metal.m
LDFLAGS += -framework Metal -framework Foundation
HAS_METAL_CLI := $(shell xcrun -sdk macosx metal -v >/dev/null 2>&1 && echo 1 || echo 0)
ifeq ($(HAS_METAL_CLI),1)
METALLIB = native_cli/ff_shader.metallib
endif
endif

ifeq ($(OS),Windows_NT)
CXX_SRCS += native_cli/ff_opencl.cpp
OPENCL_SHADER = native_cli/ff_shader.cl
endif

C_OBJS = $(patsubst native_cli/%.c,$(BUILD_DIR)/%.o,$(C_SRCS))
CXX_OBJS = $(patsubst native_cli/%.cpp,$(BUILD_DIR)/%.o,$(CXX_SRCS))
OBJC_OBJS = $(patsubst native_cli/%.m,$(BUILD_DIR)/%.o,$(OBJC_SRCS))
OBJS = $(C_OBJS) $(CXX_OBJS) $(OBJC_OBJS)

TARGET = ff
ifeq ($(OS),Windows_NT)
CC = gcc
CXX = g++
TARGET = ff.exe
WIN_FLAGS = -DWIN32_LEAN_AND_MEAN -DNOGDI -DNOMINMAX -D_WIN32_WINNT=0x0601
CFLAGS += $(WIN_FLAGS)
CXXFLAGS += $(WIN_FLAGS)
LDFLAGS = -static -municode -Wl,--stack,16777216 -lz -lws2_32 -pthread
endif

all: $(TARGET) $(OPENCL_SHADER)

native_cli/ff_shader.cl: native_cli/ff_shader.metal tools/opencl_shader.py
	python tools/opencl_shader.py

$(BUILD_DIR):
	mkdir -p $(BUILD_DIR)

$(BUILD_DIR)/%.o: native_cli/%.c native_cli/*.h native_cli/*.hpp | $(BUILD_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD_DIR)/%.o: native_cli/%.cpp native_cli/*.h native_cli/*.hpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(BUILD_DIR)/%.o: native_cli/%.m native_cli/*.h | $(BUILD_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

native_cli/ff_shader.metallib: native_cli/ff_shader.metal
	xcrun -sdk macosx metal -O2 -Wall -Wextra -c native_cli/ff_shader.metal -o native_cli/ff_shader.air
	xcrun -sdk macosx metallib native_cli/ff_shader.air -o native_cli/ff_shader.metallib
	rm -f native_cli/ff_shader.air

$(TARGET): $(OBJS) $(METALLIB)
	$(CXX) $(CXXFLAGS) $(OBJS) -o $(TARGET) $(LDFLAGS)

clean:
	rm -rf $(BUILD_DIR) $(TARGET) $(METALLIB) $(OPENCL_SHADER) native_cli/ff_shader.air
