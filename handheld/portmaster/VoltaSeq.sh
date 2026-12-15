#!/bin/bash
# VoltaSeq launcher for PortMaster (aarch64 handhelds such as the Anbernic RG35XX H on muOS).

XDG_DATA_HOME=${XDG_DATA_HOME:-$HOME/.local/share}

if [ -d "/opt/system/Tools/PortMaster/" ]; then
  controlfolder="/opt/system/Tools/PortMaster"
elif [ -d "/opt/tools/PortMaster/" ]; then
  controlfolder="/opt/tools/PortMaster"
elif [ -d "$XDG_DATA_HOME/PortMaster/" ]; then
  controlfolder="$XDG_DATA_HOME/PortMaster"
else
  controlfolder="/roms/ports/PortMaster"
fi

source $controlfolder/control.txt
[ -f "${controlfolder}/mod_${CFW_NAME}.txt" ] && source "${controlfolder}/mod_${CFW_NAME}.txt"

get_controls

GAMEDIR=/$directory/ports/voltaseq
cd "$GAMEDIR" || exit 1

> "$GAMEDIR/log.txt" && exec > >(tee "$GAMEDIR/log.txt") 2>&1

export LD_LIBRARY_PATH="$GAMEDIR/libs.${DEVICE_ARCH}:$LD_LIBRARY_PATH"
export SDL_GAMECONTROLLERCONFIG="$sdl_controllerconfig"

# VoltaSeq reads the pad through SDL itself, so gptokeyb is not started.
# The way out: SELECT > Quit, or hold SELECT + START for one second.

chmod +x "$GAMEDIR/voltaseq.${DEVICE_ARCH}" 2>/dev/null

pm_platform_helper "$GAMEDIR/voltaseq.${DEVICE_ARCH}"
"./voltaseq.${DEVICE_ARCH}" --fullscreen

pm_finish
