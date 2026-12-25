/*
->==================================================<-
->= gme.demuxer - (C) 2026 OnyxSoft                =<-
->==================================================<-
->= File     : ge_port.h                           =<-
->==================================================<-

What one output port of the class plays: one song for its length, or with
PlayAllSongs (port 1) all the songs of the file one after another. Plain C
on ge_engine.h, no Reggae, so the host tests (tests/porttest.c) run the
same code as the class. Based on sp_port.c of sidplay.demuxer.
*/

#ifndef GE_PORT_H
#define GE_PORT_H

#include "ge_engine.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Called when a song can't be opened; with all songs, the port goes on */
/* with the next one.                                                    */
typedef void (*ge_port_log_func)(void *ctx, unsigned int song, const char *msg);

typedef struct ge_port
{
   long long frame_counter;      /* frames played since the port started */
   long long frame_length;       /* frames the port plays in all, -1: no end */
   long long segment_end;        /* frame_counter at the end of the song playing, -1: no end */
   unsigned int port;            /* 1-songs */
   unsigned int chain;           /* songs the port plays: 1, or all of them */
   unsigned int index;           /* which of them is playing, 0-chain-1 */
   unsigned int song;            /* the song playing (or to play first), 1-songs */
   int ended;                    /* the song playing ended before its length */
   ge_player *player;            /* NULL until ge_port_start() */

   const unsigned char *data;    /* the file, kept by the caller */
   unsigned long size;
   const ge_tune_info *info;     /* kept by the caller, after ge_port_times() */
   const ge_settings *settings;
   ge_port_log_func log;
   void *log_ctx;
} ge_port;

/* Gives songs without a time in the file 'length' ms (0: no end), and      */
/* songs without a fade 'fade' ms.                                          */
void ge_port_times(ge_tune_info *info, long length, long fade);

/* Port 'port' (1-songs) plays the song 'port - 1' after the start song;   */
/* port 1 with 'all' nonzero plays every song from the start song on.      */
/* Returns nonzero if the port plays all songs: not if the file has only   */
/* one, or a song has no end. Opens nothing. Silence ends a song only if   */
/* its length isn't from the file.                                         */
int ge_port_init(ge_port *p, unsigned int port, int all, const unsigned char *data, unsigned long size,
                 const ge_tune_info *info, const ge_settings *settings, ge_port_log_func log, void *log_ctx);

/* (Re)starts the port at its first song. Returns 0, or GE_ERR_... and the */
/* message in 'msg' if the first song can't be opened.                     */
int ge_port_start(ge_port *p, char *msg, unsigned long msgsize);

/* Renders up to 'frames' stereo frames. Fewer only at the end.            */
long ge_port_render(ge_port *p, short *out, long frames);

/* Closes the player; ge_port_start() can start the port again. */
void ge_port_stop(ge_port *p);

/* Frames a song plays, with its fade. -1: no end. */
long long ge_port_song_frames(const ge_port *p, unsigned int song);

#ifdef __cplusplus
}
#endif

#endif
