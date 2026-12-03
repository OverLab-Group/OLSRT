# demos/Makefile - build the runnable examples against libolsrt.
#
# Layout:
#   demos/*.c          the showcase demos (built by `all`)
#   demos/olsrt/*.c    reference implementations of the same demos
#   demos/libuv/*.c    libuv variants (built by `make libuv`, if libuv
#                      is discoverable via pkg-config)
#   demos/gold_ws/     an unrelated web-server sample (built by
#                      `make gold_ws` if it has its own Makefile)
#
# The shared library is rebuilt into build/demos/ and the demos link
# against it via rpath, so `make -C demos` works from a clean tree
# without requiring a pre-installed libolsrt.

CC       ?= cc
CFLAGS   ?= -std=gnu11 -O2
CPPFLAGS ?= -I../includes -I../includes/code -I../includes/code/streams \
            -I../includes/code/network -I../includes/runtime
LDFLAGS  ?=

LIBS := -lpthread -lrt -ldl
ifneq ($(NO_NUMA),1)
ifeq ($(shell test -f /usr/include/numa.h && echo yes),yes)
LIBS += -lnuma
endif
endif

LIB_DIR     := ../build/demos
LIB         := $(LIB_DIR)/libolsrt.so
LIB_SRCS    := $(wildcard ../src/code/streams/*.c) \
               $(wildcard ../src/code/network/*.c)
LIB_OBJS    := $(patsubst ../src/code/%.c,$(LIB_DIR)/%.o,$(LIB_SRCS))

DEMO_SRCS   := $(wildcard *.c)
DEMOS       := $(patsubst %.c,$(LIB_DIR)/%,$(DEMO_SRCS))

.PHONY: all clean libuv gold_ws
all: $(DEMOS)

$(LIB_DIR)/%.o: ../src/code/%.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -fPIC $(CPPFLAGS) -c $< -o $@

$(LIB): $(LIB_OBJS)
	$(CC) -shared -o $@ $^ $(LIBS)

$(LIB_DIR)/%: %.c $(LIB)
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) $(CPPFLAGS) $< -L$(LIB_DIR) -lolsrt \
	       -Wl,-rpath,$(abspath $(LIB_DIR)) $(LIBS) -o $@

libuv:
	@if command -v pkg-config >/dev/null 2>&1 && \
	    pkg-config --exists libuv 2>/dev/null; then \
	    $(MAKE) $(LIB); \
	    for s in libuv/*.c; do \
	        b=$(LIB_DIR)/$$(basename $$s .c); \
	        $(CC) $(CFLAGS) $(CPPFLAGS) $(shell pkg-config --cflags libuv) \
	              $$s $(shell pkg-config --libs libuv) \
	              -L$(LIB_DIR) -lolsrt -Wl,-rpath,$(abspath $(LIB_DIR)) \
	              $(LIBS) -o $$b || exit 1; \
	    done; \
	else \
	    echo "libuv: libuv not found via pkg-config, skipping"; \
	fi

gold_ws:
	@if [ -f gold_ws/Makefile ]; then \
	    $(MAKE) -C gold_ws LIB_DIR=$(abspath $(LIB_DIR)); \
	else \
	    echo "gold_ws: no Makefile, skipping"; \
	fi

clean:
	rm -rf $(LIB_DIR)
