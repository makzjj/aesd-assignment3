CC := $(CROSS_COMPILE)gcc
CFLAGS := -Wall -g

.PHONY: all clean

all: writer

writer: writer.o
	$(CC) -o $@ $^

%.o: %.c
	$(CC) $(CFLAGS) -c -o $@ $<

clean:
	rm -f writer *.o
