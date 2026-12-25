/* What the files say about themselves, as far as libgme doesn't tell. Used */
/* by ge_engine.cpp.                                                        */

#ifndef GE_META_H
#define GE_META_H

#include "ge_engine.h"

#ifdef __cplusplus
extern "C" {
#endif

/* NSF, NSF2 and NSFe: fills in 'info'. Returns NULL, or what is wrong with */
/* the file.                                                               */
const char *ge_meta_read(const unsigned char *buf, unsigned long len, ge_tune_info *info);

/* Bytes of the file that are for libgme: NSF2 metadata comes after them. */
unsigned long ge_meta_emu_size(const unsigned char *buf, unsigned long len);

/* The same files: the name of a song, empty if there is none. */
void ge_meta_song_name(const unsigned char *buf, unsigned long len, const ge_tune_info *info,
                       unsigned int song, char *name);

/* The other formats: adds what libgme leaves out to 'info', which has its */
/* format and songs filled in: the start song, and times (AY, SAP, VGM).   */
void ge_meta_more(const unsigned char *buf, unsigned long len, ge_tune_info *info);

/* Copies text (at most 'max' bytes) to 'dest' (GE_STR_SIZE bytes), without */
/* control characters and spaces around it. Unknown ("<?>", "?") is empty.  */
void ge_copy_text(char *dest, const unsigned char *src, unsigned long max, int utf8);

/* Nonzero if 's' is valid UTF-8 (or plain ASCII). */
int ge_is_utf8(const char *s);

/* A time as seconds or m:ss, with an optional fraction, in milliseconds.  */
/* -1 if 's' (at most 'max' bytes) doesn't start with one.                 */
long ge_parse_time(const char *s, unsigned long max);

#ifdef __cplusplus
}
#endif

#endif
