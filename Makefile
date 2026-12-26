CFLAGS=-O

all: ncut

ncut: ncut.o
	$(CC) $(LDFLAGS) -o $@ ncut.o

ncut.o: ncut.c lf.h

clean:
	rm -f ncut ncut.o

.PHONY: all clean
