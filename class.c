/*
->==================================================<-
->= gme.demuxer - (C) 2026 OnyxSoft                =<-
->==================================================<-
->= Version  : 51.1                                =<-
->= File     : class.c                             =<-
->= Author   : Stefan Blixth                       =<-
->= Compiled : 2026-12-25                          =<-
->==================================================<-

Reggae demuxer for music from game consoles and home computers (NSF, NSFe,
GBS, SPC, SP2, VGM, VGZ, GYM, HES, KSS, SAP and AY), playing with
Game_Music_Emu (libgme). Built like sidplay.demuxer.

Every song of a file is an output port: port 1 plays the file's start song,
the next ports the songs after it, wrapping around to song 1. A song plays
for its length in the file, else for a default length. See README.md for
the ENV: settings.

Thanks to : Shay Green (blargg) and the libgme authors (LGPLv2.1+)
            Jarek Burczynski, Tatsuyuki Satoh and the MAME team for the YM2612 (GPLv2+)
            Mitsutaka Okazaki for emu2413 (MIT)
            Grzegorz Kraszewski for Reggae and examples
*/

/* Includes... */

typedef char* STRPTR;
typedef const char* CONST_STRPTR;
#define STRPTR_TYPEDEF

#define __NOLIBBASE__

#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/intuition.h>
#include <proto/utility.h>
#include <proto/multimedia.h>
#include <exec/resident.h>
#include <exec/libraries.h>
#include <dos/dosextens.h>
#include <dos/var.h>
#include <libraries/query.h>
#include <clib/alib_protos.h>
#include <clib/debug_protos.h>
#include <classes/multimedia/multimedia.h>
#include <classes/multimedia/sound.h>
#include <classes/multimedia/metadata.h>
#include <libraries/charsets.h>
#include <libvstring.h>

/* basic defs and structures... */

#define SUPERCLASS "multimedia.class"

#include "class_version.h"
#include "ge_engine.h"
#include "ge_meta.h"
#include "ge_port.h"
#include "port/ge_rt.h"
#include "debug.h"


#define GE_READ_CHUNK       65536            // Bytes pulled from the source per MMM_Pull.
#define GE_FIRST_BUFFER     131072           // First size of the buffer for the file, doubled when full.
#define GE_DEFAULT_LENGTH   180              // Seconds a song plays when its length isn't known.
#define GE_DEFAULT_FADE     8                // Seconds it then fades out.

/* ENV: variables */

#define ENV_DEFAULTLENGTH   CLASSNAME "/DefaultLength"
#define ENV_FADELENGTH      CLASSNAME "/FadeLength"
#define ENV_VOLUME          CLASSNAME "/Volume"
#define ENV_PLAYALLSONGS    CLASSNAME "/PlayAllSongs"

struct ClassBase
{
   struct Library          LibNode;
   Class                  *Class;
   APTR                    Seglist;
   struct SignalSemaphore  BaseLock;
   BOOL                    InitFlag;
   const struct TagItem   *Attributes;
};


struct PortData
{
   ge_port Port;                         // What the port plays (ge_port.h); its player is
                                         // opened when the port is set up.
   LONG TrackNum;                        // Song number, for MMETA_TrackNum (kept: passed by pointer).
   STRPTR Title, Album, Author;          // Texts of the song, kept like TrackNum. May be NULL.
};


struct ObjData
{
   char *DataFormat;                     // Data format string, returned by MMA_DataFormat.
   LONG SampleRate;                      // Sample rate, common for all the outputs.
   ULONG Songs;                          // Number of songs and output ports.
   struct PortData *Outputs;             // Array of outputs. Created at MMM_Setup() on input.
   UBYTE *TuneData;                      // Whole file, unpacked, loaded at MMM_Setup() on input. ge_free() it.
   ULONG TuneSize;                       // Size of TuneData in bytes.
   ge_tune_info *Info;                   // What the file holds.
   ge_settings Settings;                 // Player settings.
   BOOL PlayAll;                         // PlayAllSongs: port 1 plays every song in turn.
};


struct Library *SysBase, *DOSBase, *IntuitionBase, *UtilityBase, *MultimediaBase;


ULONG InputFormats[] =
{
   MMF_STREAM,
   0
};

ULONG OutputFormats[] =
{
   MMFC_AUDIO_INT16,
   0
};

#define OBJNAME(obj) XGet(obj, MMA_ObjectName)
#define GET_BASE struct ClassBase *cb = (struct ClassBase*)cl->cl_UserData
#define GET_DATA struct ObjData *d = INST_DATA(cl, obj)
#define UNUSED __attribute__((unused))

/* Prototypes... */

