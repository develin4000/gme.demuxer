/*
->==================================================<-
->= gme.demuxer - (C) 2026 OnyxSoft                =<-
->==================================================<-
->= File     : ge_meta.c                           =<-
->==================================================<-

Reads the header of NSF files and the chunks of NSFe files, which NSF2
files may have too, after the program. See https://www.nesdev.org/wiki/NSF,
NSF2 and NSFe. libgme reads some of it as well, but no fade times and no
NSF2 metadata. For the other formats, ge_meta_more() reads what libgme
leaves out.
*/

#include <string.h>

#include "ge_meta.h"

#define NSF_HEADER 0x80
#define TAG(a, b, c, d) (((unsigned long)(a) << 24) | ((unsigned long)(b) << 16) | ((unsigned long)(c) << 8) | (d))

static unsigned long le32(const unsigned char *p)
{
   return ((unsigned long)p[3] << 24) | ((unsigned long)p[2] << 16) | ((unsigned long)p[1] << 8) | p[0];
}

/*=----------------------------- ge_copy_text() ---------------------------------*
 * Copies at most 'max' bytes of text, without control characters and spaces *
 * around it. "<?>" and "?" mean unknown, and give an empty text.             *
 *----------------------------------------------------------------------------*/
void ge_copy_text(char *dest, const unsigned char *src, unsigned long max, int utf8)
{
   int len = 0, end = 0;
   unsigned long i;

   for (i = 0; (i < max) && src[i]; i++)
   {
      unsigned char c = src[i];

      if (len == GE_STR_SIZE - 1)
      {
         /* cut: not in the middle of an UTF-8 character */

         if (utf8 && ((c & 0xC0) == 0x80))
         {
            while (len && (((unsigned char)dest[len - 1] & 0xC0) == 0x80)) len--;
            if (len) len--;
            if (end > len) end = len;
         }
         break;
      }

      if ((c < 32) || (c == 127) || (!utf8 && (c > 127) && (c < 160))) c = ' ';
      if ((c == ' ') && !len) continue;
      dest[len++] = (char)c;
      if (c != ' ') end = len;
   }

   dest[end] = 0;
   if (!strcmp(dest, "<?>") || !strcmp(dest, "?") || !strcmp(dest, "< ? >")) dest[0] = 0;
}
/*=*/

/*=----------------------------- next_chunk() --------------------------------*
 * Steps to the next chunk: *pos is where it starts, and is moved past it.   *
 * Returns 0 at NEND, at the end of the file or at a chunk that is cut short. *
 *----------------------------------------------------------------------------*/
typedef struct chunk
{
   unsigned long tag, size;
   const unsigned char *data;
} chunk;

static int next_chunk(const unsigned char *buf, unsigned long len, unsigned long *pos, chunk *c)
{
   if ((*pos > len) || (len - *pos < 8)) return 0;

   c->size = le32(buf + *pos);
   c->tag = TAG(buf[*pos + 4], buf[*pos + 5], buf[*pos + 6], buf[*pos + 7]);
   c->data = buf + *pos + 8;
   if ((c->tag == TAG('N','E','N','D')) || (c->size > len - *pos - 8)) return 0;
   *pos += 8 + c->size;
   return 1;
}
/*=*/

/*=----------------------------- find_chunks() -------------------------------*
 * Where the chunks start, 0 if there are none.                               *
 *----------------------------------------------------------------------------*/
static unsigned long find_chunks(const unsigned char *buf, unsigned long len)
{
   unsigned long size;

   if ((len >= 4) && !memcmp(buf, "NSFE", 4)) return 4;
   size = ge_meta_emu_size(buf, len);
   return (size < len) ? size : 0;
}
/*=*/

/*=----------------------------- nth_string() --------------------------------*
 * String 'n' of a chunk of NUL terminated strings, NULL if it has fewer.    *
 *----------------------------------------------------------------------------*/
