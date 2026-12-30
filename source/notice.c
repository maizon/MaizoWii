/* AC-08/AC-11 core. See include/notice.h. */
#include "notice.h"
#include "i18n.h"
#include <stdio.h>
#include <string.h>

static int kind_ok(int kind){return kind>=0&&kind<MZ_NOTICE_COUNT;}

void mz_notice_init(MzNoticeHistory *h){
 if(!h)return;
 memset(h,0,sizeof(*h));
 h->next_seq=1;
}
static MzNotice *entry_at(MzNoticeHistory *h,int oldest_index){
 return &h->entries[(h->head+oldest_index)%MZ_NOTICE_HISTORY_MAX];
}
static const MzNotice *entry_at_c(const MzNoticeHistory *h,int oldest_index){
 return &h->entries[(h->head+oldest_index)%MZ_NOTICE_HISTORY_MAX];
}
/* Normalize into the fixed text slot: newlines become spaces and the
 * copy truncates on a UTF-8 boundary (accented notices stay valid). */
static void copy_text(char *dest,const char *text){
 char clean[MZ_NOTICE_TEXT_MAX*2];
 size_t n=0;
 for(const char *p=text;*p&&n<sizeof(clean)-1;p++)
  clean[n++]=(*p=='\n'||*p=='\r')?' ':*p;
 clean[n]=0;
 mz_text_truncate(clean,dest,MZ_NOTICE_TEXT_MAX,MZ_NOTICE_TEXT_MAX-1);
}
int mz_notice_push(MzNoticeHistory *h,int kind,const char *text,
                   unsigned frame){
 if(!h||!kind_ok(kind)||!text||!*text)return 0;
 char clean[MZ_NOTICE_TEXT_MAX];
 copy_text(clean,text);
 if(h->count>0){
  MzNotice *newest=entry_at(h,h->count-1);
  if(newest->kind==kind&&!strcmp(newest->text,clean)){
   newest->frame=frame;
   newest->seen=0;
   return (int)newest->seq;
  }
 }
 MzNotice *slot;
 if(h->count<MZ_NOTICE_HISTORY_MAX){
  slot=entry_at(h,h->count);
  h->count++;
 }else{
  slot=&h->entries[h->head];       /* overwrite the oldest */
  h->head=(h->head+1)%MZ_NOTICE_HISTORY_MAX;
 }
 slot->kind=kind;
 slot->seq=h->next_seq++;
 slot->frame=frame;
 slot->seen=0;
 snprintf(slot->text,sizeof(slot->text),"%s",clean);
 return (int)slot->seq;
}
const MzNotice *mz_notice_get(const MzNoticeHistory *h,int newest_index){
 if(!h||newest_index<0||newest_index>=h->count)return NULL;
 return entry_at_c(h,h->count-1-newest_index);
}
int mz_notice_unseen(const MzNoticeHistory *h){
 if(!h)return 0;
 int n=0;
 for(int i=0;i<h->count;i++)if(!entry_at_c(h,i)->seen)n++;
 return n;
}
void mz_notice_mark_seen(MzNoticeHistory *h){
 if(!h)return;
 for(int i=0;i<h->count;i++)entry_at(h,i)->seen=1;
}
unsigned mz_notice_read_ms(int kind,const char *text){
 if(kind==MZ_NOTICE_ERROR)return 0;   /* sticky: dismiss to clear */
 unsigned base;
 switch(kind){
 case MZ_NOTICE_SUCCESS:base=3000;break;
 case MZ_NOTICE_BACK:base=2500;break;
 case MZ_NOTICE_DOWNLOAD_DONE:base=6000;break;
 case MZ_NOTICE_WARNING:base=5000;break;
 default:base=3500;break;
 }
 int chars=text?mz_text_chars(text):0;
 if(chars<0)chars=(int)strlen(text);
 unsigned extra=(unsigned)chars*55u;  /* ~18 chars/s reading pace */
 if(extra>8000u)extra=8000u;
 return base+extra;
}
int mz_notice_expired(int kind,const char *text,unsigned elapsed_ms){
 unsigned read=mz_notice_read_ms(kind,text);
 if(!read)return 0;                   /* sticky never expires alone */
 return elapsed_ms>=read;
}
int mz_notice_serialize(const MzNoticeHistory *h,char *out,size_t cap){
 if(!h||!out||cap<2)return 0;
 size_t used=0;
 out[0]=0;
 for(int i=0;i<h->count;i++){
  const MzNotice *e=entry_at_c(h,i);
  char line[MZ_NOTICE_TEXT_MAX*2+8];
  int n=snprintf(line,sizeof(line),"%d\t",e->kind);
  for(const char *p=e->text;*p&&n<(int)sizeof(line)-3;p++){
   if(*p=='\\'||*p=='\t'||*p=='\n'){
    line[n++]='\\';
    line[n++]=*p=='\t'?'t':*p=='\n'?'n':'\\';
   }else line[n++]=*p;
  }
  line[n++]='\n';line[n]=0;
  if(used+(size_t)n>=cap)break;
  memcpy(out+used,line,(size_t)n);used+=(size_t)n;out[used]=0;
 }
 return (int)used;
}
int mz_notice_parse(MzNoticeHistory *h,const char *text,size_t len){
 if(!h||!text)return 0;
 int loaded=0;
 size_t pos=0;
 while(pos<len){
  size_t end=pos;
  while(end<len&&text[end]!='\n')end++;
  size_t line_len=end-pos;
  if(line_len>=3&&line_len<MZ_NOTICE_TEXT_MAX*2){
   char line[MZ_NOTICE_TEXT_MAX*2];
   memcpy(line,text+pos,line_len);line[line_len]=0;
   if(line[line_len-1]=='\r')line[--line_len]=0;
   char *tab=strchr(line,'\t');
   if(tab&&tab>line){
    int kind=line[0]-'0';
    if(tab==line+1&&kind_ok(kind)){
     char clean[MZ_NOTICE_TEXT_MAX];
     size_t n=0;
     for(const char *p=tab+1;*p&&n<sizeof(clean)-1;p++){
      if(*p=='\\'&&p[1]){
       p++;
       clean[n++]=*p=='t'?'\t':*p=='n'?' ':*p;
      }else clean[n++]=*p;
     }
     clean[n]=0;
     if(clean[0]&&mz_notice_push(h,kind,clean,0))loaded++;
    }
   }
  }
  pos=end+1;
 }
 /* Restored history is already-read history: no stale badge. */
 mz_notice_mark_seen(h);
 return loaded;
}

