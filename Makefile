CC ?= cc
CFLAGS ?= -O2 -std=c11 -Wall -Wextra -pthread -D_GNU_SOURCE
# Some systems ship only libcurl.so.4 (no libcurl.so linker symlink).
CURL_LIB ?= $(shell printf 'int main(void){return 0;}' | $(CC) -x c - -lcurl -o /dev/null >/dev/null 2>&1 && echo -lcurl || echo -l:libcurl.so.4)
LDLIBS ?= $(CURL_LIB) -lssl -lcrypto -lpthread
INCLUDES = -Iinclude -Icompat
SRCDIR = src
OBJDIR = build
SOURCES = $(wildcard $(SRCDIR)/*.c)
OBJECTS = $(patsubst $(SRCDIR)/%.c,$(OBJDIR)/%.o,$(SOURCES))
TARGET = konaste-updater

.PHONY: all clean test install portable

all: $(TARGET)

$(TARGET): $(OBJECTS)
	$(CC) $(CFLAGS) -o $@ $(OBJECTS) $(LDLIBS)

$(OBJDIR)/%.o: $(SRCDIR)/%.c | $(OBJDIR)
	$(CC) $(CFLAGS) $(INCLUDES) -c -o $@ $<

$(OBJDIR):
	mkdir -p $(OBJDIR)

test: $(TARGET)
	./$(TARGET) --list-games

clean:
	rm -rf $(OBJDIR) $(TARGET)

install: $(TARGET)
	install -m 755 $(TARGET) /usr/local/bin/$(TARGET)

# Relink with $ORIGIN/lib and bundle every non-system shared library.
portable: $(OBJECTS)
	rm -f $(TARGET)
	$(CC) $(CFLAGS) -Wl,--disable-new-dtags,-rpath,'$$ORIGIN/lib' -o $(TARGET) $(OBJECTS) $(LDLIBS)
	bash scripts/package-portable.sh