struct Library *LibInit(struct Library *unused, APTR seglist, struct Library *sysb);
struct Library *LibOpen(void);
ULONG LibClose(void);
APTR LibExpunge(void);
ULONG LibReserved(void);
Class *GetClass(void);
IPTR ClassDispatcher(void);



/*=----------------------------- dummy_function() ----------------------------*
 *                                                                            *
 *----------------------------------------------------------------------------*/
LONG dummy_function(void)
{
   debug_print(CLASSNAME " : %s (%d)\n", __func__, __LINE__);
   return -1;
}
/*=*/


/* Resident... */

const char LibName[] = CLASSNAME;
const UBYTE VTag[] = VERSTAG;


struct Resident ROMTag =
{
   RTC_MATCHWORD,
   &ROMTag,
   &ROMTag + 1,
   RTF_EXTENDED | RTF_PPC,
   VERSION,
   NT_LIBRARY,
   0,
   (STRPTR)LibName,
   VSTRING,
   (APTR)LibInit,
   REVISION,
   0
};

APTR JumpTable[] =
{
   (APTR)FUNCARRAY_32BIT_NATIVE,
   (APTR)LibOpen,
   (APTR)LibClose,
   (APTR)LibExpunge,
   (APTR)LibReserved,
   (APTR)GetClass,
   (APTR)0xFFFFFFFF
};


/*=----------------------------- init_class() --------------------------------*
 *                                                                            *
 *----------------------------------------------------------------------------*/
static const struct EmulLibEntry ClassDispatcher_gate =
{
   TRAP_LIB,
   0,
   (void(*)(void))ClassDispatcher
};


Class *init_class(struct ClassBase *cb)
{
   Class *cl = NULL;

   if ((cl = MakeClass(LibName, SUPERCLASS, NULL, sizeof(struct ObjData), 0)))
   {
      cl->cl_Dispatcher.h_Entry = (HOOKFUNC)&ClassDispatcher_gate;
      cl->cl_UserData = (ULONG)cb;
      AddClass(cl);
   }
   cb->Class = cl;

   return cl;
}
/*=*/

/*=----------------------------- init_resources() ----------------------------*
 *                                                                            *
 *----------------------------------------------------------------------------*/
BOOL init_resources(struct ClassBase *cb)
{
   if (!(DOSBase = OpenLibrary("dos.library", 50))) return FALSE;
   if (!(IntuitionBase = OpenLibrary("intuition.library", 50))) return FALSE;
   if (!(UtilityBase = OpenLibrary("utility.library", 50))) return FALSE;
   if (!(MultimediaBase = OpenLibrary("Multimedia/multimedia.class", 55))) return FALSE;
   ge_init();
   if (!(init_class(cb))) return FALSE;

   return TRUE;
}
/*=*/

/*=----------------------------- free_resources() ----------------------------*
 *                                                                            *
 *----------------------------------------------------------------------------*/
void free_resources(void)
{
   if (MultimediaBase) CloseLibrary(MultimediaBase);
   if (UtilityBase) CloseLibrary(UtilityBase);
   if (IntuitionBase) CloseLibrary(IntuitionBase);
   if (DOSBase) CloseLibrary(DOSBase);
   return;
}
/*=*/

/*=----------------------------- LibInit() -----------------------------------*
 *                                                                            *
 *----------------------------------------------------------------------------*/
struct ClassBase *lib_init(struct ClassBase *cb, APTR seglist, UNUSED struct Library *sysbase)
{
   InitSemaphore(&cb->BaseLock);
   cb->Seglist = seglist;
   cb->Attributes = 0;
   return cb;
}

struct Library *LibInit(struct Library *unused, APTR seglist, struct Library *sysbase)
{
   unused = unused;     /* suppress warning */
   SysBase = sysbase;

   return (NewCreateLibraryTags(
      LIBTAG_FUNCTIONINIT, (ULONG)JumpTable,
      LIBTAG_LIBRARYINIT,  (ULONG)lib_init,
      LIBTAG_MACHINE,      MACHINE_PPC,
      LIBTAG_BASESIZE,     sizeof(struct ClassBase),
      LIBTAG_SEGLIST,      (ULONG)seglist,
      LIBTAG_TYPE,         NT_LIBRARY,
      LIBTAG_NAME,         (ULONG)ROMTag.rt_Name,
      LIBTAG_IDSTRING,     (ULONG)ROMTag.rt_IdString,
      LIBTAG_FLAGS,        LIBF_CHANGED | LIBF_SUMUSED,
      LIBTAG_VERSION,      VERSION,
      LIBTAG_REVISION,     REVISION,
      LIBTAG_PUBLIC,       TRUE,
   TAG_END));
}
/*=*/

