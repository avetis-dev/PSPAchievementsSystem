# Achievements in the XMB: make -C app        -> xmb.prx
# The same screen as an app for an emulator:   make -C app -f Makefile.test
TARGET = xmb
OBJS   = xmb.o panel.o sets.o covers.o xio.o fonts.o icon.o icon_data.o rlz.o
CFLAGS = -O2 -G0 -Wall -Wno-format -fno-pic -include xio.h
# no --gc-sections here: it drops the table that tells the PSP where module_start is
LDFLAGS = -nostartfiles
BUILD_PRX = 1
LIBS = -lz -lpspsystemctrl_user -lpsprtc -lpsppower -lpsputility -lpspsdk
PSPSDK = $(shell psp-config --pspsdk-path)
include $(PSPSDK)/lib/build.mak
