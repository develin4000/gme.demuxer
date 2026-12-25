/* Which format a file is, from its first bytes. Shared by recognize.c and */
/* the engine, so they always agree. No C library in here.                 */

#ifndef GE_DETECT_H
#define GE_DETECT_H

#include "ge_engine.h"

#define GE_DETECT_SIZE 32        /* bytes ge_detect() looks at, at most */

static int ge_starts_with(const unsigned char *h, unsigned long len, const char *sig, unsigned long n)
{
   if (len < n) return 0;
   while (n--) if (*h++ != (unsigned char)*sig++) return 0;
   return 1;
}

/* 'len' is the length of the file, or of what has been read of it. Returns */
/* GE_FORMAT_..., or 0. A gzip file is a VGZ only if a VGM is packed in it: */
/* that is for the caller to find out.                                      */

static int ge_detect(const unsigned char *h, unsigned long len)
{
#define GE_SIG(s) ge_starts_with(h, len, s, sizeof(s) - 1)
   if (GE_SIG("NESM\x1A")) return ((len > 5) && (h[5] == 2)) ? GE_FORMAT_NSF2 : GE_FORMAT_NSF;
   if (GE_SIG("NSFE")) return GE_FORMAT_NSFE;
   if (GE_SIG("ZXAYEMUL")) return GE_FORMAT_AY;
   if (GE_SIG("GBS\x01")) return GE_FORMAT_GBS;
   if (GE_SIG("GYMX")) return GE_FORMAT_GYM;
   if (GE_SIG("HESM")) return GE_FORMAT_HES;
   if (GE_SIG("KSCC") || GE_SIG("KSSX")) return GE_FORMAT_KSS;
   if (GE_SIG("SAP\r\n")) return GE_FORMAT_SAP;
   if (GE_SIG("KSPC\x1A")) return GE_FORMAT_SP2;
   if (GE_SIG("SNES-SPC700 Sound File Data")) return GE_FORMAT_SPC;
   if (GE_SIG("Vgm ")) return GE_FORMAT_VGM;
   if (GE_SIG("\x1F\x8B\x08")) return GE_FORMAT_VGZ;
#undef GE_SIG
   return 0;
}

#endif
