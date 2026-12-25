/*
->==================================================<-
->= gme.demuxer - (C) 2026 OnyxSoft                =<-
->==================================================<-
->= File     : ge_engine.cpp                       =<-
->==================================================<-

ge_engine.h on libgme. It uses libgme's emulator classes and not its C
interface (gme.cpp), which would bring in the effects buffer with its
std::vectors.
*/

#include "ge_cmalloc.h"   /* first: libgme's headers have inline code calling malloc() and free() */

#include "Nsf_Emu.h"
#include "Ym2612_Emu.h"
extern "C" {
#include "ext/emu2413.h"
}

#include <string.h>

#include "ge_engine.h"
#include "ge_meta.h"
#include "ge_detect.h"
#include "ge_inflate.h"

/* Always played in blocks of this size: where libgme finds silence depends */
/* on it, and a song shouldn't depend on the player's buffers.              */

#define BLOCK_FRAMES 512

struct ge_player
{
   Music_Emu *emu;
   long pos, avail;              /* frames in buf: next one, and how many */
   long done;                    /* frames taken from libgme */
   long length, fade;            /* see ge_player_set_length() */
   int ended;
   int gain;                     /* volume, 65536 = 100% */
   short buf[BLOCK_FRAMES * 2];
};

static void copy_msg(char *dest, unsigned long size, const char *src)
{
   if (!dest || !size) return;
   strncpy(dest, src ? src : "unknown error", size - 1);
   dest[size - 1] = 0;
}

void ge_init(void)
{
   OPLL *opll = OPLL_new(3579545, 3579545 / 72);   /* fills in emu2413's tables */

   if (opll) OPLL_delete(opll);

   Ym2612_Emu ym2612;                              /* and the YM2612's */
   ym2612.set_rate(44100, 7670453);
}

void ge_default_settings(ge_settings *settings)
{
   settings->rate = 44100;
   settings->volume = 100;
   settings->detect_silence = 1;
}

/*=----------------------------- formats -------------------------------------*
 *                                                                            *
 *----------------------------------------------------------------------------*/
static gme_type_t type_of(int format)
{
   switch (format)
   {
      case GE_FORMAT_NSF:
      case GE_FORMAT_NSF2: return gme_nsf_type;
      case GE_FORMAT_NSFE: return gme_nsfe_type;
      case GE_FORMAT_AY:   return gme_ay_type;
      case GE_FORMAT_GBS:  return gme_gbs_type;
      case GE_FORMAT_GYM:  return gme_gym_type;
      case GE_FORMAT_HES:  return gme_hes_type;
      case GE_FORMAT_KSS:  return gme_kss_type;
      case GE_FORMAT_SAP:  return gme_sap_type;
      case GE_FORMAT_SP2:  return gme_sp2_type;
      case GE_FORMAT_SPC:  return gme_spc_type;
      case GE_FORMAT_VGM:  return gme_vgm_type;
   }
   return NULL;
}

const char *ge_format_name(int format)
{
   static const char *const names[] = { "?", "NSF", "NSF2", "NSFe", "AY", "GBS", "GYM", "HES", "KSS", "SAP", "SP2",
                                        "SPC", "VGM", "VGZ" };

   return names[((format > 0) && (format <= GE_FORMAT_VGZ)) ? format : 0];
}

static int is_nsf(int format)
{
   return (format == GE_FORMAT_NSF) || (format == GE_FORMAT_NSF2) || (format == GE_FORMAT_NSFE);
}
/*=*/

/*=----------------------------- ge_unpack() ---------------------------------*
 * A file that is cut short or damaged is unpacked as far as it goes.         *
 *----------------------------------------------------------------------------*/
int ge_unpack(const unsigned char *buf, unsigned long len, unsigned char **out, unsigned long *outlen)
{
   unsigned long size, again;

   *out = NULL;
   *outlen = 0;
   if (ge_detect(buf, len) != GE_FORMAT_VGZ) return 0;

   ge_gunzip(buf, len, NULL, GE_MAX_FILE, &size);  /* how much is it? */
   if (!size) return GE_ERR_DATA;
   if (!(*out = (unsigned char*)ge_malloc(size))) return GE_ERR_MEMORY;
   ge_gunzip(buf, len, *out, size, &again);
   *outlen = size;
   return 0;
}
/*=*/

