CXX       := g++
CXXFLAGS  := -std=c++20 -Wall -Wextra -O2 -Iinclude
PKGS      := Qt6Core Qt6Multimedia Qt6Widgets
CXXFLAGS  += $(shell pkg-config --cflags $(PKGS))
LDLIBS    := $(shell pkg-config --libs $(PKGS))
SRC_DIR   := src
BUILD_DIR := build
TARGET    := brutus
#MAKEFLAGS := -j4

SRCS := $(wildcard $(SRC_DIR)/*.cpp)
OBJS := $(patsubst $(SRC_DIR)/%.cpp,$(BUILD_DIR)/%.o,$(SRCS))

all: $(TARGET)

$(TARGET): $(OBJS)
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -o $@

$(BUILD_DIR)/%.o: $(SRC_DIR)/%.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) -c $< -o $@

clean:
	rm -rf $(BUILD_DIR)
	rm -f $(TARGET)

.PHONY: all clean