/*=----------------------------- LibOpen() -----------------------------------*
 *                                                                            *
 *----------------------------------------------------------------------------*/
struct Library *LibOpen(void)
{
   struct ClassBase *cb = (struct ClassBase*)REG_A6;
   struct Library *lib = (struct Library*)cb;

   ObtainSemaphore(&cb->BaseLock);

   if (!cb->InitFlag)
   {
      if (init_resources(cb)) cb->InitFlag = TRUE;
      else
      {
         free_resources();
         lib = NULL;
      }
   }

   if (lib)
   {
      cb->LibNode.lib_Flags &= ~LIBF_DELEXP;
      cb->LibNode.lib_OpenCnt++;
   }

   ReleaseSemaphore(&cb->BaseLock);
   return lib;
}
/*=*/

/*=----------------------------- LibExpunge() --------------------------------*
 *                                                                            *
 *----------------------------------------------------------------------------*/
APTR lib_expunge(struct ClassBase *cb)
{
   APTR seglist = NULL;

   ObtainSemaphore(&cb->BaseLock);

   if (cb->LibNode.lib_OpenCnt == 0)
   {
      if (!cb->Class || FreeClass(cb->Class))
      {
         cb->Class = NULL;
         Forbid();
         Remove((struct Node*)cb);
         Permit();
         free_resources();
         seglist = cb->Seglist;
         FreeMem((UBYTE*)cb - cb->LibNode.lib_NegSize, cb->LibNode.lib_NegSize + cb->LibNode.lib_PosSize);
         cb = NULL;    /* freed memory, no more valid */
      }
      if (cb && cb->Class) AddClass(cb->Class);   /* class still has objects, can't expunge yet */
   }
   else cb->LibNode.lib_Flags |= LIBF_DELEXP;

   if (cb) ReleaseSemaphore(&cb->BaseLock);

   return seglist;
}


APTR LibExpunge(void)
{
   struct ClassBase *cb = (struct ClassBase*)REG_A6;

   return(lib_expunge(cb));
}
/*=*/


/*=----------------------------- LibClose() ----------------------------------*
 *                                                                            *
 *----------------------------------------------------------------------------*/
ULONG LibClose(void)
{
   struct ClassBase *cb = (struct ClassBase*)REG_A6;
   ULONG ret = 0;

   ObtainSemaphore(&cb->BaseLock);

   if (--cb->LibNode.lib_OpenCnt == 0)
   {
      if (cb->LibNode.lib_Flags & LIBF_DELEXP) ret = (ULONG)lib_expunge(cb);
   }

   ReleaseSemaphore(&cb->BaseLock);
   return ret;
}
/*=*/


/*=----------------------------- LibReserved() -------------------------------*
 *                                                                            *
 *----------------------------------------------------------------------------*/
ULONG LibReserved(void)
{
   return 0;
}
/*=*/

/*=----------------------------- GetClass() ----------------------------------*
 *                                                                            *
 *----------------------------------------------------------------------------*/
Class *GetClass(void)
{
   struct ClassBase *cb = (struct ClassBase*)REG_A6;

   return cb->Class;
}
/*=*/


/* Implementation... */

/*=----------------------------- pull_input() --------------------------------*
 * Reads up to 'length' bytes from the input port (0), in chunks, until the   *
 * buffer is full or a pull returns nothing. Returns the bytes actually read. *
 *----------------------------------------------------------------------------*/
static LONG pull_input(Object *obj, UBYTE *buffer, LONG length)
{
   LONG total = 0;

   while (total < length)
   {
      LONG chunk = length - total;
      LONG got;

      if (chunk > GE_READ_CHUNK) chunk = GE_READ_CHUNK;
      got = DoMethod(obj, MMM_Pull, 0, (IPTR)(buffer + total), chunk);
      if (got <= 0) break;             /* end of stream or error */
      total += got;                    /* a short read is not the end yet */
   }

   return total;
}
/*=*/

/*=----------------------------- read_tune() ---------------------------------*
 * Reads the whole input stream, which may be neither seekable nor say how    *
 * long it is, and unpacks it if it's a VGZ.                                  *
 *----------------------------------------------------------------------------*/
