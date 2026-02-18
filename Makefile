CC ?= cc
CFLAGS := -std=c11 -O3 -Wall -Wextra -Werror -fPIC
UNAME_S := $(shell uname -s)

ifeq ($(UNAME_S),Darwin)
    LIBNAME := libquantcore.dylib
    LDFLAGS := -dynamiclib -lm
else
    LIBNAME := libquantcore.so
    LDFLAGS := -shared -lm
endif

.PHONY: all test clean

all: $(LIBNAME)

$(LIBNAME): csrc/lob.c csrc/options.c csrc/lob.h csrc/options.h
	$(CC) $(CFLAGS) $(LDFLAGS) -o $(LIBNAME) csrc/lob.c csrc/options.c

test_c_core: csrc/test_c_core.c csrc/lob.c csrc/options.c
	$(CC) $(CFLAGS) -o test_c_core csrc/test_c_core.c csrc/lob.c csrc/options.c -lm

test: all test_c_core
	./test_c_core

clean:
	rm -f $(LIBNAME) test_c_core
