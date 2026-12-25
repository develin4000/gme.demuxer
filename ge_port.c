/*
->==================================================<-
->= gme.demuxer - (C) 2026 OnyxSoft                =<-
->==================================================<-
->= File     : ge_port.c                           =<-
->==================================================<-

See ge_port.h. Songs are switched inside ge_port_render(), so a pull that
crosses the end of a song gets the end of one and the start of the next
in the same buffer, without a gap.
*/

#include "ge_port.h"

/* The song 'n' songs after the start song, as ports count them. */

static unsigned int song_at(const ge_tune_info *info, unsigned int n)
{
   return (info->start_song - 1 + n) % info->songs + 1;
}

static long frames_of(const ge_port *p, long ms)
{
   long long n = ((long long)ms * p->settings->rate + 999) / 1000;

   return (n > GE_MAX_FRAMES) ? GE_MAX_FRAMES : (long)n;
}

void ge_port_times(ge_tune_info *info, long length, long fade)
{
   unsigned int i;

   for (i = 0; i < info->songs; i++)
   {
      if ((info->length_ms[i] < 0) && length) info->length_ms[i] = length;
      if (info->fade_ms[i] < 0) info->fade_ms[i] = fade;
   }
}

/*=----------------------------- ge_port_song_frames() -----------------------*
 *                                                                            *
 *----------------------------------------------------------------------------*/
long long ge_port_song_frames(const ge_port *p, unsigned int song)
{
   long long n;

   if (p->info->length_ms[song - 1] < 0) return -1;
   n = (long long)frames_of(p, p->info->length_ms[song - 1]) + frames_of(p, p->info->fade_ms[song - 1]);
   return (n > GE_MAX_FRAMES) ? GE_MAX_FRAMES : n;
}
/*=*/

/*=----------------------------- ge_port_init() ------------------------------*
 *                                                                            *
 *----------------------------------------------------------------------------*/
int ge_port_init(ge_port *p, unsigned int port, int all, const unsigned char *data, unsigned long size,
                 const ge_tune_info *info, const ge_settings *settings, ge_port_log_func log, void *log_ctx)
{
   unsigned int i;

   p->frame_counter = 0;
   p->port = port;
   p->chain = 1;
   p->index = 0;
   p->ended = 0;
   p->player = 0;
   p->data = data;
   p->size = size;
   p->info = info;
   p->settings = settings;
   p->log = log;
   p->log_ctx = log_ctx;
   p->song = song_at(info, port - 1);

   if (all && (port == 1) && (info->songs > 1))
   {
      p->chain = info->songs;

      for (i = 0; i < info->songs; i++)
      {
         if (info->length_ms[i] < 0) p->chain = 1;        /* a song without end */
      }
   }

   p->segment_end = ge_port_song_frames(p, p->song);
   p->frame_length = p->segment_end;
   for (i = 1; i < p->chain; i++) p->frame_length += ge_port_song_frames(p, song_at(info, i));

   return p->chain > 1;
}
/*=*/

/*=----------------------------- open_song() ---------------------------------*
 * A player for p->song, logging if it fails.                                 *
 *----------------------------------------------------------------------------*/
static int open_song(ge_port *p, char *msg, unsigned long msgsize)
{
   ge_settings settings = *p->settings;
   char why[128];
   int err = 0;

   if (!msg)
   {
      msg = why;
      msgsize = sizeof(why);
   }

   if (p->info->timed[p->song - 1]) settings.detect_silence = 0;

   if (!(p->player = ge_player_open(p->data, p->size, p->song, &settings, &err, msg, msgsize)))
   {
      if (p->log) p->log(p->log_ctx, p->song, msg);
      return err ? err : GE_ERR_DATA;
   }

   if (p->info->length_ms[p->song - 1] >= 0)
   {
      ge_player_set_length(p->player, frames_of(p, p->info->length_ms[p->song - 1]),
                           frames_of(p, p->info->fade_ms[p->song - 1]));
   }
   return 0;
}
/*=*/

void ge_port_stop(ge_port *p)
{
   if (p->player)
   {
      ge_player_close(p->player);
      p->player = 0;
   }
}

/*=----------------------------- ge_port_start() -----------------------------*
 *                                                                            *
 *----------------------------------------------------------------------------*/
int ge_port_start(ge_port *p, char *msg, unsigned long msgsize)
{
   ge_port_stop(p);

   /* back to the first song and the full length (an early end shortens it) */

   ge_port_init(p, p->port, p->chain > 1, p->data, p->size, p->info, p->settings, p->log, p->log_ctx);

   return open_song(p, msg, msgsize);
}
/*=*/

/* The song playing ends now: what was left of it comes off the length. */

static void skip_rest(ge_port *p)
{
   if (p->segment_end < 0) p->frame_length = p->frame_counter;
   else p->frame_length -= p->segment_end - p->frame_counter;
   p->segment_end = p->frame_counter;
}

/*=----------------------------- next_song() ---------------------------------*
 * Goes on with the next song of the chain. Returns 0 after the last one.     *
 *----------------------------------------------------------------------------*/
static int next_song(ge_port *p)
{
   while (p->index + 1 < p->chain)
   {
      ge_port_stop(p);
      p->ended = 0;
      p->index++;
      p->song = song_at(p->info, p->index);
      p->segment_end += ge_port_song_frames(p, p->song);

      if (!open_song(p, 0, 0)) return 1;
      skip_rest(p);                                      /* can't play it: skip it */
      p->ended = 1;
   }
   return 0;
}
/*=*/

/*=----------------------------- ge_port_render() ----------------------------*
 *                                                                            *
 *----------------------------------------------------------------------------*/
long ge_port_render(ge_port *p, short *out, long frames)
{
   long done = 0;

   while (done < frames)
   {
      long n = frames - done, got;

      if (p->ended || ((p->segment_end >= 0) && (p->frame_counter >= p->segment_end)))
      {
         if (!next_song(p)) break;
         continue;
      }

      if (!p->player) break;

      if ((p->segment_end >= 0) && (p->segment_end - p->frame_counter < n)) n = (long)(p->segment_end - p->frame_counter);

      got = ge_player_render(p->player, out + 2 * done, n);
      p->frame_counter += got;
      done += got;

      if (got < n)                                       /* it fell silent, or ended by itself */
      {
         p->ended = 1;
         skip_rest(p);
      }
   }

   return done;
}
/*=*/
