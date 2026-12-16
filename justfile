pio := "uvx --from platformio pio"

# List the recipes
default:
    @just --list

# Build and flash the Nano (stop the visualizer first, it holds the serial port)
flash:
    {{pio}} run -t upload

# Build without flashing
build:
    {{pio}} run

# Stream audio levels to the strip; extra args go to visualizer.py
visualize *args:
    python3 host/visualizer.py {{args}}
