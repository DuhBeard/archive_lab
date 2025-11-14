CC = gcc
DEBUG = -g
DEFINES = 
CFLAGS = $(DEBUG) -Wall -Wextra -Wshadow -Wunreachable-code -Wredundant-decls \
        -Wmissing-declarations -Wold-style-definition -Wmissing-prototypes \
        -Wdeclaration-after-statement -Wno-return-local-addr \
		-Wunsafe-loop-optimizations -Wuninitialized -Werror $(DEFINES)
PROG1 = arvik-md4
PROG2 =

PROGS = $(PROG1) 
INCLUDES = arvik.h

all: $(PROGS)

# arvik-md4 build rules
$(PROG1): $(PROG1).o
	$(CC) $(CFLAGS) -o $@ $^ -lmd

$(PROG1).o: $(PROG1).c $(INCLUDES)
	$(CC) $(CFLAGS) -c $<


# Clean and bundles
clean cls:
	rm -f $(PROGS) *.o *~ \#*

tar:
	tar cvfa Lab2_${LOGNAME}.tar.gz *.[c] [mM]akefile

.PHONY: all clean cls tar test