/*=----------------------------- load_emu() ----------------------------------*
 * An emulator with the tune loaded.                                          *
 *----------------------------------------------------------------------------*/
static Music_Emu *load_emu(const unsigned char *buf, unsigned long len, int format,
                           unsigned int rate, int *err, char *msg, unsigned long msgsize)
{
   Music_Emu *emu = type_of(format)->new_emu();
   const char *error;

   if (!emu) error = "Out of memory";
   else
   {
      /* Nsf_Emu::nes_eq, libgme's default. It is set by a static constructor, */
      /* which nothing runs in a class, so it's all zeros there. The other     */
      /* emulators set theirs when they are made.                              */

      if (is_nsf(format)) emu->set_equalizer(Music_Emu::make_equalizer(-1.0, 80));

      emu->set_autoload_playback_limit(false);     /* SPC, SP2: see ge_player_set_length() */
      error = emu->set_sample_rate(rate);
      if (!error)
      {
         long size = (long)ge_meta_emu_size(buf, len);

         /* the formats with one song per file only play from libgme's own copy: */
         /* start_track() reads a table which load_mem() doesn't make             */

         if (type_of(format)->track_count == 1)
         {
            Mem_File_Reader in(buf, size);
            error = emu->load(in);
         }
         else error = emu->load_mem(buf, size);
      }
      if (!error) emu->clear_playlist();           /* ge_meta.c has read it */
      if (!error) return emu;
   }

   *err = strcmp(error, "Out of memory") ? GE_ERR_DATA : GE_ERR_MEMORY;
   copy_msg(msg, msgsize, error);
   delete emu;
   return NULL;
}
/*=*/

/*=----------------------------- song_times() --------------------------------*
 * Length and fade of a song, as libgme has them.                             *
 *----------------------------------------------------------------------------*/
static void song_times(ge_tune_info *info, unsigned int song, const track_info_t *t)
{
   info->length_ms[song] = info->fade_ms[song] = GE_TIME_DEFAULT;

   if (t->length > 0)
   {
      info->length_ms[song] = t->length;
      if (t->fade_length > 0) info->fade_ms[song] = t->fade_length;
      else if (info->format != GE_FORMAT_AY) info->fade_ms[song] = 0;
      info->timed[song] = 1;
   }
   else if ((t->loop_length > 0) && (t->intro_length >= 0) && (t->loop_length < 0x20000000) &&
            (t->intro_length < 0x20000000))
   {
      info->length_ms[song] = t->intro_length + 2 * t->loop_length;
      info->timed[song] = 1;
   }
}
/*=*/

/*=----------------------------- read_info() ---------------------------------*
 * 'info' for the formats other than NSF and NSFe.                            *
 *----------------------------------------------------------------------------*/
static int read_info(const unsigned char *buf, unsigned long len, const Music_Emu *emu, ge_tune_info *info)
{
   track_info_t *t = new (std::nothrow) track_info_t;
   unsigned int i;
   int count = emu->track_count();

   if (!t) return GE_ERR_MEMORY;
   if (count > GE_MAX_SONGS) count = GE_MAX_SONGS;

   info->songs = (count > 0) ? count : 0;
   info->songs_known = !((info->format == GE_FORMAT_HES) || ((info->format == GE_FORMAT_KSS) && (count == 256)));

   for (i = 0; i < info->songs; i++)
   {
      info->track[i] = (unsigned char)i;
      info->length_ms[i] = info->fade_ms[i] = GE_TIME_DEFAULT;
      if (!emu->track_info(t, (int)i)) song_times(info, i, t);
   }

   if (info->songs)
   {
      ge_meta_more(buf, len, info);

      if (!emu->track_info(t, (int)info->start_song - 1))
      {
         const char *title = t->game, *album = "";

         if ((info->songs == 1) && t->song[0])
         {
            title = t->song;
            album = t->game;
         }

         info->utf8 = ge_is_utf8(title) && ge_is_utf8(album) && ge_is_utf8(t->author) && ge_is_utf8(t->copyright) &&
                      ge_is_utf8(t->dumper) && ge_is_utf8(t->comment);
         ge_copy_text(info->title, (const unsigned char*)title, GE_STR_SIZE, info->utf8);
         ge_copy_text(info->album, (const unsigned char*)album, GE_STR_SIZE, info->utf8);
         ge_copy_text(info->author, (const unsigned char*)t->author, GE_STR_SIZE, info->utf8);
         ge_copy_text(info->copyright, (const unsigned char*)t->copyright, GE_STR_SIZE, info->utf8);
         ge_copy_text(info->ripper, (const unsigned char*)t->dumper, GE_STR_SIZE, info->utf8);
         ge_copy_text(info->comment, (const unsigned char*)t->comment, GE_STR_SIZE, info->utf8);
      }
   }

   delete t;
   return 0;
}
/*=*/

