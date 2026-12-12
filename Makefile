CC = gcc
CFLAGS = -Wall -Wextra -pedantic -std=c11 -Iinclude
LDFLAGS = -lm

SRCS = src/main.c src/file_loader.c src/tokenizer.c src/index.c \
       src/search.c src/persistence.c src/ui.c src/benchmark.c

OBJS = $(SRCS:.c=.o)
TARGET = search_engine

all: $(TARGET)

.PHONY: gui
gui: search_gui.exe

search_gui.exe: src/ui.c $(filter-out src/main.o src/ui.o,$(OBJS))
	$(CC) $(CFLAGS) -DWITH_GTK $(shell pkg-config --cflags gtk4) -o $@ $^ $(shell pkg-config --libs gtk4) $(LDFLAGS)

$(TARGET): $(OBJS)
	$(CC) $(CFLAGS) -o $(TARGET) $(OBJS) $(LDFLAGS)

src/%.o: src/%.c
	$(CC) $(CFLAGS) -c $< -o $@

clean:
	rm -f src/*.o $(TARGET) search_gui.exe test_runner
