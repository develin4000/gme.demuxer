/*
->==================================================<-
->= gme.demuxer - (C) 2026 OnyxSoft                =<-
->==================================================<-
->= File     : ge_inflate.h                        =<-
->==================================================<-

Unpacks gzip files (RFC 1951 and 1952), for VGZ. Included by ge_engine.cpp
and by recognize.c, which has no libraries to call; so no C library in here.
*/

#ifndef GE_INFLATE_H
#define GE_INFLATE_H

#define GE_INFLATE_OK    0
#define GE_INFLATE_FULL  1       /* 'cap' bytes are out, there is more */
#define GE_INFLATE_BAD   2       /* damaged, or cut short */

typedef struct ge_bits
{
   const unsigned char *in;
   unsigned long len, pos;
   unsigned long buf;
   int count, bad;
} ge_bits;

typedef struct ge_huff
{
   unsigned short count[16], symbol[288];
} ge_huff;

static unsigned int ge_get_bits(ge_bits *b, int n)
{
   unsigned int v;

   while (b->count < n)
   {
      if (b->pos >= b->len)
      {
         b->bad = 1;
         return 0;
      }
      b->buf |= (unsigned long)b->in[b->pos++] << b->count;
      b->count += 8;
   }

   v = (unsigned int)(b->buf & ((1UL << n) - 1));
   b->buf >>= n;
   b->count -= n;
   return v;
}

/* Codes of a table from the lengths of its symbols. Returns 0 if there are */
/* more codes than fit; unused codes are left for ge_symbol() to find.      */

static int ge_make_huff(ge_huff *h, const unsigned char *length, int n)
{
   unsigned short offset[16];
   int i, left = 1;

   for (i = 0; i < 16; i++) h->count[i] = 0;
   for (i = 0; i < n; i++) h->count[length[i]]++;
   h->count[0] = 0;

   offset[0] = offset[1] = 0;
   for (i = 1; i < 16; i++)
   {
      left = left * 2 - h->count[i];
      if (left < 0) return 0;
      if (i < 15) offset[i + 1] = offset[i] + h->count[i];
   }

   for (i = 0; i < n; i++) if (length[i]) h->symbol[offset[length[i]]++] = (unsigned short)i;
   return 1;
}

static int ge_symbol(ge_bits *b, const ge_huff *h)
{
   int code = 0, first = 0, index = 0, i;

   for (i = 1; i < 16; i++)
   {
      int count = h->count[i];

      code |= (int)ge_get_bits(b, 1);
      if (b->bad) return -1;
      if (code - count < first) return h->symbol[index + (code - first)];
      index += count;
      first = (first + count) << 1;
      code <<= 1;
   }

   b->bad = 1;
   return -1;
}

/* The two tables of a block with its own. Returns 0 if they are damaged. */

static int ge_read_tables(ge_bits *b, ge_huff *lit, ge_huff *dist)
{
   static const unsigned char order[19] = { 16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15 };
   unsigned char length[320];
   int nlit = (int)ge_get_bits(b, 5) + 257, ndist = (int)ge_get_bits(b, 5) + 1, ncode = (int)ge_get_bits(b, 4) + 4;
   int i;

   if (b->bad || (nlit > 286) || (ndist > 30)) return 0;

   for (i = 0; i < 19; i++) length[order[i]] = (i < ncode) ? (unsigned char)ge_get_bits(b, 3) : 0;
   if (b->bad || !ge_make_huff(lit, length, 19)) return 0;

   for (i = 0; i < nlit + ndist; )
   {
      int s = ge_symbol(b, lit), n;
      unsigned char v = 0;

      if (s < 0) return 0;
      if (s < 16)
      {
         length[i++] = (unsigned char)s;
         continue;
      }
      if (s == 16)
      {
         if (!i) return 0;
         v = length[i - 1];
         n = 3 + (int)ge_get_bits(b, 2);
      }
      else if (s == 17) n = 3 + (int)ge_get_bits(b, 3);
      else n = 11 + (int)ge_get_bits(b, 7);

      if (b->bad || (i + n > nlit + ndist)) return 0;
      while (n--) length[i++] = v;
   }

   return ge_make_huff(lit, length, nlit) && ge_make_huff(dist, length + nlit, ndist);
}

/* Skips the gzip header. Returns 0 if it isn't one. */

