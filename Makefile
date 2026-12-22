# ST-Opus - Makefile for the m68k-atari-mint cross tools (or gcc under MiNT)
#
# Copyright (c) 2026 Francis C Bullen
# SPDX-License-Identifier: MIT  (see LICENSE.TXT)
#
#   make            builds STOPUS.PRG for any 68000 machine
#   make CPU=-m68020-60   builds a 68020+ (TT/Falcon) version
#   make install    builds the STOPUS\ folder ready to copy to the Atari
#   make test       tests the STREX port on this machine (needs STREX's
#                   host build: make in its folder, ../STREX by default)
#
# Needs mintlib and gemlib (-lgem).  rexxst.h and rxsdk.c are STREX's SDK,
# copied from STREX (src/); keep them in step with it.

CROSS   ?= m68k-atari-mint-
CC      = $(CROSS)gcc
STRIP   = $(CROSS)strip
CPU     ?= -m68000
CFLAGS  = $(CPU) -O2 -fomit-frame-pointer -Wall
LIBS    = -lgem
HOSTCC  ?= cc
STREX   ?= ../STREX

SRCS    = MAIN.C DRAW.C LISTER.C FILEOPS.C RUN.C TEXTWIN.C DIALOG.C CONFIG.C RXPORT.C
OBJS    = $(SRCS:.C=.O) rxsdk.o
HOSTSRC = tests/HOST.C LISTER.C FILEOPS.C RUN.C CONFIG.C RXPORT.C

all: STOPUS.PRG

STOPUS.PRG: $(OBJS)
	$(CC) $(CFLAGS) -o $@ $(OBJS) $(LIBS)
	$(STRIP) $@

# the sources use upper-case 8.3 names, so tell gcc they are C, not C++
%.O: %.C STOPUS.H rexxst.h
	$(CC) $(CFLAGS) -x c -c $< -o $@

rxsdk.o: rxsdk.c rexxst.h
	$(CC) $(CFLAGS) -std=gnu99 -c rxsdk.c -o $@

# the port, the listers and the file commands on the host, against
# STREX's own RX and REXXD (tests/RUN.SH, tests/PORT.REX)
build/sthost: $(HOSTSRC) rxsdk.c STOPUS.H rexxst.h tests/host/gem.h
	@mkdir -p build
	$(HOSTCC) -O1 -g -Wall -std=gnu99 -D_GNU_SOURCE -Itests/host -I. -x c $(HOSTSRC) -x none rxsdk.c -o $@

test: build/sthost
	sh tests/RUN.SH build/sthost $(STREX)/build

install: STOPUS.PRG
	mkdir -p STOPUS
	mkdir -p STOPUS/STREX
	cp STOPUS.PRG STOPUS.TXT LICENSE.TXT STOPUS
	cp STREX/*.REX STOPUS/STREX
	@echo "Copy the STOPUS folder to your Atari (e.g. C:\\STOPUS)."

clean:
	rm -f $(OBJS) STOPUS.PRG
	rm -rf STOPUS build

.PHONY: all install clean test