/*=----------------------------- ge_tune_inspect() ---------------------------*
 *                                                                            *
 *----------------------------------------------------------------------------*/
int ge_tune_inspect(const unsigned char *buf, unsigned long len, ge_tune_info *info,
                    char *msg, unsigned long msgsize)
{
   const char *error = NULL;
   Music_Emu *emu;
   int err = 0, format = ge_detect(buf, len);

   if (!type_of(format)) error = "not a format libgme plays";
   else if (is_nsf(format)) error = ge_meta_read(buf, len, info);
   else
   {
      memset(info, 0, sizeof(*info));
      info->format = format;
   }

   if (error)
   {
      copy_msg(msg, msgsize, error);
      return GE_ERR_DATA;
   }

   if (!(emu = load_emu(buf, len, format, 44100, &err, msg, msgsize))) return err;

   if (!is_nsf(format))
   {
      if ((err = read_info(buf, len, emu, info))) copy_msg(msg, msgsize, "Out of memory");
      else if (!info->songs)
      {
         copy_msg(msg, msgsize, "the file has no songs");
         err = GE_ERR_DATA;
      }
   }

   delete emu;
   return err;
}
/*=*/

/*=----------------------------- ge_song_texts() -----------------------------*
 *                                                                            *
 *----------------------------------------------------------------------------*/
void ge_song_texts(const unsigned char *buf, unsigned long len, const ge_tune_info *info,
                   unsigned int song, ge_song_text *text)
{
   text->name[0] = text->game[0] = text->author[0] = 0;
   if (!song || (song > info->songs)) return;

   if (is_nsf(info->format))
   {
      ge_meta_song_name(buf, len, info, song, text->name);
      strcpy(text->game, info->title);
      strcpy(text->author, info->author);
      return;
   }

   track_info_t *t = new (std::nothrow) track_info_t;
   Music_Emu *emu = type_of(info->format)->new_info();     /* only reads the texts */

   if (t && emu && !emu->load_mem(buf, (long)len) && !emu->track_info(t, info->track[song - 1]))
   {
      ge_copy_text(text->name, (const unsigned char*)t->song, GE_STR_SIZE, info->utf8);
      ge_copy_text(text->game, (const unsigned char*)t->game, GE_STR_SIZE, info->utf8);
      ge_copy_text(text->author, (const unsigned char*)t->author, GE_STR_SIZE, info->utf8);
   }

   delete emu;
   delete t;
}
/*=*/

/*=----------------------------- ge_player_open() ----------------------------*
 *                                                                            *
 *----------------------------------------------------------------------------*/
