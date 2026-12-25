/* libgme's Ym2413_Emu (FM sound of the Master System) on emu2413. libgme   */
/* itself only has a stub (Ym2413_Emu.cpp), which turns VGM files that use   */
/* the chip down, although emu2413 comes with it for the NES' VRC7.          */

#define OPLL Ym2413_opll         /* libgme has a struct OPLL, emu2413 a typedef */
#include "Ym2413_Emu.h"
#undef OPLL
extern "C" {
#include "ext/emu2413.h"
}

#define CHIP ((OPLL*)opll)

Ym2413_Emu::Ym2413_Emu() : opll(0) { }

Ym2413_Emu::~Ym2413_Emu()
{
   if (opll) OPLL_delete(CHIP);
}

int Ym2413_Emu::set_rate(double sample_rate, double clock_rate)
{
   if (opll) OPLL_delete(CHIP);

   if (clock_rate < 1000000) clock_rate = 1000000;       /* nonsense in damaged files */
   if (clock_rate > 10000000) clock_rate = 10000000;

   if (!(opll = (Ym2413_opll*)OPLL_new((uint32_t)clock_rate, (uint32_t)(sample_rate + 0.5)))) return 1;
   if (!CHIP->conv && ((uint32_t)clock_rate / 72 != CHIP->rate) && ((uint32_t)(clock_rate / 72 + 0.5) != CHIP->rate)) return 1;
   reset();
   return 0;
}

void Ym2413_Emu::reset()
{
   OPLL_reset(CHIP);
   OPLL_setChipType(CHIP, 0);
   OPLL_resetPatch(CHIP, OPLL_2413_TONE);
   OPLL_setMask(CHIP, 0);
}

void Ym2413_Emu::write(int addr, int data)
{
   OPLL_writeReg(CHIP, (uint32_t)(addr & 0x3F), (uint8_t)data);
}

void Ym2413_Emu::mute_voices(int mask)
{
   if (opll) OPLL_setMask(CHIP, (uint32_t)mask & 0x3FFF);
}

/* No volume is set. Measured next to libgme's PSG: the loudest preset, at   */
/* full volume, is about 2 dB (RMS) below a full square wave. How that        */
/* compares to a real Master System hasn't been checked.                     */

void Ym2413_Emu::run(int pair_count, sample_t *out)
{
   for (; pair_count > 0; pair_count--, out += 2)
   {
      int s = out[0] + OPLL_calc(CHIP);

      if (s > 32767) s = 32767;
      if (s < -32768) s = -32768;
      out[0] = out[1] = (sample_t)s;
   }
}
