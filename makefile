# $VER: makefile 1.0 (25.12.2026)  gme.demuxer
#
#   make                  the class, with ppc-morphos-gcc-9 / g++-9
#   make -C tests check   the host tests

VERSION     =   51

CC = ppc-morphos-gcc-9
CXX = ppc-morphos-g++-9
LIBVSTRING = libvstring/
SRC = gme/src
include gme.mk

CFLAGS += -noixemul -O2 -fno-toplevel-reorder -fomit-frame-pointer -mno-prototype -mcpu=604e -mmultiple -DUSE_INLINE_STDARG
CFLAGS += -W -Wall -Wpointer-arith -Wno-parentheses -fno-asynchronous-unwind-tables
CFLAGS += -I$(LIBVSTRING) -I. -Iport

# libgme and the engine: C++11 without exceptions or RTTI
GMEFLAGS = -noixemul -O2 -fomit-frame-pointer -mcpu=604e -fno-asynchronous-unwind-tables -W -Wall \
           $(GME_FLAGS) -DBLARGG_BIG_ENDIAN -I. -Iport -I$(SRC)
CXXFLAGS = $(GMEFLAGS) -std=c++11 -fno-exceptions -fno-rtti
# libgme's own files, with malloc() going to the pools
CMALLOC  = -include port/ge_cmalloc.h
# own C library functions: keep GCC from turning their loops into calls to themselves
LIBCFLAGS = -fno-builtin -fno-tree-loop-distribute-patterns

LD = $(CXX)
LDFLAGS = -nostartfiles -nostdlib -noixemul -L$(LIBVSTRING) -Wl,-Map,$(OUTPUT).map

# From libnix's libc.a only the maths functions; the check after linking
# makes sure of it.
LIBNIXC = /gg/ppc-morphos/lib/libnix/libc.a
LIBS = -lvstring $(LIBNIXC) -lgcc
ALLOWED_MEMBERS = e_exp.o e_log.o e_pow.o s_sin.o s_cos.o e_sqrt.o s_floor.o s_ceil.o \
                  k_sin.o k_cos.o k_rem_pio2.o e_rem_pio2.o s_scalbn.o s_copysign.o s_fabs.o

STRIP = ppc-morphos-strip --strip-unneeded --remove-section .comment
DOCPATH = ../../../docs/
DIST = /ram/
RELEASE = /ram/
VER := $(shell grep "define VERS " class_version.h | cut -d " " -f 5 | tr -d "\042" )
OUTPUT = gme.demuxer

GME_OBJS = $(addprefix $(SRC)/,$(addsuffix .o,$(basename $(GME_SRCS))))
PORT_OBJS = port/ge_rt_morphos.o port/ge_libc_morphos.o port/ge_cxxrt.o port/ge_snprintf.o port/ge_ym2413.o
OBJS = class.o ge_engine.o ge_meta.o ge_port.o $(PORT_OBJS) $(GME_OBJS)

ROOTPATH = ../../../../../../
-include $(ROOTPATH)SDK.global

#===============================================================================

.PHONY: all dist clean install install-iso single-dist release check-link

all: $(OUTPUT)

dist: $(OUTPUT)

clean:
	-rm -f $(OBJS) *.bak *.s *.db *.map $(OUTPUT) recognize recognize.db recognize.o
	make -C $(LIBVSTRING) clean

install: all
	mkdir -p /SYS/Classes/Multimedia
	cp $(OUTPUT) /SYS/Classes/Multimedia/
	-flushlib $(OUTPUT)

install-iso: all
	mkdir -p $(ISOPATH)MorphOS/Classes/Multimedia
	cp $(OUTPUT) $(ISOPATH)MorphOS/Classes/Multimedia/

doc: $(OUTPUT).doc $(OUTPUT).guide $(OUTPUT).html

single-dist: $(OUTPUT) doc
	echo $(OUTPUT)-$(VER)
	mkdir -p $(OUTPUT)-$(VER)
	cp $(OUTPUT) $(OUTPUT)-$(VER)
	cp $(DOCPATH)guide/$(OUTPUT).guide $(OUTPUT)-$(VER)/
	cp $(DOCPATH)text/$(OUTPUT).doc $(OUTPUT)-$(VER)/
	cd $(OUTPUT)-$(VER); md5sum $(OUTPUT) >$(OUTPUT).md5
	rm -rf $(DIST)$(OUTPUT)-$(VER)
	mv $(OUTPUT)-$(VER) $(DIST)
	cd $(DIST); lha -r a $(OUTPUT)-$(VER).lha $(OUTPUT)-$(VER)

