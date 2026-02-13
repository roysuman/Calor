# Specify the build directory
BUILD_DIR = build

.PHONY: all clean build_dir

# Default target
all: build_dir
	@cd $(BUILD_DIR) && cmake .. && $(MAKE)

# Create build directory if it doesn't exist
build_dir:
	@mkdir -p $(BUILD_DIR)

# Clean up build artifacts
clean:
	@rm -rf $(BUILD_DIR)

# Helpful for quick rebuilds without re-running cmake (if no files were added/removed)
fast:
	@$(MAKE) -C $(BUILD_DIR)
