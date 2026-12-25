TARGET = pspforxerabora
RC     = third_party/rcheevos
OBJS   = src/main.o src/agent.o src/record.o src/notice.o src/font_data.o src/usb_link.o src/ra_hash.o src/ra_hash_ps1.o src/md5.o \
         src/offline_ach.o src/psp_libc.o src/strtoul.o \
         $(RC)/src/rcheevos/alloc.o $(RC)/src/rcheevos/condition.o $(RC)/src/rcheevos/condset.o \
         $(RC)/src/rcheevos/memref.o $(RC)/src/rcheevos/operand.o $(RC)/src/rcheevos/trigger.o \
         $(RC)/src/rcheevos/value.o $(RC)/src/rc_util.o

INCDIR = $(RC)/include $(RC)/src
CFLAGS = -Os -G0 -Wall -fno-pic -fno-builtin -DRA_PSP -DNDEBUG
ASFLAGS = $(CFLAGS)

BUILD_PRX = 1
USE_KERNEL_LIBS = 1
PSP_FW_VERSION = 660

LIBDIR =
LIBS = -lm -lgcc -lpsprtc -lpspsystemctrl_kernel -lpsploadcore_kernel_660 -lpspmodulemgr_kernel_660 -lpspsysmem_kernel_660 -lpspusb -lpspdisplay -lpspinit_kernel_660 -lpspsysclib_kernel_660 -lpspthreadman_kernel_660 -lpspkernel -lgcc
LDFLAGS = -nostartfiles

# these run for every rule on every frame of offline play: speed before size
src/offline_ach.o $(RC)/src/rcheevos/%.o: CFLAGS += -O2

# The PC test needs no PSP toolchain
ifneq ($(MAKECMDGOALS),test)
PSPSDK = $(shell psp-config --pspsdk-path)
include $(PSPSDK)/lib/build.mak
endif

# PC test (needs a checkout of rcheevos in ../rcheevos)
RCHEEVOS ?= ../rcheevos
.PHONY: test
test:
	gcc -O1 -w -I $(RC)/include -I $(RC)/src test/sim_prime.c \
	  $(RC)/src/rcheevos/alloc.c $(RC)/src/rcheevos/condition.c $(RC)/src/rcheevos/condset.c \
	  $(RC)/src/rcheevos/memref.c $(RC)/src/rcheevos/operand.c $(RC)/src/rcheevos/trigger.c \
	  $(RC)/src/rcheevos/value.c $(RC)/src/rc_util.c -lm -o sim_prime
	./sim_prime
	gcc -g -fsanitize=address,undefined -DNOTICE_HOST -I test/host -I src test/test_notice.c src/notice.c src/font_data.c \
	  -o test_notice && ./test_notice
	python3 test/test_bridge.py
	gcc -g -O1 -Wall -fsanitize=address,undefined -fno-sanitize=alignment -I src -I $(RC)/include -I $(RC)/src test/test_offline_ach.c src/offline_ach.c \
	  $(RC)/src/rcheevos/alloc.c $(RC)/src/rcheevos/condition.c $(RC)/src/rcheevos/condset.c \
	  $(RC)/src/rcheevos/memref.c $(RC)/src/rcheevos/operand.c $(RC)/src/rcheevos/trigger.c \
	  $(RC)/src/rcheevos/value.c $(RC)/src/rc_util.c -lm -o test_offline_ach
	python3 test/test_offline_ach.py ./test_offline_ach
	gcc -g -O1 -w -fsanitize=address,undefined -fno-sanitize=alignment,signed-integer-overflow -I src -I $(RC)/include -I $(RC)/src test/test_shared.c src/offline_ach.c \
	  $(RC)/src/rcheevos/alloc.c $(RC)/src/rcheevos/condition.c $(RC)/src/rcheevos/condset.c \
	  $(RC)/src/rcheevos/memref.c $(RC)/src/rcheevos/operand.c $(RC)/src/rcheevos/trigger.c \
	  $(RC)/src/rcheevos/value.c $(RC)/src/rc_util.c -lm -o test_shared
	for i in 1 2 3 4 5 6 7 8 9 10 11 12 13 14 15 16 17 18 19 20; do ASAN_OPTIONS=detect_leaks=0 ./test_shared $$i || exit 1; done
	gcc -g -O1 -w -I src -I $(RC)/include -I $(RC)/src -Wl,--wrap=malloc,--wrap=free,--wrap=calloc test/test_heap.c src/offline_ach.c \
	  $(RC)/src/rcheevos/alloc.c $(RC)/src/rcheevos/condition.c $(RC)/src/rcheevos/condset.c \
	  $(RC)/src/rcheevos/memref.c $(RC)/src/rcheevos/operand.c $(RC)/src/rcheevos/trigger.c \
	  $(RC)/src/rcheevos/value.c $(RC)/src/rc_util.c -lm -o test_heap
	for i in 1 2 3 4 5; do ./test_heap $$i || exit 1; done
	gcc -Wall -O2 -fno-builtin -Dstrtoul=our_strtoul -c src/strtoul.c -o test_strtoul.o
	gcc -Wall -O2 test/test_strtoul.c test_strtoul.o -o test_strtoul && ./test_strtoul
	gcc -O1 -w -DRC_HASH_NO_ENCRYPTED -I $(RCHEEVOS)/include -I $(RCHEEVOS)/src -I $(RCHEEVOS)/src/hash \
	  -I $(RCHEEVOS)/test/hash -I $(RCHEEVOS)/test test/test_hash.c src/ra_hash.c src/md5.c \
	  $(RCHEEVOS)/test/hash/hash_data.c \
	  $(filter-out %/md5.c,$(wildcard $(RCHEEVOS)/src/hash/*.c $(RCHEEVOS)/src/util/*.c $(RCHEEVOS)/src/runtime/*.c)) \
	  -lm -o test_hash && ./test_hash
	gcc -O1 -w -DRC_HASH_NO_ENCRYPTED -I $(RCHEEVOS)/include -I $(RCHEEVOS)/src -I $(RCHEEVOS)/src/hash \
	  -I $(RCHEEVOS)/test/hash -I $(RCHEEVOS)/test test/test_hash_ps1.c src/ra_hash_ps1.c src/md5.c \
	  $(RCHEEVOS)/test/hash/hash_data.c \
	  $(filter-out %/md5.c,$(wildcard $(RCHEEVOS)/src/hash/*.c $(RCHEEVOS)/src/util/*.c $(RCHEEVOS)/src/runtime/*.c)) \
	  -lz -lm -o test_hash_ps1 && ./test_hash_ps1
