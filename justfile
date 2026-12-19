pio := "uvx --from platformio pio"

# List the recipes
default:
    @just --list

# Build and flash the Nano (pauses the visualizer service, which holds the serial port)
flash:
    #!/usr/bin/env bash
    set -e
    active=$(systemctl --user is-active visualizer.service || true)
    [ "$active" = active ] && systemctl --user stop visualizer.service
    trap '[ "$active" = active ] && systemctl --user start visualizer.service' EXIT
    {{pio}} run -t upload

# Build without flashing
build:
    {{pio}} run

# Stream audio levels to the strip; extra args go to visualizer.py
visualize *args:
    python3 host/visualizer.py {{args}}

# Install and start the visualizer as a systemd user service that runs at login
install-service:
    mkdir -p ~/.config/systemd/user
    sed 's|@REPO@|{{justfile_directory()}}|' host/visualizer.service > ~/.config/systemd/user/visualizer.service
    systemctl --user daemon-reload
    systemctl --user enable --now visualizer.service

# Stop and remove the visualizer service
uninstall-service:
    -systemctl --user disable --now visualizer.service
    rm -f ~/.config/systemd/user/visualizer.service
    systemctl --user daemon-reload

# Follow the visualizer service's log
logs:
    journalctl --user -u visualizer.service -f
