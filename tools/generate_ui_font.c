#include <ft2build.h>
#include FT_FREETYPE_H
#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>

/* MaizoWii UI font: real anti-aliased coverage, not 1-bit mono.
 *
 * Each glyph is a 24x24 cell of 4-bit coverage levels (0..15), two
 * pixels packed per byte, high nibble first: 12 bytes per row.
 * source/ui.c turns a level into an alpha through a small gamma
 * table and draws runs of equal coverage with maizo_video_rect_alpha,
 * which blends identically on the GX renderer and on the VI/YUYV
 * software fallback, so text is smooth on 480p and still legible on
 * an interlaced CRT (light hinting keeps stems on whole pixels).
 *
 * Glyph order (index = position in every array):
 *   0..94    printable ASCII 32..126
 *   95..100  Latin-1 punctuation: inverted !, feminine ordinal,
 *            degree, middle dot, masculine ordinal, inverted ?
 *   101..164 Latin-1 letters U+00C0..U+00FF (accented pt-BR names
 *            render with their real accents instead of being folded
 *            to the base letter)
 *   165..172 en/em dash, curly quotes, bullet, ellipsis
 * ui.c maps a Unicode codepoint to an index with the same ranges.
 */
#define FONT_HEIGHT 24
#define FONT_WIDTH 24
#define FONT_ROW_BYTES (FONT_WIDTH/2)
#define ASCII_GLYPHS 95
#define EXTRA_GLYPHS 78
#define GLYPH_COUNT (ASCII_GLYPHS+EXTRA_GLYPHS)

static const uint16_t extra_codepoints[EXTRA_GLYPHS]={
 0x00a1,0x00aa,0x00b0,0x00b7,0x00ba,0x00bf,
 0x00c0,0x00c1,0x00c2,0x00c3,0x00c4,0x00c5,0x00c6,0x00c7,
 0x00c8,0x00c9,0x00ca,0x00cb,0x00cc,0x00cd,0x00ce,0x00cf,
 0x00d0,0x00d1,0x00d2,0x00d3,0x00d4,0x00d5,0x00d6,0x00d7,
 0x00d8,0x00d9,0x00da,0x00db,0x00dc,0x00dd,0x00de,0x00df,
 0x00e0,0x00e1,0x00e2,0x00e3,0x00e4,0x00e5,0x00e6,0x00e7,
 0x00e8,0x00e9,0x00ea,0x00eb,0x00ec,0x00ed,0x00ee,0x00ef,
 0x00f0,0x00f1,0x00f2,0x00f3,0x00f4,0x00f5,0x00f6,0x00f7,
 0x00f8,0x00f9,0x00fa,0x00fb,0x00fc,0x00fd,0x00fe,0x00ff,
 0x2013,0x2014,0x2018,0x2019,0x201c,0x201d,0x2022,0x2026
};

static uint32_t glyph_codepoint(int index){
 if(index<ASCII_GLYPHS)return (uint32_t)(32+index);
 return extra_codepoints[index-ASCII_GLYPHS];
}

/* Coverage 0..255 -> 4-bit level with a gentle gamma lift so thin
 * stems and diagonals survive composite/CRT softness instead of
 * vanishing, while full coverage stays fully opaque. Integer table
 * keeps the generator free of a libm dependency. */
static unsigned coverage_level(unsigned coverage){
 static const unsigned char table[16]={
  0,24,44,62,79,95,110,124,138,151,164,177,191,206,223,255
 };
 unsigned level=0;
 while(level<15&&coverage>=table[level+1])level++;
 return level;
}

