# The parts of libgme for the class and the host tests: all formats, without
# its C interface (gme.cpp) and effects buffer.

# YM2612 (Mega Drive) emulator, CPU used on a Raspberry Pi 5:
#   MAME   1%    GPL 2 or later, so the class is too
#   GENS   0.5%  LGPL, less exact
#   Nuked  14%   LGPL, exact, libgme's default; too slow for most PowerPCs
YM2612 = MAME

# ($(SRC): gme/src, set before this file is included)
GME_SRCS = $(filter-out gme.cpp Effects_Buffer.cpp Ym2413_Emu.cpp Ym2612_%.cpp,$(notdir $(wildcard $(SRC)/*.cpp))) \
           Ym2612_$(YM2612).cpp ext/emu2413.c

YM2612_DEF = $(subst Nuked,NUKED,$(YM2612))
# wrapv: damaged files can make the mixers overflow, which should only be noise
GME_FLAGS = -DNDEBUG -fwrapv -DVGM_YM2612_$(YM2612_DEF)
