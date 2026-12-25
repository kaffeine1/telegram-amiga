/* The pictures that come as PNG: see png.c. */
#ifndef PNG_H
#define PNG_H

int png_is(const unsigned char *file, unsigned long len);
/* Its pixels, three bytes each, to be freed; 0 = not one that is read. */
unsigned char *png_rgb(const unsigned char *file, unsigned long len, int *w,
                       int *h);
/* The same over a grey, 0 to 255, where one sees through; png_rgb's is
   white. */
unsigned char *png_over(const unsigned char *file, unsigned long len,
                        int ground, int *w, int *h);

#endif
