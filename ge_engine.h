/*
->==================================================<-
->= gme.demuxer - (C) 2026 OnyxSoft                =<-
->==================================================<-
->= File     : ge_engine.h                         =<-
->==================================================<-

A C interface to Game_Music_Emu (libgme) for the class and the host tests:
what a tune file holds, and a player for one of its songs.

Formats: every one libgme has, see GE_FORMAT_... below.
*/

#ifndef GE_ENGINE_H
#define GE_ENGINE_H

#ifdef __cplusplus
extern "C" {
#endif

#define GE_ERR_DATA     1        /* errors: not a tune libgme can play */
#define GE_ERR_MEMORY   2

#define GE_MAX_SONGS    256
#define GE_STR_SIZE     256      /* text buffers, including the NUL */
#define GE_MAX_VOLUME   400
#define GE_MAX_FILE     0x4000000   /* the largest file, unpacked: 64 MB */

#define GE_FORMAT_NSF   1
#define GE_FORMAT_NSF2  2
#define GE_FORMAT_NSFE  3
#define GE_FORMAT_AY    4        /* ZX Spectrum, Amstrad CPC */
#define GE_FORMAT_GBS   5        /* Game Boy */
#define GE_FORMAT_GYM   6        /* Mega Drive/Genesis */
#define GE_FORMAT_HES   7        /* PC Engine/TurboGrafx-16 */
#define GE_FORMAT_KSS   8        /* MSX, Master System, Game Gear */
#define GE_FORMAT_SAP   9        /* Atari XL/XE */
#define GE_FORMAT_SP2   10       /* Super Nintendo, a collection */
#define GE_FORMAT_SPC   11       /* Super Nintendo */
#define GE_FORMAT_VGM   12       /* Master System, Game Gear, Mega Drive, BBC Micro */
#define GE_FORMAT_VGZ   13       /* VGM packed with gzip: only from ge_detect(), see ge_unpack() */

#define GE_CHIP_VRC6    0x01     /* NES expansion sound chips, as in the NSF header */
#define GE_CHIP_VRC7    0x02
#define GE_CHIP_FDS     0x04
#define GE_CHIP_MMC5    0x08
#define GE_CHIP_N163    0x10
#define GE_CHIP_5B      0x20

#define GE_TIME_DEFAULT (-1)     /* the file doesn't give this time */

/* Frames a player plays at most (3.4 hours at 44100 Hz): libgme counts */
/* samples in 32 bits, and would start to fade out after 2^30 of them.  */
#define GE_MAX_FRAMES   0x1FF00000L

typedef struct ge_tune_info
{
   int format;                   /* GE_FORMAT_... */
   int utf8;                     /* texts are UTF-8, else as in the file (mostly ISO-8859-1) */
   char title[GE_STR_SIZE];      /* of the whole file; without control characters, may be empty */
   char album[GE_STR_SIZE];      /* the game, if 'title' is the name of the file's only song */
   char author[GE_STR_SIZE];
   char copyright[GE_STR_SIZE];
   char ripper[GE_STR_SIZE];
   char comment[GE_STR_SIZE];
   unsigned int songs;           /* 1-256: the playlist's, if the file has one */
   int songs_known;              /* 0: the format doesn't say (HES, KSS), 'songs' is 256 */
   unsigned int start_song;      /* 1-songs, the song to play by default */
   unsigned int chips;           /* GE_CHIP_... */
   int pal;                      /* NSF: for PAL only */
   int unsupported;              /* needs NSF2 features libgme lacks (IRQ...), may play wrong */
   unsigned char track[GE_MAX_SONGS];   /* the file's track number, from 0, of each song */
   unsigned char timed[GE_MAX_SONGS];   /* nonzero: length_ms is the file's */
   long length_ms[GE_MAX_SONGS];        /* without the fade, or GE_TIME_DEFAULT; a looped VGM */
                                        /* or GYM plays its loop twice                        */
   long fade_ms[GE_MAX_SONGS];          /* or GE_TIME_DEFAULT */
} ge_tune_info;

typedef struct ge_song_text      /* any of them may be empty */
{
   char name[GE_STR_SIZE];
   char game[GE_STR_SIZE];
   char author[GE_STR_SIZE];
} ge_song_text;

typedef struct ge_settings
{
   unsigned int rate;            /* output sample rate in Hz, 8000-96000 */
   unsigned int volume;          /* percent, 0-GE_MAX_VOLUME; above 100 loud parts may clip */
   int detect_silence;           /* nonzero: skip silence at the start (2 s at most), and */
                                 /* end the song after 6 s of silence                     */
} ge_settings;

typedef struct ge_player ge_player;

/* Once, before anything else and by one task: libgme has tables to set up. */
void ge_init(void);

/* 44100 Hz, 100%, detecting silence. */
void ge_default_settings(ge_settings *settings);

/* Unpacks a VGZ file. *out is NULL if 'buf' isn't packed, else a new     */
/* buffer with the VGM file, to be freed with ge_free() (port/ge_rt.h).    */
/* Returns 0, or GE_ERR_...                                                */
int ge_unpack(const unsigned char *buf, unsigned long len, unsigned char **out, unsigned long *outlen);

/* "NSF", "SPC" ... */
const char *ge_format_name(int format);

/* Reads the tune in 'buf' into 'info'. Returns 0, or GE_ERR_... with a    */
/* message in 'msg' (of 'msgsize' bytes; may be NULL).                     */
int ge_tune_inspect(const unsigned char *buf, unsigned long len, ge_tune_info *info,
                    char *msg, unsigned long msgsize);

/* What the file says about song 'song' (1-songs). 'info' is               */
/* ge_tune_inspect()'s.                                                    */
void ge_song_texts(const unsigned char *buf, unsigned long len, const ge_tune_info *info,
                   unsigned int song, ge_song_text *text);

/* A player for song 'song' (1-songs, 0: the start song), at its start.     */
/* Returns NULL, sets *err and 'msg' if it can't. 'buf' must stay as it is  */
/* until the player is closed.                                              */
ge_player *ge_player_open(const unsigned char *buf, unsigned long len, unsigned int song,
                          const ge_settings *settings, int *err, char *msg, unsigned long msgsize);

/* The song plays 'length' frames, then fades out for 'fade' frames, then  */
/* ends. Call before the first ge_player_render(). Without it the song     */
/* plays until it falls silent, or GE_MAX_FRAMES.                          */
void ge_player_set_length(ge_player *p, long length, long fade);

/* Renders up to 'frames' stereo frames of native endian 16-bit samples.   */
/* Returns the number rendered, fewer than asked only at the end of the    */
/* song. Allocates nothing.                                                */
long ge_player_render(ge_player *p, short *out, long frames);

void ge_player_close(ge_player *p);

#ifdef __cplusplus
}
#endif

#endif
