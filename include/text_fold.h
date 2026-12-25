#ifndef MAIZO_TEXT_FOLD_H
#define MAIZO_TEXT_FOLD_H
/* Accent/punctuation folding for library search (UI-11).
 *
 * The on-screen keyboard only offers A-Z, 0-9, space and '-'. A title
 * such as "Ação: Pokémon" must still be findable by typing "ACAO" or
 * "POKEMON KART"-style queries, so both the stored name and the query
 * are folded to lowercase ASCII before the substring test:
 *   - Latin-1 / Latin Extended-A accented letters lose their accent
 *     (UTF-8 and raw Latin-1 bytes are both accepted, because FAT
 *     filenames and meta.xml titles arrive in either encoding);
 *   - combining marks (U+0300..U+036F) and apostrophes are dropped,
 *     so "Mario's" matches "MARIOS";
 *   - every other punctuation mark becomes a space and runs of
 *     spaces collapse, so "MARIO KART" matches "Mario:  Kart".
 * Pure header-only logic so host tests can execute the real code. */
static int maizo_fold_codepoint(unsigned cp){
 if(cp>='A'&&cp<='Z')return (int)(cp-'A'+'a');
 if((cp>='a'&&cp<='z')||(cp>='0'&&cp<='9'))return (int)cp;
 if(cp>=0x300&&cp<=0x36f)return -1; /* combining accent: drop */
 if(cp=='\''||cp==0x2019||cp==0x2bc)return -1; /* apostrophe: drop */
 if(cp>=0xc0&&cp<=0xff){
  unsigned base=cp|0x20u; /* fold to the lowercase row */
  if(base>=0xe0&&base<=0xe5)return 'a';
  if(base==0xe6)return 'a'; /* ae ligature */
  if(base==0xe7)return 'c';
  if(base>=0xe8&&base<=0xeb)return 'e';
  if(base>=0xec&&base<=0xef)return 'i';
  if(base==0xf0)return 'd'; /* eth */
  if(base==0xf1)return 'n';
  if((base>=0xf2&&base<=0xf6)||base==0xf8)return 'o';
  if(base>=0xf9&&base<=0xfc)return 'u';
  if(base==0xfd||base==0xff)return 'y';
  if(base==0xfe)return 't'; /* thorn */
  if(base==0xdf)return 's'; /* sharp s */
  return ' '; /* multiplication/division signs */
 }
 if(cp>=0x100&&cp<=0x17f){
  if(cp<=0x105)return 'a';
  if(cp<=0x10d)return 'c';
  if(cp<=0x111)return 'd';
  if(cp<=0x11b)return 'e';
  if(cp<=0x123)return 'g';
  if(cp<=0x127)return 'h';
  if(cp<=0x131)return 'i';
  if(cp<=0x135)return 'j';
  if(cp<=0x137)return 'k';
  if(cp<=0x142)return 'l';
  if(cp<=0x148)return 'n';
  if(cp<=0x151)return 'o';
  if(cp==0x152||cp==0x153)return 'o'; /* oe ligature */
  if(cp<=0x159)return 'r';
  if(cp<=0x161)return 's';
  if(cp<=0x167)return 't';
  if(cp<=0x173)return 'u';
  if(cp<=0x175)return 'w';
  if(cp<=0x178)return 'y';
  if(cp<=0x17e)return 'z';
  return 's'; /* long s */
 }
 return ' ';
}
/* Decode one codepoint (UTF-8 when valid, else a raw Latin-1 byte)
 * and return its folded form: an ASCII char, ' ', -1 for "drop", or
 * 0 at end of string. Advances *cursor past the consumed bytes. */
static int maizo_fold_next(const char**cursor){
 const unsigned char*s=(const unsigned char*)*cursor;
 if(!*s)return 0;
 unsigned cp=*s;int len=1;
 if(cp>=0xc2&&cp<=0xdf&&(s[1]&0xc0)==0x80){
  cp=((cp&0x1fu)<<6)|(s[1]&0x3fu);len=2;
 }else if(cp>=0xe0&&cp<=0xef&&(s[1]&0xc0)==0x80&&(s[2]&0xc0)==0x80){
  cp=((cp&0x0fu)<<12)|((s[1]&0x3fu)<<6)|(s[2]&0x3fu);len=3;
 }
 *cursor+=len;
 return maizo_fold_codepoint(cp);
}
/* Fold into a bounded buffer, collapsing spaces and trimming the
 * leading space. Returns the folded length. */
static int maizo_fold_text(const char*in,char*out,int cap){
 int n=0,pending_space=0;
 const char*p=in;
 if(!in||!out||cap<1)return 0;
 for(;;){
  int c=maizo_fold_next(&p);
  if(!c)break;
  if(c<0)continue;
  if(c==' '){if(n)pending_space=1;continue;}
  if(pending_space&&n<cap-1)out[n++]=' ';
  pending_space=0;
  if(n<cap-1)out[n++]=(char)c;
 }
 out[n]=0;
 return n;
}
/* Substring search over folded text. Empty/blank query matches all. */
static int maizo_text_match(const char*name,const char*query){
 char folded_name[160],folded_query[64];
 if(!query||!*query)return 1;
 if(!name)return 0;
 if(!maizo_fold_text(query,folded_query,(int)sizeof(folded_query)))
  return 1;
 maizo_fold_text(name,folded_name,(int)sizeof(folded_name));
 for(int i=0;folded_name[i];i++){
  int j=0;
  while(folded_query[j]&&folded_name[i+j]==folded_query[j])j++;
  if(!folded_query[j])return 1;
 }
 return 0;
}
#endif