static int ge_gzip_header(ge_bits *b)
{
   const unsigned char *h = b->in;
   int flags, i;

   if ((b->len < 10) || (h[0] != 0x1F) || (h[1] != 0x8B) || (h[2] != 8) || (h[3] & 0xE0)) return 0;
   flags = h[3];
   b->pos = 10;

   if (flags & 4)                                  /* extra field */
   {
      if (b->len - b->pos < 2) return 0;
      b->pos += 2 + (h[b->pos] | ((unsigned long)h[b->pos + 1] << 8));
   }
   for (i = 8; i <= 16; i <<= 1)                   /* file name, comment */
   {
      if (!(flags & i)) continue;
      while ((b->pos < b->len) && h[b->pos]) b->pos++;
      b->pos++;
   }
   if (flags & 2) b->pos += 2;                     /* header checksum */
   return b->pos < b->len;
}

/* Unpacks at most 'cap' bytes to 'out', or only counts them if 'out' is    */
/* NULL. *size is the number of bytes unpacked, also if the file is damaged.*/

static int ge_gunzip(const unsigned char *in, unsigned long len, unsigned char *out, unsigned long cap,
                     unsigned long *size)
{
   static const unsigned short len_base[29] = { 3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51,
                                                59, 67, 83, 99, 115, 131, 163, 195, 227, 258 };
   static const unsigned char len_bits[29] = { 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4,
                                               5, 5, 5, 5, 0 };
   static const unsigned short dist_base[30] = { 1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385,
                                                 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577 };
   ge_huff lit, dist;
   ge_bits b;
   unsigned long n = 0;
   int last, type, i;

   *size = 0;
   b.in = in; b.len = len; b.pos = 0; b.buf = 0; b.count = 0; b.bad = 0;
   if (!ge_gzip_header(&b)) return GE_INFLATE_BAD;

   do
   {
      last = (int)ge_get_bits(&b, 1);
      type = (int)ge_get_bits(&b, 2);
      if (b.bad || (type == 3)) return GE_INFLATE_BAD;

      if (type == 0)                               /* stored */
      {
         unsigned long stored;

         b.buf = 0; b.count = 0;                   /* less than a byte is left in there */
         if (b.len - b.pos < 4) return GE_INFLATE_BAD;
         stored = in[b.pos] | ((unsigned long)in[b.pos + 1] << 8);
         if ((stored ^ 0xFFFF) != (in[b.pos + 2] | ((unsigned long)in[b.pos + 3] << 8))) return GE_INFLATE_BAD;
         b.pos += 4;

         for (; stored; stored--)
         {
            if (b.pos >= b.len) return GE_INFLATE_BAD;
            if (n >= cap) return GE_INFLATE_FULL;
            if (out) out[n] = in[b.pos];
            b.pos++;
            *size = ++n;
         }
         continue;
      }

      if (type == 1)                               /* the fixed tables */
      {
         unsigned char length[288];

         for (i = 0; i < 288; i++) length[i] = (i < 144) ? 8 : ((i < 256) ? 9 : ((i < 280) ? 7 : 8));
         ge_make_huff(&lit, length, 288);
         for (i = 0; i < 30; i++) length[i] = 5;
         ge_make_huff(&dist, length, 30);
      }
      else if (!ge_read_tables(&b, &lit, &dist)) return GE_INFLATE_BAD;

      for (;;)
      {
         int s = ge_symbol(&b, &lit);
         unsigned long count, back;

         if (s < 0) return GE_INFLATE_BAD;
         if (s == 256) break;
         if (s < 256)
         {
            if (n >= cap) return GE_INFLATE_FULL;
            if (out) out[n] = (unsigned char)s;
            *size = ++n;
            continue;
         }

         if ((s -= 257) >= 29) return GE_INFLATE_BAD;
         count = len_base[s] + ge_get_bits(&b, len_bits[s]);
         if ((s = ge_symbol(&b, &dist)) < 0) return GE_INFLATE_BAD;
         back = dist_base[s] + (unsigned long)ge_get_bits(&b, (s < 4) ? 0 : (s >> 1) - 1);
         if (b.bad || (back > n)) return GE_INFLATE_BAD;

         for (; count; count--)
         {
            if (n >= cap) return GE_INFLATE_FULL;
            if (out) out[n] = out[n - back];
            *size = ++n;
         }
      }
   }
   while (!last);

   return GE_INFLATE_OK;
}

#endif
