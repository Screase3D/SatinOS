# Die Oberfläche am PC übersetzen, bedienen und prüfen. Siehe README.md
R := ../..
LVGL ?= bau/lvgl
LVGL_FASSUNG := v9.5.0
PYTHON ?= python3
S := -O1 -g -fsanitize=address,undefined -D_GNU_SOURCE
L := -DLV_CONF_SKIP -DLV_USE_QRCODE=1 -DLV_COLOR_DEPTH=16 -DLV_USE_STDLIB_MALLOC=LV_STDLIB_CLIB -DLV_STDLIB_CLIB=1
W := -Wall -Wextra -Werror -Wno-unused-parameter -Wno-sign-compare -Wno-missing-field-initializers
MINIZ ?= bau/miniz
I := -Iinc -I$(MINIZ) -I$(R)/components/ui/include -I$(R)/components/ui/assets -I$(R)/components/ui -I$(R)/components/board -I$(R)/components/board/include -I$(R)/components/system/include
Q := $(filter-out %flackertest.c,$(wildcard $(R)/components/ui/*.c)) $(wildcard $(R)/components/ui/assets/*.c) \
     $(R)/components/system/sys_meldung.c $(R)/components/system/sys_datei.c $(R)/components/system/sys_vt.c $(R)/components/system/sys_bild.c $(R)/components/board/board_bild.c attrappen.c sim.c $(MINIZ)/miniz_tinfl.c
O := $(patsubst %.c,bau/o/%.o,$(notdir $(Q)))
VPATH := $(MINIZ):$(R)/components/ui:$(R)/components/ui/assets:$(R)/components/system:$(R)/components/board:.
export ASAN_OPTIONS := detect_leaks=0

pruefen: streng oberflaeche ton bilddatei

# Mit -O2 wie in der Firmware, dabei findet gcc andere Fehler als mit -O1
streng: $(patsubst %.c,bau/o2/%.o,$(notdir $(Q)))
bau/o2/%.o: %.c | $(LVGL)
	@mkdir -p bau/o2
	@gcc -std=gnu17 -O2 -D_GNU_SOURCE $(L) $(W) -I$(LVGL) $(I) -MMD -c $< -o $@
-include $(wildcard bau/o2/*.d)

oberflaeche: bau/sim
	@mkdir -p aus
	bau/sim

ton: bau/ton
	cd ton && $(PYTHON) mach.py && ../bau/ton

# Fotos lesen und schreiben, verglichen mit Pillow
bau/miniz:
	git -c advice.detachedHead=false clone -q --depth 1 -b 3.0.2 https://github.com/richgel999/miniz $@
bilddatei: bau/bild bau/datei
	bau/datei
	cd bild && $(PYTHON) mach.py
bau/datei: bild/datei.c $(R)/components/system/sys_datei.c $(R)/components/system/include/sys_speicher.h
	@mkdir -p bau
	gcc -std=gnu17 $(S) $(W) -I$(R)/components/system/include bild/datei.c $(R)/components/system/sys_datei.c -o $@
bau/bild: bild/bild.c $(R)/components/system/sys_bild.c $(R)/components/system/include/sys_bild.h | $(MINIZ)
	@mkdir -p bau
	gcc -std=gnu17 $(S) -O2 $(W) -DVORRAT_AB_MS=0 -Iinc -I$(MINIZ) -I$(R)/components/system/include bild/bild.c $(R)/components/system/sys_bild.c $(MINIZ)/miniz_tinfl.c -o $@ -lm

# Browserzugriff zum Ausprobieren: make web && bau/web, dann http://127.0.0.1:8088 (Code 123456)
web: bau/web
bau/web: web/web.c $(R)/components/system/sys_web.c $(R)/components/system/sys_datei.c $(R)/components/system/web/index.html $(wildcard web/inc/*.h)
	@mkdir -p bau fs/daten fs/sd
	printf '.global _binary_index_html_start\n_binary_index_html_start:\n.incbin "$(R)/components/system/web/index.html"\n.byte 0\n.section .note.GNU-stack,"",%%progbits\n' > bau/index.S
	gcc $(S) $(W) -no-pie -Iweb/inc -Iinc -I$(R)/components/board/include -I$(R)/components/system/include web/web.c $(R)/components/system/sys_datei.c bau/index.S -o $@ -lpthread

# Terminal gegen einen echten sshd, siehe ssh/test.sh. MBEDTLS zeigt auf ein gebautes mbedTLS 3.6.
MBEDTLS ?= bau/mbedtls
MBEDTLS_LIB ?= $(MBEDTLS)/library
ssh: bau/ssh
	ssh/test.sh bau/ssh
SSH2 := $(filter-out %/mbedtls.c %/blowfish.c,$(wildcard $(R)/components/libssh2/src/*.c))
bau/ssh: ssh/ssh.c $(wildcard ssh/inc/*.h ssh/inc/freertos/*.h) $(addprefix $(R)/components/system/,sys_terminal.c sys_server.c sys_vt.c) $(SSH2)
	@mkdir -p bau/ssh2
	cd bau/ssh2 && gcc -g -O1 -fsanitize=address -w -DHAVE_CONFIG_H -I$(abspath $(R)/components/libssh2/include) -I$(abspath $(R)/components/libssh2/src) -I$(abspath $(MBEDTLS))/include -c $(abspath $(SSH2))
	gcc $(S) $(W) -Issh/inc -Iinc -I$(R)/components/board/include -I$(R)/components/system/include -I$(R)/components/libssh2/include -I$(MBEDTLS)/include \
	    ssh/ssh.c $(addprefix $(R)/components/system/,sys_terminal.c sys_server.c sys_vt.c) bau/ssh2/*.o -o $@ $(MBEDTLS_LIB)/libmbedcrypto.a -lpthread

bilder: oberflaeche
	$(PYTHON) png.py

bau/sim: $(O) bau/bilder.S bau/liblvgl.a
	gcc $(S) -no-pie -o $@ $^ -lm

bau/ton: ton/ton.c ton/stub.h $(R)/components/system/sys_ton.c
	@mkdir -p bau
	gcc $(S) -Iton/inc -Iinc -I$(R)/components/minimp3 -I$(R)/components/board/include -I$(R)/components/system/include $< -o $@ -lm

bau/bilder.S: bilder.py $(wildcard $(R)/components/ui/assets/*.jpg)
	$(PYTHON) bilder.py $(R)/components/ui/assets

bau/o/%.o: %.c | $(LVGL)
	@mkdir -p bau/o
	gcc -std=gnu17 $(S) $(L) $(W) -I$(LVGL) $(I) -MMD -c $< -o $@

bau/lvgl:
	git -c advice.detachedHead=false clone -q --depth 1 -b $(LVGL_FASSUNG) https://github.com/lvgl/lvgl $@

# LVGL selbst ohne Prüfungen, das beschleunigt den Durchlauf
LO := $(patsubst $(LVGL)/%.c,bau/lv/%.o,$(shell find $(LVGL)/src -name '*.c' 2>/dev/null))
bau/liblvgl.a: $(LO) | $(LVGL)
	@test -n "$(LO)" || { echo "LVGL ist geladen, bitte noch einmal aufrufen"; exit 1; }
	ar rcs $@ $(LO)
bau/lv/%.o: $(LVGL)/%.c
	@mkdir -p $(dir $@)
	@gcc -O2 -g $(L) -I$(LVGL) -w -c $< -o $@

-include $(wildcard bau/o/*.d)
# PC-Verbindung: die Display-Seite gegen das echte Windows-Programm unter Wine, siehe pc/test.py
pc: bau/pc
	bau/pc zufall
	$(PYTHON) pc/test.py bau/pc $(EXE)
bau/pc: pc/pc.c $(wildcard pc/inc/*.h pc/inc/*/*.h) $(addprefix $(R)/components/system/,sys_pc.c sys_pc_netz.c sys_pc_intern.h include/sys_pc.h)
	@mkdir -p bau
	gcc $(S) $(W) -Ipc/inc -Iinc -I$(R)/components/system/include -I$(MBEDTLS)/include \
	    pc/pc.c $(addprefix $(R)/components/system/,sys_pc.c sys_pc_netz.c) -o $@ $(MBEDTLS_LIB)/libmbedcrypto.a -lpthread -lm
.PHONY: pc pruefen streng oberflaeche ton bilddatei web ssh bilder
