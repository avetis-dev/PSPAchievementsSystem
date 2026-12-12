# One-off test for PS1 games (POPS). See popstest.c.
TARGET = popstest
OBJS   = popstest.o ../../src/usb_link.o ../../src/ra_hash_ps1.o ../../src/md5.o

INCDIR = ../../src
CFLAGS = -Os -G0 -Wall -fno-pic -fno-builtin -DRA_PSP
ASFLAGS = $(CFLAGS)

BUILD_PRX = 1
USE_KERNEL_LIBS = 1
PSP_FW_VERSION = 660

LIBDIR =
LIBS = -lpspsystemctrl_kernel -lpspmodulemgr_kernel_660 -lpspsysmem_kernel_660 -lpspusb -lpspctrl_driver -lpspinit_kernel_660 -lpspsysclib_kernel_660 -lpspthreadman_kernel_660 -lpspkernel
LDFLAGS = -nostartfiles

PSPSDK = $(shell psp-config --pspsdk-path)
include $(PSPSDK)/lib/build.mak
