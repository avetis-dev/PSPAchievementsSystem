TARGET = pspforxerabora
OBJS   = src/main.o src/agent.o src/record.o src/notice.o src/font_data.o src/usb_link.o src/ra_hash.o src/md5.o

INCDIR =
CFLAGS = -Os -G0 -Wall -fno-pic -fno-builtin -DRA_PSP
ASFLAGS = $(CFLAGS)

BUILD_PRX = 1
USE_KERNEL_LIBS = 1
PSP_FW_VERSION = 660

LIBDIR =
LIBS = -lpsprtc -lpspsystemctrl_kernel -lpsploadcore_kernel_660 -lpspmodulemgr_kernel_660 -lpspsysmem_kernel_660 -lpspusb -lpspdisplay -lpspinit_kernel_660 -lpspsysclib_kernel_660 -lpspthreadman_kernel_660
LDFLAGS = -nostartfiles

# The PC test needs no PSP toolchain
ifneq ($(MAKECMDGOALS),test)
PSPSDK = $(shell psp-config --pspsdk-path)
include $(PSPSDK)/lib/build.mak
endif

# PC test (needs a checkout of rcheevos in ../rcheevos)
RCHEEVOS ?= ../rcheevos
.PHONY: test
test:
	gcc -O1 -w -DRC_HASH_NO_ENCRYPTED -I $(RCHEEVOS)/include -I $(RCHEEVOS)/src -I $(RCHEEVOS)/src/hash \
	  -I $(RCHEEVOS)/test/hash -I $(RCHEEVOS)/test test/test_hash.c src/ra_hash.c src/md5.c \
	  $(RCHEEVOS)/test/hash/hash_data.c \
	  $(filter-out %/md5.c,$(wildcard $(RCHEEVOS)/src/hash/*.c $(RCHEEVOS)/src/util/*.c $(RCHEEVOS)/src/runtime/*.c)) \
	  -lm -o test_hash && ./test_hash
