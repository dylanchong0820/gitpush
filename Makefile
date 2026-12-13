CC = gcc
CFLAGS = -Wall -Wextra -pedantic -std=c11 -Iinclude
LDFLAGS = -lm

SRCS = src/main.c src/file_loader.c src/tokenizer.c src/index.c \
       src/search.c src/persistence.c src/ui.c src/benchmark.c

OBJS = $(SRCS:.c=.o)
TARGET = search_engine
GUI_TARGET = search_gui
ifeq ($(OS),Windows_NT)
GUI_TARGET = search_gui.exe
endif

all: $(TARGET)

.PHONY: gui
gui: $(GUI_TARGET)

$(GUI_TARGET): src/ui.c $(filter-out src/main.o src/ui.o,$(OBJS))
	@pkg-config --atleast-version=4.12 gtk4 || { echo "Install GTK 4.12 or later and pkg-config"; exit 1; }
	$(CC) $(CFLAGS) -DWITH_GTK $(shell pkg-config --cflags gtk4) -o $@ $^ $(shell pkg-config --libs gtk4) $(LDFLAGS)

$(TARGET): $(OBJS)
	$(CC) $(CFLAGS) -o $(TARGET) $(OBJS) $(LDFLAGS)

src/%.o: src/%.c
	$(CC) $(CFLAGS) -c $< -o $@

clean:
	rm -f src/*.o $(TARGET) $(GUI_TARGET) test_runner