static const unsigned char *nth_string(const chunk *c, unsigned int n, unsigned long *max)
{
   unsigned long i = 0;

   for (; n; n--)
   {
      while ((i < c->size) && c->data[i]) i++;
      if (i >= c->size) return NULL;
      i++;
   }

   if (i >= c->size) return NULL;
   *max = c->size - i;
   return c->data + i;
}
/*=*/

static void chunk_text(char *dest, const chunk *c, unsigned int n)
{
   unsigned long max;
   const unsigned char *s = nth_string(c, n, &max);

   if (s) ge_copy_text(dest, s, max, 1);
}

static long chunk_time(const chunk *c, unsigned int track)
{
   unsigned long v;

   if (!c->data || (c->size / 4 <= track)) return GE_TIME_DEFAULT;
   v = le32(c->data + track * 4);
   return (v > 0x7FFFFFFFUL) ? GE_TIME_DEFAULT : (long)v;
}

unsigned long ge_meta_emu_size(const unsigned char *buf, unsigned long len)
{
   unsigned long size;

   if ((len < NSF_HEADER) || memcmp(buf, "NESM\x1A", 5) || (buf[5] != 2)) return len;
   size = buf[0x7D] | ((unsigned long)buf[0x7E] << 8) | ((unsigned long)buf[0x7F] << 16);
   return (size && (size < len - NSF_HEADER)) ? NSF_HEADER + size : len;
}

/*=----------------------------- ge_meta_read() ------------------------------*
 *                                                                            *
 *----------------------------------------------------------------------------*/
const char *ge_meta_read(const unsigned char *buf, unsigned long len, ge_tune_info *info)
{
   unsigned int i, tracks = 0, start = 0, program = 0;
   unsigned long pos;
   chunk c, times, fades, plst;

   memset(info, 0, sizeof(*info));
   memset(&times, 0, sizeof(times));
   memset(&fades, 0, sizeof(fades));
   memset(&plst, 0, sizeof(plst));

   if ((len > NSF_HEADER) && !memcmp(buf, "NESM\x1A", 5))
   {
      info->format = (buf[5] == 2) ? GE_FORMAT_NSF2 : GE_FORMAT_NSF;
      info->utf8 = (info->format == GE_FORMAT_NSF2);
      tracks = buf[6];
      start = buf[7] ? buf[7] - 1 : 0;
      ge_copy_text(info->title, buf + 0x0E, 32, info->utf8);
      ge_copy_text(info->author, buf + 0x2E, 32, info->utf8);
      ge_copy_text(info->copyright, buf + 0x4E, 32, info->utf8);
      info->pal = ((buf[0x7A] & 3) == 1);
      info->chips = buf[0x7B];
      if (info->format == GE_FORMAT_NSF2) info->unsupported = ((buf[0x7C] & 0x70) != 0);
   }
   else if ((len >= 4) && !memcmp(buf, "NSFE", 4))
   {
      info->format = GE_FORMAT_NSFE;
      info->utf8 = 1;
   }
   else return "not an NSF or NSFe file";

   for (pos = find_chunks(buf, len); pos && next_chunk(buf, len, &pos, &c); )
   {
      if ((c.tag == TAG('I','N','F','O')) && (info->format == GE_FORMAT_NSFE))
      {
         if (c.size < 8) return "damaged file (INFO chunk)";
         info->pal = ((c.data[6] & 3) == 1);
         info->chips = c.data[7];
         tracks = (c.size > 8) ? c.data[8] : 1;
         start = (c.size > 9) ? c.data[9] : 0;
      }
      else if (c.tag == TAG('D','A','T','A')) program = (tracks && c.size);   /* INFO comes first */
      else if (c.tag == TAG('a','u','t','h'))
      {
         chunk_text(info->title, &c, 0);
         chunk_text(info->author, &c, 1);
         chunk_text(info->copyright, &c, 2);
         chunk_text(info->ripper, &c, 3);
      }
      else if (c.tag == TAG('t','i','m','e')) times = c;
      else if (c.tag == TAG('f','a','d','e')) fades = c;
      else if (c.tag == TAG('p','l','s','t')) plst = c;
   }

   info->songs_known = 1;
   if (!tracks) return "the file has no songs";
   if ((info->format == GE_FORMAT_NSFE) && !program) return "the file has no program";

   /* The playlist, without tracks that don't exist. It begins with its    */
   /* first entry; the spec doesn't say what the start song means with one. */

   for (i = 0; (i < plst.size) && (info->songs < GE_MAX_SONGS); i++)
   {
      if (plst.data[i] < tracks) info->track[info->songs++] = plst.data[i];
   }

   if (info->songs) info->start_song = 1;
   else
   {
      info->songs = tracks;
      for (i = 0; i < tracks; i++) info->track[i] = (unsigned char)i;
      info->start_song = (start < tracks) ? start + 1 : 1;
   }

   /* times go by track, not by place in the playlist */

   for (i = 0; i < info->songs; i++)
   {
      info->length_ms[i] = chunk_time(&times, info->track[i]);
      info->timed[i] = (info->length_ms[i] >= 0);
      info->fade_ms[i] = chunk_time(&fades, info->track[i]);
   }

   return NULL;
}
/*=*/

