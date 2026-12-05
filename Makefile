CC = gcc
CFLAGS = -Wall -Wextra -Os -std=c11 -Iinclude $(shell pkg-config --cflags gtk+-3.0)
LDFLAGS = $(shell pkg-config --libs gtk+-3.0)

TARGET = urgences_app
HEADERS = $(wildcard include/*.h)
CORE_SRCS = src/patient_abr.c src/file_priorite.c src/soins_dossiers.c src/modules_comp.c
UI_SRCS = src/ui_gtk.c src/main.c
OBJS = $(CORE_SRCS:.c=.o) $(UI_SRCS:.c=.o)

all: $(TARGET)

$(TARGET): $(OBJS)
	$(CC) $(OBJS) -o $(TARGET) $(LDFLAGS)

src/%.o: src/%.c $(HEADERS)
	$(CC) $(CFLAGS) -c $< -o $@

# Verification du backend sans GTK (utile pour tester les structures de donnees)
test:
	$(CC) -Wall -Wextra -Os -std=c11 -Iinclude $(CORE_SRCS) tests/test_backend.c -o test_backend
	./test_backend
	rm -f test_backend

run: $(TARGET)
	./$(TARGET)

clean:
	rm -f $(OBJS) $(TARGET) test_backend

.PHONY: all test run clean
