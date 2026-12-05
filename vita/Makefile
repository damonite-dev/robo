# robo for ps vita. needs VitaSDK (VITASDK=C:/vitasdk) + `vdpm install libvita2d curl-mbedtls zlib libpng freetype libjpeg-turbo`
TITLE_ID = ROBO00001
TARGET   = robo
TITLE    = Robo
PREFIX   = $(VITASDK)/bin/arm-vita-eabi
CC       = $(PREFIX)-gcc
CFLAGS   = -Wl,-q -Wall -O2 -std=gnu11 -DCURL_STATICLIB -I$(VITASDK)/arm-vita-eabi/include
LIBS     = -lvita2d -lfreetype -lpng16 -ljpeg -lbz2 \
           -lcurl -lmbedtls -lmbedx509 -lmbedcrypto -lzstd -lz -lpthread -lm \
           -lSceDisplay_stub -lSceGxm_stub -lSceCtrl_stub -lSceTouch_stub -lScePgf_stub -lSceCommonDialog_stub \
           -lSceAudio_stub -lSceAudioIn_stub -lSceAppMgr_stub -lSceAppUtil_stub -lScePower_stub \
           -lSceRtc_stub -lSceSysmem_stub -lSceKernelThreadMgr_stub -lSceKernelModulemgr_stub -lSceIofilemgr_stub \
           -lSceProcessmgr_stub -lSceLibKernel_stub -lSceNet_stub -lSceNetCtl_stub -lSceSysmodule_stub -lgcc -lc

all: $(TARGET).vpk

$(TARGET).vpk: eboot.bin param.sfo
	$(VITASDK)/bin/vita-pack-vpk -s param.sfo -b eboot.bin \
		-a sce_sys/icon0.png=sce_sys/icon0.png \
		-a sce_sys/livearea/contents/bg.png=sce_sys/livearea/contents/bg.png \
		-a sce_sys/livearea/contents/startup.png=sce_sys/livearea/contents/startup.png \
		-a sce_sys/livearea/contents/template.xml=sce_sys/livearea/contents/template.xml $@

param.sfo:
	$(VITASDK)/bin/vita-mksfoex -s TITLE_ID=$(TITLE_ID) -d ATTRIBUTE2=12 "$(TITLE)" $@

eboot.bin: $(TARGET).velf
	$(VITASDK)/bin/vita-make-fself -s $< $@

$(TARGET).velf: $(TARGET).elf
	$(VITASDK)/bin/vita-elf-create $< $@

$(TARGET).elf: source/main.c
	$(CC) $(CFLAGS) $< $(LIBS) -o $@

.PHONY: all
