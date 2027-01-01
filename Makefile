# Cipher, cross-compiled for 64-bit Windows with mingw-w64.
# Fedora: sudo dnf install mingw64-gcc-c++ mingw64-zlib-static mingw64-winpthreads-static
CXX = x86_64-w64-mingw32-g++
CC = x86_64-w64-mingw32-gcc
FLAGS = -O2 -Wall -Wextra -Wno-missing-field-initializers -Wno-cast-function-type -Wno-use-after-free -Wno-unknown-pragmas -Isrc -Iimgui -Iimgui/backends \
        -D_WIN32_WINNT=0x0601 -DIMGUI_DISABLE_OBSOLETE_FUNCTIONS -DIMGUI_IMPL_WIN32_DISABLE_GAMEPAD -DIMGUI_USER_CONFIG=\"imconfig_cipher.h\"
SRC = src/cipher.cpp src/log.cpp src/settings.cpp src/mods.cpp src/backup.cpp src/gamedir.cpp src/away.cpp src/updates.cpp src/input.cpp src/live.cpp src/player.cpp src/look.cpp src/effect.cpp src/crash.cpp src/freeze.cpp src/points.cpp src/ihmenu.cpp src/world.cpp src/flycam.cpp src/gesture.cpp src/pose.cpp src/blend.cpp src/arms.cpp src/tone.cpp src/voice.cpp src/radio.cpp src/menu.cpp src/scope.cpp src/marks.cpp src/head.cpp src/hint.cpp src/gadget.cpp src/stealth.cpp src/unfold.cpp src/bank.cpp src/ring.cpp src/plush.cpp src/chat.cpp src/extra.cpp src/gear.cpp src/lips.cpp src/swatch.cpp src/surface.cpp src/overlay.cpp imgui/imgui.cpp imgui/imgui_draw.cpp imgui/imgui_tables.cpp imgui/imgui_widgets.cpp imgui/backends/imgui_impl_dx11.cpp imgui/backends/imgui_impl_win32.cpp
OBJ = $(SRC:%.cpp=build/%.o) build/src/fpk.o build/src/ftex.o build/src/forward.o
LIBS = -lz -lgdi32 -luser32 -lshell32 -lcomdlg32 -ldwmapi -limm32 -ldxguid -lwinmm
msacm32.dll: $(OBJ) src/msacm32.def
	$(CXX) -shared -static -s -o $@ $^ $(LIBS)
build/%.o: %.cpp $(wildcard src/*.h)
	@mkdir -p $(dir $@)
	$(CXX) -std=c++17 $(FLAGS) -c $< -o $@
build/%.o: %.c $(wildcard src/*.h)
	@mkdir -p $(dir $@)
	$(CC) $(FLAGS) -c $< -o $@
clean:
	rm -rf build msacm32.dll
