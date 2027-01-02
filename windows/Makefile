# SatinOS für Windows, übersetzt mit MinGW-w64 unter Linux: sudo apt install mingw-w64, dann make VERSION=0.6.0
CXX = x86_64-w64-mingw32-g++-posix
WINDRES = x86_64-w64-mingw32-windres
VERSION ?= entwurf
AUS ?= bau
TEILE = haupt sitzung weg krypto aufnahme jpeg werte steuern zusatz update
CXXFLAGS = -std=c++20 -O2 -Wall -Wextra -Werror -DUNICODE -D_UNICODE -DWINVER=0x0A00 -D_WIN32_WINNT=0x0A00 -DNTDDI_VERSION=0x0A000006 '-DVERSION="$(VERSION)"'
LIBS = -lgdiplus -ldwmapi -ld3d11 -ldxgi -ldxguid -lpdh -liphlpapi -lws2_32 -lwinusb -lsetupapi -lbcrypt -lcrypt32 -lwinhttp -lwinmm -lole32 -luuid

$(AUS)/SatinOS.exe: $(TEILE:%=$(AUS)/%.o) $(AUS)/satinos.res
	$(CXX) -static -municode -mwindows -Wl,--dynamicbase,--nxcompat,--high-entropy-va -s $^ $(LIBS) -o $@
$(AUS)/%.o: %.cpp $(wildcard *.h) | $(AUS)
	$(CXX) $(CXXFLAGS) -c $< -o $@
$(AUS)/satinos.res: satinos.rc satinos.manifest satinos.ico version.h | $(AUS)
	$(WINDRES) -c 65001 -O coff '-DVERSION=\"$(VERSION)\"' $< $@
$(AUS):
	mkdir -p $@
clean:
	rm -rf $(AUS)
.PHONY: clean