ge_player *ge_player_open(const unsigned char *buf, unsigned long len, unsigned int song,
                          const ge_settings *settings, int *err, char *msg, unsigned long msgsize)
{
   ge_player *p;
   Music_Emu *emu;
   int format = ge_detect(buf, len), track = 0;
   const char *error = NULL;

   *err = GE_ERR_DATA;

   if (!type_of(format)) error = "not a format libgme plays";
   else if ((settings->rate < 8000) || (settings->rate > 96000)) error = "unsupported sample rate";
   else
   {
      /* only the start song and the playlist of NSF files need the tune info */

      if (is_nsf(format) || !song)
      {
         ge_tune_info *info = new (std::nothrow) ge_tune_info;

         if (!info)
         {
            *err = GE_ERR_MEMORY;
            error = "Out of memory";
         }
         else if ((*err = ge_tune_inspect(buf, len, info, msg, msgsize)))
         {
            delete info;
            return NULL;
         }
         else
         {
            if (!song) song = info->start_song;
            if (song > info->songs) error = "no such song";
            else track = info->track[song - 1];
            *err = GE_ERR_DATA;
         }
         delete info;
      }
      else track = (int)song - 1;
   }

   if (error)
   {
      copy_msg(msg, msgsize, error);
      return NULL;
   }

   if (!(emu = load_emu(buf, len, format, settings->rate, err, msg, msgsize))) return NULL;

   if (!(p = new (std::nothrow) ge_player))
   {
      *err = GE_ERR_MEMORY;
      error = "Out of memory";
   }
   else
   {
      memset(p, 0, sizeof(*p));
      p->emu = emu;
      p->gain = (int)(((settings->volume < GE_MAX_VOLUME) ? settings->volume : GE_MAX_VOLUME) * 65536 / 100);
      p->length = GE_MAX_FRAMES;

      emu->ignore_silence(!settings->detect_silence);

      /* an error here may be just a warning, with the song playing on */

      error = emu->start_track(track);
      if (!error || !emu->track_ended())
      {
         *err = 0;
         return p;
      }
      *err = strcmp(error, "Out of memory") ? GE_ERR_DATA : GE_ERR_MEMORY;
   }

   copy_msg(msg, msgsize, error);
   delete emu;
   delete p;
   return NULL;
}
/*=*/

void ge_player_set_length(ge_player *p, long length, long fade)
{
   if (length < 0) length = 0;
   if (fade < 0) fade = 0;
   if (length > GE_MAX_FRAMES) length = GE_MAX_FRAMES;
   if (fade > GE_MAX_FRAMES - length) fade = GE_MAX_FRAMES - length;
   p->length = length;
   p->fade = fade;
}

static inline short clip(long long s)
{
   return (short)((s > 32767) ? 32767 : ((s < -32768) ? -32768 : s));
}

/*=----------------------------- fill() --------------------------------------*
 * The next block in p->buf. Returns 0 at the end of the song.               *
 *----------------------------------------------------------------------------*/
static int fill(ge_player *p)
{
   long i, n = p->length + p->fade - p->done;

   if (p->ended || (n <= 0)) return 0;
   if (n > BLOCK_FRAMES) n = BLOCK_FRAMES;

   if (p->emu->play(BLOCK_FRAMES * 2, p->buf)) p->ended = 1;
   if (p->emu->track_ended()) p->ended = 1;

   if (p->gain != 65536)
   {
      for (i = 0; i < n * 2; i++) p->buf[i] = clip(((long long)p->buf[i] * p->gain) >> 16);
   }

   for (i = (p->done < p->length) ? p->length - p->done : 0; i < n; i++)
   {
      int gain = (int)(((long long)(p->length + p->fade - p->done - i) << 15) / p->fade);

      p->buf[i * 2] = (short)((p->buf[i * 2] * gain) >> 15);
      p->buf[i * 2 + 1] = (short)((p->buf[i * 2 + 1] * gain) >> 15);
   }

   p->done += n;
   p->pos = 0;
   p->avail = n;
   return 1;
}
/*=*/

/*=----------------------------- ge_player_render() --------------------------*
 *                                                                            *
 *----------------------------------------------------------------------------*/
long ge_player_render(ge_player *p, short *out, long frames)
{
   long n, done = 0;

   while (done < frames)
   {
      if ((p->pos == p->avail) && !fill(p)) break;
      n = p->avail - p->pos;
      if (n > frames - done) n = frames - done;
      memcpy(out + done * 2, p->buf + p->pos * 2, (size_t)n * 2 * sizeof(short));
      p->pos += n;
      done += n;
   }

   return done;
}
/*=*/

void ge_player_close(ge_player *p)
{
   if (!p) return;
   delete p->emu;
   delete p;
}