/*=----------------------------- ge_meta_song_name() -------------------------*
 *                                                                            *
 *----------------------------------------------------------------------------*/
void ge_meta_song_name(const unsigned char *buf, unsigned long len, const ge_tune_info *info,
                       unsigned int song, char *name)
{
   unsigned long pos;
   chunk c;

   name[0] = 0;
   if (!song || (song > info->songs)) return;

   for (pos = find_chunks(buf, len); pos && next_chunk(buf, len, &pos, &c); )
   {
      if (c.tag == TAG('t','l','b','l')) chunk_text(name, &c, info->track[song - 1]);
   }
}
/*=*/

/*=----------------------------- ge_is_utf8() --------------------------------*
 *                                                                            *
 *----------------------------------------------------------------------------*/
int ge_is_utf8(const char *s)
{
   const unsigned char *p = (const unsigned char*)s;

   while (*p)
   {
      int n = (*p < 0x80) ? 0 : ((*p >= 0xC2) && (*p < 0xE0)) ? 1 : ((*p & 0xF0) == 0xE0) ? 2 :
              ((*p >= 0xF0) && (*p < 0xF5)) ? 3 : -1;

      if (n < 0) return 0;
      for (p++; n; n--, p++) if ((*p & 0xC0) != 0x80) return 0;
   }
   return 1;
}
/*=*/

/*=----------------------------- ge_parse_time() -----------------------------*
 *                                                                            *
 *----------------------------------------------------------------------------*/
long ge_parse_time(const char *s, unsigned long max)
{
   unsigned long i = 0, total = 0, unit;
   int part, digits = 0;

   for (part = 0; part < 2; part++)
   {
      unsigned long v = 0;

      for (digits = 0; (i < max) && (s[i] >= '0') && (s[i] <= '9'); i++, digits++)
      {
         if (digits < 6) v = v * 10 + (s[i] - '0');
      }
      if (!digits || (digits > 6)) return -1;
      total = total * 60 + v;
      if (part || (i >= max) || (s[i] != ':')) break;
      i++;
   }

   if (total > 2000000) return -1;
   total *= 1000;

   if ((i < max) && (s[i] == '.'))
   {
      for (i++, unit = 100; (i < max) && (s[i] >= '0') && (s[i] <= '9'); i++, unit /= 10) total += (s[i] - '0') * unit;
   }
   return (long)total;
}
/*=*/

static void set_time(ge_tune_info *info, unsigned int song, long length, long fade)
{
   info->length_ms[song] = length;
   info->fade_ms[song] = fade;
   info->timed[song] = 1;
}

/*=----------------------------- sap_more() ----------------------------------*
 * Lines of text up to $FF $FF. DEFSONG is the start song, from 0; there is   *
 * a TIME for each song, with LOOP after it if it doesn't end by itself.      *
 *----------------------------------------------------------------------------*/
