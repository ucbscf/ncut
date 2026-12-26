CFLAGS=-O

all: ncut

ncut: ncut.o
	$(CC) $(LDFLAGS) -o $@ ncut.o

ncut.o: ncut.c lf.h

test: ncut
	tests/run.sh ./ncut

clean:
	rm -f ncut ncut.o

.PHONY: all test clean