static LONG read_tune(Object *obj, UBYTE **data, ULONG *length)
{
   UBYTE *buf = NULL, *unpacked;
   ULONG size = GE_FIRST_BUFFER, len = 0, unpacked_len;
   LONG err;

   for (;;)
   {
      UBYTE *bigger = ge_realloc(buf, size);

      if (!bigger)
      {
         ge_free(buf);
         return MMERR_OUT_OF_MEMORY;
      }
      buf = bigger;
      len += pull_input(obj, buf + len, size - len);
      if (len < size) break;                         /* that was all of it */
      if (size >= GE_MAX_FILE)
      {
         ge_free(buf);
         return MMERR_WRONG_DATA;
      }
      size *= 2;
   }

   if ((err = ge_unpack(buf, len, &unpacked, &unpacked_len)))
   {
      ge_free(buf);
      return (err == GE_ERR_MEMORY) ? MMERR_OUT_OF_MEMORY : MMERR_WRONG_DATA;
   }

   if (unpacked)
   {
      ge_free(buf);
      buf = unpacked;
      len = unpacked_len;
   }

   *data = buf;
   *length = len;
   return 0;
}
/*=*/

/*=----------------------------- is_process() --------------------------------*
 * DOS can only be called from a process.                                     *
 *----------------------------------------------------------------------------*/
static BOOL is_process(void)
{
   return FindTask(NULL)->tc_Node.ln_Type == NT_PROCESS;
}
/*=*/

/*=----------------------------- get_env() -----------------------------------*
 * Reads an ENV: variable into 'buf'. Returns FALSE if it isn't set.          *
 *----------------------------------------------------------------------------*/
static BOOL get_env(CONST_STRPTR name, char *buf, LONG size)
{
   if (!is_process()) return FALSE;
   return GetVar(name, buf, size, GVF_GLOBAL_ONLY) > 0;
}
/*=*/

/*=----------------------------- get_env_time() ------------------------------*
 * A time from an ENV: variable, seconds or m:ss, in milliseconds. *ms is     *
 * left as it is if it isn't set, or isn't a time.                            *
 *----------------------------------------------------------------------------*/
static void get_env_time(CONST_STRPTR name, LONG *ms)
{
   char buf[32];
   LONG v;

   if (get_env(name, buf, sizeof(buf)) && ((v = ge_parse_time(buf, sizeof(buf))) >= 0)) *ms = v;
}
/*=*/

/*=----------------------------- read_settings() -----------------------------*
 * The player settings, and the default length and fade of songs in           *
 * milliseconds (length 0: no end).                                           *
 *----------------------------------------------------------------------------*/
static void read_settings(struct ObjData *d, LONG *length, LONG *fade)
{
   char buf[32];

   ge_default_settings(&d->Settings);
   d->Settings.rate = d->SampleRate;

   *length = GE_DEFAULT_LENGTH * 1000;
   *fade = GE_DEFAULT_FADE * 1000;
   get_env_time(ENV_DEFAULTLENGTH, length);
   get_env_time(ENV_FADELENGTH, fade);

   /* PlayAllSongs: "1", "Yes" or "On" */

   d->PlayAll = FALSE;

   if (get_env(ENV_PLAYALLSONGS, buf, sizeof(buf)))
   {
      d->PlayAll = (buf[0] == '1') || ((buf[0] | 0x20) == 'y') ||
                   (((buf[0] | 0x20) == 'o') && ((buf[1] | 0x20) == 'n'));
   }

   if (get_env(ENV_VOLUME, buf, sizeof(buf)))      /* percent, "%" allowed after */
   {
      ULONG vol = 0, i;

      for (i = 0; (buf[i] >= '0') && (buf[i] <= '9') && (i < 4); i++) vol = vol * 10 + (buf[i] - '0');
      if ((i > 0) && (!buf[i] || (buf[i] == '%') || (buf[i] == ' ') || (buf[i] == '\n')))
         d->Settings.volume = (vol > GE_MAX_VOLUME) ? GE_MAX_VOLUME : vol;
   }
}
/*=*/

/*=----------------------------- log_song() ----------------------------------*
 * ge_port_log_func: a song couldn't be opened.                               *
 *----------------------------------------------------------------------------*/
static void log_song(void *ctx, unsigned int song, const char *msg)
{
   (void)ctx;
   MLOGV(LOG_INFO, "song %ld: %s", song, (IPTR)msg);
}
/*=*/

/*=----------------------------- add_meta() ----------------------------------*
 * Adds text from the file as metadata of the object.                         *
 *----------------------------------------------------------------------------*/
static void add_meta(Object *obj, struct ObjData *d, ULONG port, ULONG id, const char *text)
{
   struct mmopAddMetaItem msg;

   if (!text || !text[0]) return;

   msg.MethodID = MMM_AddMetaItem;
   msg.Port = port;
   msg.MetaID = id;
   msg.Importance = MIMP_MAIN;
   msg.Data = (APTR)text;
   msg.Encoding = d->Info->utf8 ? MIBENUM_UTF_8 : MIBENUM_ISO_8859_1;
   DoMethodA(obj, (Msg)&msg);
}
/*=*/