static void sap_more(const unsigned char *buf, unsigned long len, ge_tune_info *info)
{
   unsigned long i = 5, n, j;
   unsigned int song = 0;

   for (; (i < len) && (buf[i] != 0xFF); i += n + 1)
   {
      const char *line = (const char*)buf + i;

      for (n = 0; (i + n < len) && (line[n] != '\n'); n++) ;

      if ((n > 8) && !memcmp(line, "DEFSONG ", 8))
      {
         unsigned long v = 0;

         for (j = 8; (j < n) && (line[j] >= '0') && (line[j] <= '9') && (v < 1000); j++) v = v * 10 + (line[j] - '0');
         if (v < info->songs) info->start_song = (unsigned int)v + 1;
      }
      else if ((n > 5) && !memcmp(line, "TIME ", 5) && (song < info->songs))
      {
         long ms = ge_parse_time(line + 5, n - 5);
         int loop = 0;

         for (j = 5; j + 4 <= n; j++) if (!memcmp(line + j, "LOOP", 4)) loop = 1;
         if (ms > 0) set_time(info, song, ms, loop ? GE_TIME_DEFAULT : 0);
         song++;
      }
   }
}
/*=*/

/* Follows an AY file's pointer at 'pos': a signed offset from itself.      */
/* Returns where 'size' bytes are, or 0.                                    */

static unsigned long ay_pointer(const unsigned char *buf, unsigned long len, unsigned long pos, unsigned long size)
{
   long to;

   if (!pos || (pos > len) || (len - pos < 2)) return 0;
   to = (buf[pos] << 8) | buf[pos + 1];
   if (!to) return 0;
   if (to & 0x8000) to -= 0x10000;
   to += (long)pos;
   return ((to > 0) && ((unsigned long)to <= len) && (len - (unsigned long)to >= size)) ? (unsigned long)to : 0;
}

/*=----------------------------- ge_meta_more() ------------------------------*
 *                                                                            *
 *----------------------------------------------------------------------------*/
void ge_meta_more(const unsigned char *buf, unsigned long len, ge_tune_info *info)
{
   unsigned int start = 1, i;               /* from 1 */

   info->start_song = 1;

   switch (info->format)
   {
      case GE_FORMAT_AY:                    /* times in 1/50 s */
         if (len < 20) break;
         start = buf[17] + 1;
         for (i = 0; i < info->songs; i++)
         {
            unsigned long tracks = ay_pointer(buf, len, 18, info->songs * 4), song;
            long length, fade;

            if (!tracks || !(song = ay_pointer(buf, len, tracks + i * 4 + 2, 8))) continue;
            length = (buf[song + 4] << 8) | buf[song + 5];
            fade = (buf[song + 6] << 8) | buf[song + 7];
            if (length) set_time(info, i, length * 20, fade ? fade * 20 : GE_TIME_DEFAULT);
         }
         break;

      case GE_FORMAT_GBS:
         if (len > 5) start = buf[5];
         break;

      case GE_FORMAT_HES:
         if (len > 5) start = buf[5] + 1;
         break;

      case GE_FORMAT_KSS:                   /* only with the extended header */
         if ((len >= 0x20) && (buf[3] == 'X') && (buf[0x0E] == 0x10)) start = (buf[0x18] | (buf[0x19] << 8)) + 1;
         break;

      case GE_FORMAT_SAP:
         sap_more(buf, len, info);
         return;

      case GE_FORMAT_VGM:                   /* times in 1/44100 s; the loop is part of the total */
         if (len >= 0x40)
         {
            unsigned long long total = le32(buf + 0x18), loop = le32(buf + 0x20);

            if (!le32(buf + 0x1C) || (loop > total)) loop = 0;
            total = (total + loop) * 1000 / 44100;
            if (total && (total < 0x7FFFFFFF)) set_time(info, 0, (long)total, loop ? GE_TIME_DEFAULT : 0);
         }
         break;
   }

   info->start_song = ((start >= 1) && (start <= info->songs)) ? start : 1;
}
/*=*/
