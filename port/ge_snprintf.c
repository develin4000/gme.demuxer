/* ge_snprintf(), see ge_rt.h. Used in the class and in the host tests. */

#include <stdarg.h>
#include "ge_rt.h"

int ge_snprintf(char *dest, size_t size, const char *fmt, ...)
{
   size_t n = 0;
   va_list args;

#define PUT(c) do { if (n + 1 < size) dest[n] = (c); n++; } while (0)

   va_start(args, fmt);

   for (; *fmt; fmt++)
   {
      char digits[12], fill = ' ';
      int width = 0, len = 0;
      unsigned int v;

      if (*fmt != '%')
      {
         PUT(*fmt);
         continue;
      }

      if (*++fmt == '0') fill = '0';
      while ((*fmt >= '0') && (*fmt <= '9')) width = width * 10 + (*fmt++ - '0');

      if (*fmt == 's')
      {
         const char *s = va_arg(args, const char*);

         while (*s) PUT(*s++);
         continue;
      }

      if ((*fmt != 'd') && (*fmt != 'u')) break;   /* not known */

      v = va_arg(args, unsigned int);
      if ((*fmt == 'd') && ((int)v < 0))
      {
         PUT('-');
         width--;
         v = 0 - v;
      }
      do digits[len++] = (char)('0' + v % 10); while (v /= 10);
      for (; width > len; width--) PUT(fill);
      while (len) PUT(digits[--len]);
   }

   va_end(args);
   if (size) dest[(n < size) ? n : size - 1] = 0;
   return (int)n;
}
