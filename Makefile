CC     ?= gcc
CFLAGS ?= -O2 -Wall -Wextra
LIBS    = -lm

ifeq ($(OS),Windows_NT)
  LIBS += -lws2_32
  EXE   = .exe
endif

all: relief$(EXE) tests$(EXE)

relief$(EXE): src/main.c src/algos.c src/algos.h
	$(CC) $(CFLAGS) -o $@ src/main.c src/algos.c $(LIBS)

tests$(EXE): src/tests.c src/algos.c src/algos.h
	$(CC) $(CFLAGS) -o $@ src/tests.c src/algos.c $(LIBS)

test: tests$(EXE)
	./tests$(EXE)

run: relief$(EXE)
	./relief$(EXE)

clean:
	rm -f relief relief.exe tests tests.exe