/*=----------------------------- add_meta_int() ------------------------------*
 * Adds an integer item (MTYPE_INTEGER) to a port. 'value' must stay valid as *
 * long as the object: Data points to it.                                     *
 *----------------------------------------------------------------------------*/
static void add_meta_int(Object *obj, ULONG port, ULONG id, LONG *value)
{
   struct mmopAddMetaItem msg;

   msg.MethodID = MMM_AddMetaItem;
   msg.Port = port;
   msg.MetaID = id;
   msg.Importance = MIMP_MAIN;
   msg.Data = (APTR)value;
   msg.Encoding = 0;
   DoMethodA(obj, (Msg)&msg);
}
/*=*/

/*=----------------------------- add_port_meta() -----------------------------*
 * Song number of a port, as MMETA_TrackNum, and its title: the song's name,  *
 * else "Title (2/5)"; "Title (all 5 songs)" for port 1 with PlayAllSongs.    *
 * Album and author too, if they differ from those of the whole file (SP2),   *
 * or if the title is the song's own.                                         *
 *----------------------------------------------------------------------------*/
static void add_port_meta(Object *obj, struct ObjData *d, ULONG port, ge_song_text *text)
{
   struct PortData *pdat = &d->Outputs[port - 1];
   const char *title = d->Info->title[0] ? d->Info->title : "Song";

   if (d->Info->songs < 2) return;

   if (pdat->Port.chain > 1)
   {
      pdat->Title = FmtNew("%s (all %ld songs)", (IPTR)title, d->Info->songs);
   }
   else
   {
      ge_song_texts(d->TuneData, d->TuneSize, d->Info, pdat->Port.song, text);

      if (text->name[0])
      {
         pdat->Title = StrNew(text->name);
         if (text->game[0]) pdat->Album = StrNew(text->game);
      }
      else if (d->Info->songs_known) pdat->Title = FmtNew("%s (%ld/%ld)", (IPTR)title, pdat->Port.song, d->Info->songs);
      else pdat->Title = FmtNew("%s (%ld)", (IPTR)title, pdat->Port.song);

      if (text->author[0] && !StrEqu(text->author, d->Info->author)) pdat->Author = StrNew(text->author);

      pdat->TrackNum = pdat->Port.song;
      add_meta_int(obj, port, MMETA_TrackNum, &pdat->TrackNum);
   }

   add_meta(obj, d, port, MMETA_Title, pdat->Title);
   add_meta(obj, d, port, MMETA_Album, pdat->Album);
   add_meta(obj, d, port, MMETA_Author, pdat->Author);
}
/*=*/

/*=----------------------------- free_ports() --------------------------------*
 * Closes the players of all the ports, and frees d->Outputs.                 *
 *----------------------------------------------------------------------------*/
static void free_ports(struct ObjData *d)
{
   ULONG i;

   if (d->Outputs)
   {
      for (i = 0; i < d->Info->songs; i++)
      {
         struct PortData *pdat = &d->Outputs[i];

         ge_port_stop(&pdat->Port);
         if (pdat->Title) StrFree(pdat->Title);
         if (pdat->Album) StrFree(pdat->Album);
         if (pdat->Author) StrFree(pdat->Author);
      }
      FreeVec(d->Outputs);
      d->Outputs = NULL;
   }
   d->Songs = 0;
}
/*=*/

/*=----------------------------- free_tune() ---------------------------------*
 * What load_tune() loaded, after free_ports().                               *
 *----------------------------------------------------------------------------*/
static void free_tune(struct ObjData *d)
{
   if (d->Info) FreeVec(d->Info);
   ge_free(d->TuneData);
   d->Info = NULL;
   d->TuneData = NULL;
   d->TuneSize = 0;
}
/*=*/

/*=----------------------------- load_tune() ---------------------------------*
 * Loads the whole file from the input port and finds out what's in it and    *
 * how long its songs are.                                                    *
 *----------------------------------------------------------------------------*/