MzFeedback mz_feedback_plan(int kind,int sounds_enabled,int reduce_motion){
 /* sfx values mirror UiSfxEvent (app.h): navigate/confirm/back/
  * error/download. Icon+colour distinguish kinds without sound. */
 static const struct {int sfx;const char *icon;unsigned visual_ms;
                      int sticky;} plans[MZ_NOTICE_COUNT]={
  {0,"i",900,0},      /* info */
  {1,"OK",900,0},     /* success/confirm */
  {2,"<",700,0},      /* back */
  {3,"!",0,1},        /* error: sticky pill + history */
  {4,">>",1800,0},    /* download done */
  {3,"!",1400,0},     /* warning */
 };
 int k=kind_ok(kind)?kind:MZ_NOTICE_INFO;
 MzFeedback plan;
 plan.channels=MZ_FEEDBACK_VISUAL|MZ_FEEDBACK_TEXT|MZ_FEEDBACK_HISTORY;
 if(sounds_enabled)plan.channels|=MZ_FEEDBACK_SOUND;
 plan.sfx=plans[k].sfx;
 plan.icon=plans[k].icon;
 plan.color_role=k;
 plan.visual_ms=plans[k].visual_ms;
 plan.sticky=plans[k].sticky;
 if(reduce_motion)plan.visual_ms+=600; /* static pill, held longer */
 return plan;
}
