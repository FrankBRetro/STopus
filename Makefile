# ST-Opus - Makefile for the m68k-atari-mint cross tools (or gcc under MiNT)
#
# Copyright (c) 2026 Francis C Bullen
# SPDX-License-Identifier: MIT  (see LICENSE.TXT)
#
#   make            builds STOPUS.PRG for any 68000 machine
#   make CPU=-m68020-60   builds a 68020+ (TT/Falcon) version
#   make install    builds the STOPUS\ folder ready to copy to the Atari
#
# Needs mintlib and gemlib (-lgem).

CROSS   ?= m68k-atari-mint-
CC      = $(CROSS)gcc
STRIP   = $(CROSS)strip
CPU     ?= -m68000
CFLAGS  = $(CPU) -O2 -fomit-frame-pointer -Wall
LIBS    = -lgem

SRCS    = MAIN.C DRAW.C LISTER.C FILEOPS.C RUN.C TEXTWIN.C DIALOG.C CONFIG.C
OBJS    = $(SRCS:.C=.O)

all: STOPUS.PRG

STOPUS.PRG: $(OBJS)
	$(CC) $(CFLAGS) -o $@ $(OBJS) $(LIBS)
	$(STRIP) $@

# the sources use upper-case 8.3 names, so tell gcc they are C, not C++
%.O: %.C STOPUS.H
	$(CC) $(CFLAGS) -x c -c $< -o $@

install: STOPUS.PRG
	mkdir -p STOPUS
	cp STOPUS.PRG STOPUS.TXT LICENSE.TXT STOPUS
	@echo "Copy the STOPUS folder to your Atari (e.g. C:\\STOPUS)."

clean:
	rm -f $(OBJS) STOPUS.PRG
	rm -rf STOPUS

.PHONY: all install clean