static LONG load_tune(Object *obj, struct ObjData *d)
{
   LONG err, length, fade;
   char msg[128];

   if ((err = read_tune(obj, &d->TuneData, &d->TuneSize))) return err;

   if (!(d->Info = AllocVec(sizeof(ge_tune_info), MEMF_ANY | MEMF_CLEAR))) err = MMERR_OUT_OF_MEMORY;
   else if ((err = ge_tune_inspect(d->TuneData, d->TuneSize, d->Info, msg, sizeof(msg))))
   {
      MLOGV(LOG_ERRORS, "%s", (IPTR)msg);
      err = (err == GE_ERR_MEMORY) ? MMERR_OUT_OF_MEMORY : MMERR_WRONG_DATA;
   }

   if (err)
   {
      free_tune(d);
      return err;
   }

   read_settings(d, &length, &fade);
   ge_port_times(d->Info, length, fade);

   MLOGV(LOG_INFO, "%s, %ld songs, %ld bytes", (IPTR)ge_format_name(d->Info->format), d->Info->songs, d->TuneSize);
   if (d->Info->unsupported) MLOGV(LOG_INFO, "uses NSF2 features that aren't emulated, may play wrong", 0);
   return 0;
}
/*=*/

/* Methods... */


/*=----------------------------- New() ---------------------------------------*
 *                                                                            *
 *----------------------------------------------------------------------------*/
IPTR New(Class *cl, Object *obj, struct opSet *msg)
{
   LONG newobj = 0;

   if ((obj = (Object*)DoSuperMethodA(cl, obj, (Msg)msg)))
   {
      GET_DATA;

      DoMethod(obj, MMM_LockObject);

      DoMethod(obj, MMM_AddPort, 0);
      DoMethod(obj, MMM_SetPort, 0, MMA_Port_Type, MDP_TYPE_INPUT);
      DoMethod(obj, MMM_SetPort, 0, MMA_Port_FormatsTable, (ULONG)InputFormats);
      DoMethod(obj, MMM_SetPort, 0, MMA_Port_Format, MMF_STREAM);

      d->Outputs = NULL;
      d->SampleRate = 44100;

      DoMethod(obj, MMM_UnlockObject);
      newobj = (IPTR)obj;
   }

   if (!newobj) CoerceMethod(cl, obj, OM_DISPOSE);

   return newobj;
}
/*=*/

/*=----------------------------- Dispose() -----------------------------------*
 *                                                                            *
 *----------------------------------------------------------------------------*/
IPTR Cleanup(Class *cl, Object *obj, struct mmopCleanup *msg);

IPTR Dispose(Class *cl, Object *obj, Msg msg)
{
   struct mmopCleanup cmsg = { MMM_Cleanup, 0 };

   Cleanup(cl, obj, &cmsg);    /* frees what an omitted MMM_Cleanup left behind */
   return DoSuperMethodA(cl, obj, msg);
}
/*=*/

/*=----------------------------- Get() ---------------------------------------*
 *                                                                            *
 *----------------------------------------------------------------------------*/
IPTR Get(Class *cl, Object *obj, struct opGet *msg)
{
   GET_DATA;

   switch (msg->opg_AttrID)
   {
      case MMA_Sound_Channels:
         *msg->opg_Storage = 2;
      return TRUE;

      case MMA_Sound_BitsPerSample:
         *msg->opg_Storage = 16;
      return TRUE;

      case MMA_MediaType:
         *msg->opg_Storage = MMT_SOUND;
      return TRUE;

      case MMA_Sound_SampleRate:
         *msg->opg_Storage = d->SampleRate;
      return TRUE;

      case MMA_DataFormat:
         *(char**)msg->opg_Storage = d->DataFormat;
      return TRUE;

      default: return DoSuperMethodA(cl, obj, (Msg)msg);
   }
}
/*=*/

/****** gme.demuxer/MMA_Sound_FrameCount *************************************
*
* NAME
*   MMA_Sound_FrameCount (V51) [..G.Q], QUAD*
*
* FUNCTION
*   Frames the song of an output port plays: its length from the file, or
*   the default length, with the fade. Not known for a port whose songs
*   play without end (DefaultLength 0). For port 1 with PlayAllSongs, the
*   total of all songs. If a song ends by itself before that, the total is
*   shortened.
*
*****************************************************************************
*
*/

/*=----------------------------- GetPort() -----------------------------------*
 *                                                                            *
 *----------------------------------------------------------------------------*/
IPTR GetPort(Class *cl, Object *obj, struct mmopGetPort *msg)
{
   GET_DATA;
   struct PortData *pd = NULL;

   if (d->Outputs && (msg->Port >= 1) && (msg->Port <= d->Songs)) pd = &d->Outputs[msg->Port - 1];

   switch (msg->Attribute)
   {
      case MMA_Sound_Channels:
      case MMA_Sound_SampleRate:
      case MMA_Sound_BitsPerSample:
      case MMA_DataFormat:
      case MMA_MediaType:
      return DoMethod(obj, OM_GET, msg->Attribute, (ULONG)msg->Storage);

      case MMA_Sound_FrameCount:
         if (!pd || (pd->Port.frame_length < 0)) break;
         *(QUAD*)msg->Storage = pd->Port.frame_length;
      return TRUE;

      case MMA_Sound_Volume:
         *msg->Storage = 65536;
      return TRUE;

      case MMA_StreamPosFrames:
         if (!pd) break;
         *(QUAD*)msg->Storage = pd->Port.frame_counter;
      return TRUE;

      case MMA_StreamPosTime:
         if (!pd) break;
         *(QUAD*)msg->Storage = MediaAudioFrameToTime(pd->Port.frame_counter, d->SampleRate);
      return TRUE;
   }
   return (DoSuperMethodA(cl, obj, (Msg)msg));
}
/*=*/

