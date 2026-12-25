/* recognition code for the game music played by gme.demuxer.                 */
/* All formats have a signature at offset 0, see ge_detect.h. A gzip file is  */
/* recognized only if it starts with a VGM file when unpacked (VGZ).          */

#define SYSTEM_PRIVATE

#include <proto/exec.h>
#include <proto/intuition.h>
#include <proto/multimedia.h>
#include <clib/alib_protos.h>
#include <classes/multimedia/multimedia.h>
#include "class_version.h"

#include "debug.h"

#define PROB_SIGNATURE   9000

#define PEEK_GZIP        4096      /* enough for the headers of gzip and of its first block */

ULONG Recognize(struct DtCodeContext *dcc, ULONG recog_type);

const struct TagItem ClassTags[] = {
	{ MMA_RecognizeCode, (IPTR)Recognize },
	{ MMA_MediaType,     MMT_SOUND },
	{ MMA_ClassType,     MMCLASS_DEMUXER },
	{ MMA_DataFormat,    (IPTR)"Game Music" },
	{ MMA_MimeType,      (IPTR)"audio/x-game-music" },
	{ TAG_END,           0 }
};


/* Must be the first function in the code: that is where it's called. So the */
/* headers with functions in them come after it (the makefile checks this).   */

const struct TagItem* ClassAttributes(void)
{
	return ClassTags;
}

#include "ge_detect.h"
#include "ge_inflate.h"


/*
AMTD
1
Name Game Music
Type audio/x-game-music
Match
	PatternHint (#?.(nsf|nsfe|gbs|spc|sp2|vgm|gym|hes|kss|sap|ay)|(nsf|nsfe|gbs|spc|sp2|vgm|gym|hes|kss|sap|ay).#?)
	Match sNESM
	OR
	Match sNSFE
	OR
	Match sGBS
	OR
	Match sSNES-SPC700
	OR
	Match sKSPC
	OR
	Match sVgm
	OR
	Match sGYMX
	OR
	Match sHESM
	OR
	Match sKSCC
	OR
	Match sKSSX
	OR
	Match sSAP
	OR
	Match sZXAYEMUL
	End
End

(VGZ files can't be described by a Match: see is_vgz() below.)
*/


/* Unpacks the start of a gzip file: is it a VGM? */

static ULONG is_vgz(struct DtCodeContext *dcc)
{
	struct ExecBase *SysBase = (struct ExecBase*)dcc->dcc_SysBase;
	UBYTE start[4], *buf;
	ULONG size = 0, found = FALSE;
	LONG got;

	if ((buf = AllocVec(PEEK_GZIP, MEMF_ANY)))
	{
		got = DoMethod(dcc->dcc_Source, MMM_Peek, dcc->dcc_Port, (ULONG)buf, PEEK_GZIP);
		if (got > 0) ge_gunzip(buf, got, start, sizeof(start), &size);
		found = (size == sizeof(start)) && (ge_detect(start, size) == GE_FORMAT_VGM);
		DoMethod(dcc->dcc_Source, MMM_Restore, dcc->dcc_Port);
		FreeVec(buf);
	}

	return found;
}


ULONG Recognize(struct DtCodeContext *dcc, ULONG recog_type)
{
	ULONG header[GE_DETECT_SIZE / 4], probability = 0;
	LONG got, format = 0;
	struct Library *IntuitionBase = dcc->dcc_IntuitionBase;
	struct Library *MultimediaBase = dcc->dcc_MultimediaBase;

	MLOGV(LOG_INFO, "%s (%d)", __func__, __LINE__);

	header[0] = 0;
	got = DoMethod(dcc->dcc_Source, MMM_Peek, dcc->dcc_Port, (ULONG)header, GE_DETECT_SIZE);
	if (got > 0) format = ge_detect((UBYTE*)header, got);

	/* every MMM_Peek is followed by an MMM_Restore, before the next one */

	DoMethod(dcc->dcc_Source, MMM_Restore, dcc->dcc_Port);

	if (format && ((format != GE_FORMAT_VGZ) || is_vgz(dcc))) probability = PROB_SIGNATURE;

	if (probability == 0) MLOGV(LOG_INFO, "not recognized - %s (%d)", __func__, __LINE__);

	return probability;
}
