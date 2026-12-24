CXX      := g++
CXXFLAGS := -Wall -Wextra --pedantic -std=c++20 -O2 -g -MMD -MP
SRC_DIR  := src
INC_DIR  := include
BUILD_DIR := build

SRCS := $(wildcard $(SRC_DIR)/*.cpp)
OBJS := $(patsubst $(SRC_DIR)/%.cpp,$(BUILD_DIR)/%.o,$(SRCS))
TARGET := csim

all: $(TARGET)

$(TARGET): $(OBJS)
	$(CXX) $(CXXFLAGS) -o $@ $(OBJS)

$(BUILD_DIR)/%.o: $(SRC_DIR)/%.cpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -I$(INC_DIR) -c $< -o $@

$(BUILD_DIR):
	mkdir -p $(BUILD_DIR)

-include $(OBJS:.o=.d)

test: $(TARGET)
	@bash tests/run_tests.sh

clean:
	rm -rf $(BUILD_DIR) $(TARGET)

.PHONY: all test clean