/****** gme.demuxer/MMM_Pull *************************************************
*
* NAME
*   MMM_Pull (V51)
*
* SYNOPSIS
*   bytes = DoMethod(obj, MMM_Pull, ULONG port, APTR buffer, ULONG length);
*
* FUNCTION
*   Fetches block of emulated audio stream. Block length in bytes must be
*   evenly divisible by 4 (size of one stereo 16-bit audio frame). The
*   stream ends after the length of the song (see MMA_Sound_FrameCount),
*   or if the song ends by itself.
*
* INPUTS
*   - obj, object to perform the method on.
*   - port, number of port, must be one of outputs.
*   - buffer, a memory buffer for pulled data, must be aligned to 16-byte
*     boundary (preferrably allocated with MediaAllocMem()).
*   - length, amount of pulled data in bytes.
*
* RESULT
*   - bytes, number of bytes pulled actually. Zero means end of data or
*     error, error code is available via MMA_ErrorCode attribute.
*
*****************************************************************************
*
*/

IPTR Pull(Class *cl, Object *obj, struct mmopPull *msg)
{
   GET_DATA;
   LONG bytes;

   bytes = DoMethod(obj, MMM_PrePull, msg->Port, (LONG)msg->Buffer, msg->Length);

   if (bytes == MMM_PREPULL_NOT_DONE)
   {
      struct PortData *pdat;
      LONG want, got;

      bytes = 0;

      if (!d->Outputs || (msg->Port < 1) || (msg->Port > d->Songs) || !d->Outputs[msg->Port - 1].Port.player)
      {
         SETERR(MMERR_WRONG_ARGUMENTS);
         return DoMethod(obj, MMM_PostPull, msg->Port, (LONG)msg->Buffer, 0);
      }

      pdat = &d->Outputs[msg->Port - 1];

      /* only whole audio frames, 4 bytes each; ge_port_render() stops at */
      /* the end of the song, or of the last song with PlayAllSongs       */

      want = msg->Length >> 2;
      got = (want > 0) ? ge_port_render(&pdat->Port, msg->Buffer, want) : 0;
      bytes = got << 2;

      if (got < want) SETERR(MMERR_END_OF_DATA);
   }

   return DoMethod(obj, MMM_PostPull, msg->Port, (LONG)msg->Buffer, bytes);
}
/*=*/

//==============================================================================================
// Setup()
//==============================================================================================