release: $(OUTPUT) doc
	mkdir -p $(RELEASE)Reggae
	mkdir -p $(RELEASE)Reggae/classes
	cp $(OUTPUT) $(RELEASE)Reggae/classes
	mkdir -p $(RELEASE)Reggae/docs
	mkdir -p $(RELEASE)Reggae/docs/guide
	cp $(DOCPATH)guide/$(OUTPUT).guide $(RELEASE)Reggae/docs/guide/
	mkdir -p $(RELEASE)Reggae/docs/html
	cp $(DOCPATH)html/$(OUTPUT).html $(RELEASE)Reggae/docs/html/
	mkdir -p $(RELEASE)Reggae/docs/text
	cp $(DOCPATH)text/$(OUTPUT).doc $(RELEASE)Reggae/docs/text/

sdk:
	@$(AUTODOC) $(AUTODOCFLAGS) -o $(OUTPUT).$(AUTODOCPOSTFIX) class.c
	mkdir -p $(SDKPATH)$(SDKROOT)$(SDKDOCSREGGAE)
	cp $(OUTPUT).$(AUTODOCPOSTFIX) $(SDKPATH)$(SDKROOT)$(SDKDOCSREGGAE)

#===============================================================================

$(OUTPUT).db: $(OBJS) recognize lib_vstring
	$(LD) $(LDFLAGS) $(OBJS) $(LIBS) -o $(OUTPUT).db
	$(MAKE) --no-print-directory check-link
	ppc-morphos-objcopy --add-section .dtcode=recognize $(OUTPUT).db
	ppc-morphos-objcopy --set-section-flags .dtcode=readonly $(OUTPUT).db

$(OUTPUT): $(OUTPUT).db
	$(STRIP) $(OUTPUT).db -o $(OUTPUT)

# Only the archive members named in ALLOWED_MEMBERS may be linked in, and
# nothing that needs constructors run.
check-link:
	@bad=`grep -oE '(libc|libstdc\+\+)\.a\([^)]*\)' $(OUTPUT).map | sed -E 's/.*\((.*)\)/\1/' | sort -u | \
	      grep -vxF $(addprefix -e ,$(ALLOWED_MEMBERS)) || true`; \
	 if [ -n "$$bad" ]; then echo "check-link: unexpected members of libc.a or libstdc++.a linked:" $$bad; exit 1; fi
	@if ppc-morphos-objdump -h $(OUTPUT).db | grep -qE ' \.(ctors|dtors|init_array|fini_array) '; then \
	   echo "check-link: static constructors or destructors linked in"; exit 1; fi
	@echo "check-link: ok"

recognize.o: recognize.c ge_detect.h ge_inflate.h ge_engine.h class_version.h debug.h
	$(CC) -noixemul -O2 -fno-toplevel-reorder -c recognize.c -o recognize.o
	@ppc-morphos-nm recognize.o | grep -q '^00000000 T ClassAttributes' || \
	   { echo "recognize.c: ClassAttributes() isn't first in the code"; rm -f recognize.o; exit 1; }

recognize.db: recognize.o
	$(CC) -noixemul -s -nostdlib -o recognize.db recognize.o -labox

recognize: recognize.db
	ppc-morphos-objcopy -R .comment recognize.db recognize

$(OUTPUT).doc:
	robodoc class.c $@ ASCII TOC SORT
	mv $@ $(DOCPATH)text/

$(OUTPUT).guide:
	robodoc class.c $@ GUIDE SORT
	mv $@ $(DOCPATH)guide/

$(OUTPUT).html:
	robodoc class.c $@ HTML SORT
	mv $@ $(DOCPATH)html/


lib_vstring:
	make -C $(LIBVSTRING)

#===============================================================================

HDRS = $(wildcard *.h port/*.h $(SRC)/*.h $(SRC)/ext/*.h) gme.mk

class.o ge_meta.o ge_port.o port/ge_rt_morphos.o port/ge_snprintf.o: %.o: %.c $(HDRS)
	$(CC) $(CFLAGS) -c $< -o $@

port/ge_libc_morphos.o: port/ge_libc_morphos.c $(HDRS)
	$(CC) $(CFLAGS) $(LIBCFLAGS) -c $< -o $@

$(GME_OBJS): EXTRA = $(CMALLOC)

%.o: %.cpp $(HDRS)
	$(CXX) $(CXXFLAGS) $(EXTRA) -c $< -o $@

$(SRC)/%.o: $(SRC)/%.c $(HDRS)
	$(CC) $(GMEFLAGS) $(EXTRA) -c $< -o $@