static void emit_face(FILE *out,const char *name,FT_Face face){
 int ascent=(int)((face->size->metrics.ascender+32)>>6);
 fprintf(out,"static const uint8_t %s[MAIZO_FONT_GLYPHS]"
             "[MAIZO_FONT_HEIGHT][MAIZO_FONT_ROW_BYTES]={\n",name);
 for(int index=0;index<GLYPH_COUNT;index++){
  uint32_t code=glyph_codepoint(index);
  uint8_t rows[FONT_HEIGHT][FONT_ROW_BYTES];
  for(int y=0;y<FONT_HEIGHT;y++)
   for(int x=0;x<FONT_ROW_BYTES;x++)rows[y][x]=0;
  if(FT_Load_Char(face,(FT_ULong)code,
                  FT_LOAD_RENDER|FT_LOAD_TARGET_LIGHT)){
   fprintf(stderr,"FreeType could not render U+%04X\n",code);exit(1);
  }
  FT_GlyphSlot glyph=face->glyph;
  FT_Bitmap *bitmap=&glyph->bitmap;
  int top=ascent-glyph->bitmap_top;
  for(unsigned sy=0;sy<bitmap->rows;sy++){
   int y=top+(int)sy;
   if(y<0||y>=FONT_HEIGHT)continue;
   unsigned source_row=bitmap->pitch>=0?sy:bitmap->rows-1-sy;
   int pitch=bitmap->pitch>=0?bitmap->pitch:-bitmap->pitch;
   const unsigned char *line=bitmap->buffer+(ptrdiff_t)source_row*pitch;
   for(unsigned sx=0;sx<bitmap->width;sx++){
    unsigned coverage;
    if(bitmap->pixel_mode==FT_PIXEL_MODE_MONO)
     coverage=(line[sx/8]&(0x80u>>(sx&7u)))?255u:0u;
    else if(bitmap->pixel_mode==FT_PIXEL_MODE_GRAY&&bitmap->num_grays>1)
     coverage=(unsigned)line[sx]*255u/(unsigned)(bitmap->num_grays-1);
    else coverage=line[sx];
    unsigned level=coverage_level(coverage);
    int x=glyph->bitmap_left+(int)sx;
    if(level&&x>=0&&x<FONT_WIDTH){
     if(x&1)rows[y][x/2]|=(uint8_t)level;
     else rows[y][x/2]|=(uint8_t)(level<<4);
    }
   }
  }
  fputs(" {",out);
  for(int y=0;y<FONT_HEIGHT;y++){
   fputs("{",out);
   for(int x=0;x<FONT_ROW_BYTES;x++)
    fprintf(out,"0x%02x%s",rows[y][x],x==FONT_ROW_BYTES-1?"":",");
   fprintf(out,"}%s",y==FONT_HEIGHT-1?"":",");
  }
  fprintf(out,"}%s\n",index==GLYPH_COUNT-1?"":",");
 }
 fputs("};\n",out);
 fprintf(out,"static const uint8_t %s_width[MAIZO_FONT_GLYPHS]={",name);
 for(int index=0;index<GLYPH_COUNT;index++){
  FT_Load_Char(face,(FT_ULong)glyph_codepoint(index),
               FT_LOAD_RENDER|FT_LOAD_TARGET_LIGHT);
  int width=face->glyph->bitmap_left+(int)face->glyph->bitmap.width;
  if(width<0)width=0;
  if(width>FONT_WIDTH)width=FONT_WIDTH;
  fprintf(out,"%d%s",width,index==GLYPH_COUNT-1?"":",");
 }
 fputs("};\n",out);
 fprintf(out,"static const int8_t %s_left[MAIZO_FONT_GLYPHS]={",name);
 for(int index=0;index<GLYPH_COUNT;index++){
  FT_Load_Char(face,(FT_ULong)glyph_codepoint(index),
               FT_LOAD_RENDER|FT_LOAD_TARGET_LIGHT);
  int left=face->glyph->bitmap_left;
  if(left<-127)left=-127;
  if(left>127)left=127;
  fprintf(out,"%d%s",left,index==GLYPH_COUNT-1?"":",");
 }
 fputs("};\n",out);
 fprintf(out,"static const uint8_t %s_advance[MAIZO_FONT_GLYPHS]={",name);
 for(int index=0;index<GLYPH_COUNT;index++){
  FT_Load_Char(face,(FT_ULong)glyph_codepoint(index),
               FT_LOAD_RENDER|FT_LOAD_TARGET_LIGHT);
  int advance=(int)((face->glyph->advance.x+32)>>6);
  if(advance<1)advance=1;
  if(advance>255)advance=255;
  fprintf(out,"%d%s",advance,index==GLYPH_COUNT-1?"":",");
 }
 fputs("};\n",out);
}
int main(int argc,char **argv){
 if(argc!=4){
  fprintf(stderr,"usage: %s regular.ttf bold.ttf output.h\n",argv[0]);return 2;
 }
 FT_Library library;FT_Face regular,bold;
 if(FT_Init_FreeType(&library)||FT_New_Face(library,argv[1],0,&regular)||
    FT_New_Face(library,argv[2],0,&bold)){
  fputs("Could not load FreeType fonts\n",stderr);return 1;
 }
 if(FT_Set_Pixel_Sizes(regular,0,18)||FT_Set_Pixel_Sizes(bold,0,18)){
  fputs("Could not set font size\n",stderr);return 1;
 }
 FILE *out=fopen(argv[3],"w");
 if(!out){perror(argv[3]);return 1;}
 fprintf(out,"/* Generated by tools/generate_ui_font.c from Liberation Sans; see assets/fonts/LiberationFonts-COPYRIGHT.txt.\n"
       " * 4-bit anti-aliased coverage, two pixels per byte (high nibble first).\n"
       " * Glyphs: ASCII 32..126, Latin-1 punctuation, U+00C0..U+00FF, dashes/quotes/bullet/ellipsis. */\n"
       "#ifndef MAIZO_UI_FONT_H\n#define MAIZO_UI_FONT_H\n"
       "#include <stdint.h>\n#define MAIZO_FONT_HEIGHT %d\n"
       "#define MAIZO_FONT_WIDTH %d\n#define MAIZO_FONT_ROW_BYTES %d\n"
       "#define MAIZO_FONT_ASCII_GLYPHS %d\n"
       "#define MAIZO_FONT_GLYPHS %d\n",
       FONT_HEIGHT,FONT_WIDTH,FONT_ROW_BYTES,ASCII_GLYPHS,GLYPH_COUNT);
 fputs("static const uint16_t maizo_font_extra_codepoints"
       "[MAIZO_FONT_GLYPHS-MAIZO_FONT_ASCII_GLYPHS]={",out);
 for(int i=0;i<EXTRA_GLYPHS;i++)
  fprintf(out,"0x%04x%s",extra_codepoints[i],i==EXTRA_GLYPHS-1?"":",");
 fputs("};\n",out);
 emit_face(out,"maizo_font_regular",regular);
 emit_face(out,"maizo_font_bold",bold);
 fputs("#endif\n",out);
 fclose(out);
 FT_Done_Face(bold);FT_Done_Face(regular);FT_Done_FreeType(library);
 return 0;
}