IPTR Setup(Class *cl, Object *obj, struct mmopSetup *msg)
{
   GET_DATA;
   IPTR result = FALSE;

   if (msg->Port == 0)
   {
      LONG err;
      const char *format;
      ge_song_text *text;

      if (d->TuneData) return TRUE;               /* set up already */

      if ((err = load_tune(obj, d)))
      {
         SETERR(err);
         return FALSE;
      }

      add_meta(obj, d, 0, MMETA_Title, d->Info->title);
      add_meta(obj, d, 0, MMETA_Album, d->Info->album);
      add_meta(obj, d, 0, MMETA_Author, d->Info->author);
      add_meta(obj, d, 0, MMETA_Copyright, d->Info->copyright);
      add_meta(obj, d, 0, MMETA_Comment, d->Info->comment);

      format = ge_format_name(d->Info->format);
      text = AllocVec(sizeof(ge_song_text), MEMF_ANY);

      if (d->Info->songs_known) d->DataFormat = FmtNew("%s (%ld song%s)", (IPTR)format, d->Info->songs, (IPTR)((d->Info->songs == 1) ? "" : "s"));
      else d->DataFormat = StrNew((STRPTR)format);

      if (text && d->DataFormat && (d->Outputs = AllocVec(d->Info->songs * sizeof(struct PortData), MEMF_ANY | MEMF_CLEAR)))
      {
         ULONG port;

         d->Songs = d->Info->songs;

         for (port = 1; port <= d->Songs; port++)
         {
            struct PortData *pdat = &d->Outputs[port - 1];

            if (ge_port_init(&pdat->Port, port, d->PlayAll, d->TuneData, d->TuneSize, d->Info, &d->Settings, log_song, NULL))
               MLOGV(LOG_INFO, "port 1 plays all %ld songs", d->Info->songs);
            else if ((port == 1) && d->PlayAll && (d->Info->songs > 1))
               MLOGV(LOG_INFO, "PlayAllSongs: a song has no end (DefaultLength 0)", 0);

            if (!DoMethod(obj, MMM_AddPort, port)) break;
            DoMethod(obj, MMM_SetPort, port, MMA_Port_Type, MDP_TYPE_OUTPUT);
            DoMethod(obj, MMM_SetPort, port, MMA_Port_FormatsTable, (ULONG)OutputFormats);
            DoMethod(obj, MMM_SetPort, port, MMA_Port_Format, MMFC_AUDIO_INT16);
            add_port_meta(obj, d, port, text);
         }

         /* if not all ports could be added, play the songs that could */

         if (port > 1)
         {
            d->Songs = port - 1;
            result = TRUE;
         }
      }

      if (text) FreeVec(text);

      if (!result)
      {
         SETERR(MMERR_OUT_OF_MEMORY);
         free_ports(d);
         if (d->DataFormat) FmtFree(d->DataFormat);
         d->DataFormat = NULL;
         free_tune(d);
      }
   }
   else if (d->Outputs && (msg->Port <= d->Songs))
   {
      struct PortData *pdat = &d->Outputs[msg->Port - 1];
      int err;

      /* (re)starts at the beginning, also if set up again; a failure is logged */

      if (!(err = ge_port_start(&pdat->Port, NULL, 0))) result = TRUE;
      else SETERR((err == GE_ERR_MEMORY) ? MMERR_OUT_OF_MEMORY : MMERR_WRONG_DATA);
   }

   return result;
}


//==============================================================================================
// Cleanup()
//==============================================================================================

IPTR Cleanup(Class *cl, Object *obj, struct mmopCleanup *msg)
{
   GET_DATA;

   if (msg->Port == 0)
   {
      free_ports(d);

      if (d->DataFormat)
      {
         FmtFree(d->DataFormat);
         d->DataFormat = NULL;
      }

      free_tune(d);
      return TRUE;
   }
   else if (d->Outputs && (msg->Port <= d->Songs))
   {
      ge_port_stop(&d->Outputs[msg->Port - 1].Port);
      return TRUE;
   }

   return FALSE;
}


/****** gme.demuxer/MMM_Seek *************************************************
*
* NAME
*   MMM_Seek -- seeks in audio stream.(V51)
*
* SYNOPSIS
*   success = DoMethod(obj, MMM_Seek, ULONG port, ULONG type, QUAD* pos);
*
* FUNCTION
*   The class does not support seeking.
*
* INPUTS
*   - obj, object to perform the method on.
*   - port.
*   - type, seek type.
*   - position, new, absolute byte position in the stream.
*
* RESULT
*   FALSE.
*
*****************************************************************************
*
*/

IPTR SeekStream(UNUSED Class *cl, Object *obj, struct mmopSeek *msg)
{
   LONG preseek = DoMethod(obj, MMM_PreSeek, msg->Port, msg->Type, (LONG)msg->Position, MMM_SEEKMASK_BYTES);

   if (preseek == MMM_PRESEEK_NOT_DONE)
   {
      preseek = MMM_PRESEEK_FAILED;
   }

   return DoMethod(obj, MMM_PostSeek, msg->Port, msg->Type, (LONG)msg->Position, preseek);
}


//==============================================================================================
// dispatcher
//==============================================================================================

IPTR ClassDispatcher(void)
{
   Class *cl = (Class*)REG_A0;
   Object *obj = (Object*)REG_A2;
   Msg msg = (Msg)REG_A1;

   switch(msg->MethodID)
   {
      case OM_NEW:                return New(cl, obj, (struct opSet*)msg);
      case OM_DISPOSE:            return Dispose(cl, obj, msg);
      case OM_GET:                return Get(cl, obj, (struct opGet*)msg);
      case MMM_Pull:              return Pull(cl, obj, (struct mmopPull*)msg);
      case MMM_Setup:             return Setup(cl, obj, (struct mmopSetup*)msg);
      case MMM_Cleanup:           return Cleanup(cl, obj, (struct mmopCleanup*)msg);
      case MMM_GetPort:           return GetPort(cl, obj, (struct mmopGetPort*)msg);
      case MMM_Seek:              return SeekStream(cl, obj, (struct mmopSeek*)msg);
      default:                    return DoSuperMethodA(cl, obj, msg);
   }
}
