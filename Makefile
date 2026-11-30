obj-m += uid_patch.o
KDIR := /tmp/kernel
PWD  := $(shell pwd)

all:
  $(MAKE) -C $(KDIR) M=$(PWD) ARCH=arm64 LLVM=1 modules
