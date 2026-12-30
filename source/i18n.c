/* AC-04/AC-05/AC-09 core. See include/i18n.h. */
#include "i18n.h"
#include "text_fold.h"
#include <stdio.h>
#include <string.h>

static int current_lang=MZ_LANG_PT;

int mz_lang_sanitize(unsigned value){
 return value<MZ_LANG_COUNT?(int)value:MZ_LANG_PT;
}
const char *mz_lang_code(int lang){
 static const char *codes[MZ_LANG_COUNT]={"pt-BR","en","es"};
 return codes[mz_lang_sanitize((unsigned)lang)];
}
const char *mz_lang_name(int lang){
 /* Autonyms: readable whatever the current UI language is. */
 static const char *names[MZ_LANG_COUNT]={"Português","English","Español"};
 return names[mz_lang_sanitize((unsigned)lang)];
}
int mz_lang_parse(const char *text){
 if(!text||!*text)return -1;
 char folded[16];
 if(!maizo_fold_text(text,folded,(int)sizeof(folded)))return -1;
 /* maizo_fold_text turns '-'/'_' into spaces: "pt br", "en us". */
 if(!strcmp(folded,"pt")||!strcmp(folded,"pt br"))return MZ_LANG_PT;
 if(!strcmp(folded,"en")||!strcmp(folded,"en us")||
    !strcmp(folded,"en gb"))return MZ_LANG_EN;
 if(!strcmp(folded,"es")||!strcmp(folded,"es es")||
    !strcmp(folded,"es mx"))return MZ_LANG_ES;
 return -1;
}
int mz_lang_cycle(int lang,int dir){
 int cur=mz_lang_sanitize((unsigned)lang);
 return (cur+MZ_LANG_COUNT+(dir<0?-1:1))%MZ_LANG_COUNT;
}
void mz_i18n_set_lang(int lang){
 current_lang=mz_lang_sanitize((unsigned)lang);
}
int mz_i18n_lang(void){return current_lang;}

/* Main interface strings. The budget is the character capacity of
 * the layout slot (settings row, footer pill, title...): every
 * translation fits it, host-tested, so pt/en/es never overflow.
 * Portuguese keeps its accents (AC-04); the embedded font carries
 * the full Latin-1 letter set in GX and VI alike. */
typedef struct { int budget; const char *text[MZ_LANG_COUNT]; } MzStringRow;
static const MzStringRow strings[MZ_STR_COUNT]={
 { 24, {"Configurações gerais", "General settings", "Ajustes generales"} }, /* SETTINGS_GENERAL */
 { 26, {"Configurações do sistema", "System settings", "Ajustes del sistema"} }, /* SETTINGS_SYSTEM */
 { 22, {"Opções deste jogo", "Game options", "Opciones del juego"} }, /* GAME_OPTIONS */
 { 10, {"Voltar", "Back", "Volver"} }, /* BACK */
 { 10, {"Abrir", "Open", "Abrir"} }, /* OPEN */
 { 10, {"Busca", "Search", "Buscar"} }, /* SEARCH */
 { 30, {"Busca - todos os sistemas", "Search - all systems", "Buscar - todos los sistemas"} }, /* SEARCH_ALL */
 { 24, {"Digite um nome...", "Type a name...", "Escribe un nombre..."} }, /* TYPE_NAME */
 { 52, {"Nenhum jogo com esse nome.", "No game with that name.", "Ningún juego con ese nombre."} }, /* NO_RESULTS */
 { 52, {"Apague uma letra para ampliar a busca.", "Delete a letter to widen the search.", "Borra una letra para ampliar la búsqueda."} }, /* ERASE_HINT */
 { 14, {"resultados", "results", "resultados"} }, /* RESULTS */
 { 16, {"Idioma", "Language", "Idioma"} }, /* LANGUAGE */
 { 12, {"Aviso", "Notice", "Aviso"} }, /* NOTICE */
 { 30, {"Aperte A ou B para voltar", "Press A or B to go back", "Pulsa A o B para volver"} }, /* PRESS_AB_BACK */
 { 24, {"Avisos recentes", "Recent notices", "Avisos recientes"} }, /* RECENT_NOTICES */
 { 6, {"Sim", "Yes", "Sí"} }, /* YES */
 { 6, {"Não", "No", "No"} }, /* NO */
 { 12, {"Ligado", "On", "Activado"} }, /* ON */
 { 12, {"Desligado", "Off", "Desactivado"} }, /* OFF */
 { 12, {"Confirmar", "Confirm", "Confirmar"} }, /* CONFIRM */
 { 12, {"Cancelar", "Cancel", "Cancelar"} }, /* CANCEL */
 { 12, {"Iniciar", "Start", "Iniciar"} }, /* START */
 { 12, {"Detalhes", "Details", "Detalles"} }, /* DETAILS */
 { 12, {"Favorito", "Favorite", "Favorito"} }, /* FAVORITE */
 { 12, {"Favoritos", "Favorites", "Favoritos"} }, /* FAVORITES */
 { 16, {"Todos os jogos", "All games", "Todos los juegos"} }, /* ALL_GAMES */
 { 14, {"Biblioteca", "Library", "Biblioteca"} }, /* LIBRARY */
 { 10, {"Menu", "Menu", "Menú"} }, /* MENU */
 { 24, {"Bem-vindo ao Maizo", "Welcome to Maizo", "Bienvenido a Maizo"} }, /* WELCOME */
 { 14, {"Continuar", "Continue", "Continuar"} }, /* CONTINUE */
 { 10, {"Tema", "Theme", "Tema"} }, /* THEME */
 { 10, {"Layout", "Layout", "Diseño"} }, /* LAYOUT */
 { 16, {"Renderizador", "Renderer", "Renderizador"} }, /* RENDERER */
 { 30, {"Som da interface (volume)", "Interface sound (volume)", "Sonido de interfaz (volumen)"} }, /* UI_SOUND */
 { 30, {"Ordenação da biblioteca", "Library sorting", "Orden de la biblioteca"} }, /* SORT_LIBRARY */
 { 30, {"Ocultar sistemas vazios", "Hide empty systems", "Ocultar sistemas vacíos"} }, /* HIDE_EMPTY */
 { 30, {"Capas: fonte preferida", "Covers: preferred source", "Portadas: fuente preferida"} }, /* COVER_SOURCE */
 { 30, {"Capas: tipo de imagem", "Covers: artwork type", "Portadas: tipo de imagen"} }, /* COVER_ART */
 { 32, {"Capas: região prioritária", "Covers: preferred region", "Portadas: región prioritaria"} }, /* COVER_REGION */
 { 34, {"Acessibilidade movimento/texto", "Accessibility motion/text", "Accesibilidad movimiento/texto"} }, /* ACCESSIBILITY */
 { 30, {"Diagnóstico de controles", "Controller diagnostics", "Diagnóstico de controles"} }, /* DIAGNOSTICS */
 { 20, {"Gerenciar capas", "Manage covers", "Gestionar portadas"} }, /* MANAGE_COVERS */
 { 24, {"Calibrar tela Maizo", "Calibrate Maizo screen", "Calibrar pantalla Maizo"} }, /* CALIBRATE */
 { 24, {"Reindexar biblioteca", "Reindex library", "Reindexar biblioteca"} }, /* REINDEX */
 { 28, {"Informações e créditos", "Info and credits", "Información y créditos"} }, /* ABOUT */
 { 22, {"Restaurar padrões", "Restore defaults", "Restablecer ajustes"} }, /* RESET_DEFAULTS */
 { 16, {"Aparência", "Appearance", "Apariencia"} }, /* APPEARANCE */
 { 12, {"Capas", "Covers", "Portadas"} }, /* COVERS */
 { 14, {"Controles", "Controls", "Controles"} }, /* CONTROLS */
 { 16, {"Ferramentas", "Tools", "Herramientas"} }, /* TOOLS */
 { 24, {"Download concluído", "Download complete", "Descarga completa"} }, /* DOWNLOAD_DONE */
 { 22, {"Download de capas", "Cover download", "Descarga de portadas"} }, /* DOWNLOAD_COVERS */
 { 14, {"Selecionar", "Select", "Elegir"} }, /* SELECT */
 { 12, {"Alterar", "Change", "Cambiar"} }, /* CHANGE */
 { 12, {"Aplicar", "Apply", "Aplicar"} }, /* APPLY */
 { 10, {"Entrar", "Enter", "Entrar"} }, /* ENTER */
 { 12, {"Sistemas", "Systems", "Sistemas"} }, /* SYSTEMS */
 { 14, {"Categorias", "Categories", "Categorías"} }, /* CATEGORIES */
 { 10, {"Jogos", "Games", "Juegos"} }, /* GAMES */
 { 12, {"Escrever", "Type", "Escribir"} }, /* WRITE */
 { 10, {"Apagar", "Delete", "Borrar"} }, /* ERASE */
 { 30, {"B / Start fecha o menu", "B / Start closes the menu", "B / Start cierra el menú"} }, /* CLOSE_GUIDE */
 { 26, {"Mostrar todos os jogos", "Show all games", "Mostrar todos los juegos"} }, /* SHOW_ALL */
 { 26, {"Mostrar só favoritos", "Show favorites only", "Mostrar solo favoritos"} }, /* SHOW_FAV_ONLY */
 { 30, {"Opções gerais do frontend", "General frontend options", "Opciones generales"} }, /* GENERAL_OPTIONS */
 { 26, {"Opções deste sistema", "System options", "Opciones de este sistema"} }, /* SYSTEM_OPTIONS */
 { 20, {"Central de capas", "Cover center", "Centro de portadas"} }, /* COVER_CENTER */
 { 24, {"Calibrar tela / CRT", "Calibrate screen / CRT", "Calibrar pantalla / CRT"} }, /* CALIBRATE_CRT */
 { 24, {"Limpar cache órfão", "Clean orphan cache", "Limpiar caché huérfana"} }, /* CLEAN_ORPHAN */
 { 26, {"Renderizador gráfico", "Graphics renderer", "Renderizador gráfico"} }, /* GRAPHICS_RENDERER */
 { 24, {"Padrão de vídeo / TV", "Video / TV standard", "Estándar de vídeo / TV"} }, /* TV_STANDARD */
 { 36, {"Forçar VI 704 - módulos compatíveis", "Force VI 704 - compatible modules", "Forzar VI 704 - módulos compatibles"} }, /* FORCE_VI704 */
 { 34, {"Controle: atraso da repetição", "Controller: repeat delay", "Control: retraso de repetición"} }, /* REPEAT_DELAY */
 { 36, {"Controle: velocidade repetição", "Controller: repeat speed", "Control: velocidad de repetición"} }, /* REPEAT_RATE */
 { 34, {"Controle: zona morta analógico", "Controller: analog dead zone", "Control: zona muerta analógica"} }, /* DEADZONE */
 { 10, {"Normal", "Normal", "Normal"} }, /* NORMAL */
 { 16, {"Calmo", "Calm", "Tranquilo"} }, /* CALM */
 { 26, {"Calmo + texto grande", "Calm + large text", "Tranquilo + texto grande"} }, /* CALM_BIG */
 { 18, {"Nome A-Z", "Name A-Z", "Nombre A-Z"} }, /* NAME_AZ */
 { 22, {"Favoritos primeiro", "Favorites first", "Favoritos primero"} }, /* FAV_FIRST */
 { 16, {"Ano + nome", "Year + name", "Año + nombre"} }, /* YEAR_NAME */
 { 22, {"Recentes primeiro", "Recent first", "Recientes primero"} }, /* RECENT_FIRST */
 { 18, {"Região + nome", "Region + name", "Región + nombre"} }, /* REGION_NAME */
 { 18, {"Herdar global", "Inherit global", "Heredar global"} }, /* INHERIT */
 { 24, {"Preparando seu Wii", "Preparing your Wii", "Preparando tu Wii"} }, /* PREPARING */
 { 48, {"Seu Wii, suas capas, seus jogos e vídeos.", "Your Wii, your covers, games and videos.", "Tu Wii, tus portadas, juegos y vídeos."} }, /* YOUR_WII */
 { 16, {"Abrir a home", "Open home", "Abrir el inicio"} }, /* OPEN_HOME */
};

const char *mz_str_lang(int lang,int id){
 if(id<0||id>=MZ_STR_COUNT)return "";
 return strings[id].text[mz_lang_sanitize((unsigned)lang)];
}
const char *mz_str(int id){return mz_str_lang(current_lang,id);}
int mz_str_budget(int id){
 if(id<0||id>=MZ_STR_COUNT)return 0;
 return strings[id].budget;
}

/* ---- UTF-8 helpers ---- */
/* Decode one codepoint; returns bytes consumed, 0 when invalid.
 * Overlong forms and surrogates are rejected, never guessed. */
static int utf8_decode_strict(const unsigned char *s,unsigned *cp){
 unsigned c=s[0];
 if(c<0x80){*cp=c;return 1;}
 if(c>=0xc2&&c<=0xdf&&(s[1]&0xc0)==0x80){
  *cp=((c&0x1fu)<<6)|(s[1]&0x3fu);return 2;
 }
 if(c>=0xe0&&c<=0xef&&(s[1]&0xc0)==0x80&&(s[2]&0xc0)==0x80){
  unsigned v=((c&0x0fu)<<12)|((s[1]&0x3fu)<<6)|(s[2]&0x3fu);
  if(v<0x800||(v>=0xd800&&v<=0xdfff))return 0;
  *cp=v;return 3;
 }
 if(c>=0xf0&&c<=0xf4&&(s[1]&0xc0)==0x80&&(s[2]&0xc0)==0x80&&
    (s[3]&0xc0)==0x80){
  unsigned v=((c&0x07u)<<18)|((s[1]&0x3fu)<<12)|((s[2]&0x3fu)<<6)|
             (s[3]&0x3fu);
  if(v<0x10000||v>0x10ffff)return 0;
  *cp=v;return 4;
 }
 return 0;
}
int mz_text_chars(const char *s){
 if(!s)return -1;
 int n=0;
 const unsigned char *p=(const unsigned char *)s;
 while(*p){
  unsigned cp;int bytes=utf8_decode_strict(p,&cp);
  if(!bytes)return -1;
  p+=bytes;n++;
 }
 return n;
}
int mz_text_renderable(const char *s){
 if(!s)return 0;
 const unsigned char *p=(const unsigned char *)s;
 while(*p){
  unsigned cp;int bytes=utf8_decode_strict(p,&cp);
  if(!bytes)return 0;
  p+=bytes;
  if(cp>=32&&cp<=126)continue;
  if(cp>=0xa1&&cp<=0xff&&cp!=0xad)continue; /* Latin-1, minus soft hyphen */
  if(cp==0x2013||cp==0x2014||cp==0x2018||cp==0x2019||cp==0x201c||
     cp==0x201d||cp==0x2022||cp==0x2026)continue; /* font extras */
  return 0;
 }
 return 1;
}
int mz_text_truncate(const char *in,char *out,size_t cap,int max_chars){
 if(!in||!out||cap<2||max_chars<1){if(out&&cap)out[0]=0;return 0;}
 int total=mz_text_chars(in);
 if(total>=0&&total<=max_chars){
  size_t len=strlen(in);
  if(len>=cap)len=cap-1;
  memcpy(out,in,len);out[len]=0;
  return mz_text_chars(out);
 }
 /* Keep max_chars-1 codepoints plus a real ellipsis glyph. */
 const unsigned char *p=(const unsigned char *)in;
 size_t used=0;int kept=0;
 while(*p&&kept<max_chars-1){
  unsigned cp;int bytes=utf8_decode_strict(p,&cp);
  if(!bytes)bytes=1;
  if(used+(size_t)bytes+4>cap)break; /* room for ellipsis + NUL */
  memcpy(out+used,p,(size_t)bytes);used+=(size_t)bytes;p+=bytes;kept++;
 }
 if(used+4<=cap){memcpy(out+used,"\xe2\x80\xa6",3);used+=3;}
 out[used]=0;
 return kept+1;
}
int mz_text_wrap(const char **cursor,char *out,size_t cap,int max_chars){
 if(!cursor||!*cursor||!out||cap<2||max_chars<1)return 0;
 const char *p=*cursor;
 while(*p==' '||*p=='\n'||*p=='\r'||*p=='\t')p++;
 if(!*p){*cursor=p;out[0]=0;return 0;}
 /* Find the longest prefix of <= max_chars codepoints ending at a
  * word boundary; a single over-long word is hard-split on a
  * codepoint boundary (never inside a UTF-8 sequence). */
 const unsigned char *s=(const unsigned char *)p;
 int chars=0;size_t bytes=0,cut_bytes=0;int cut_chars=0;
 while(s[bytes]&&chars<max_chars){
  unsigned cp;int n=utf8_decode_strict(s+bytes,&cp);
  if(!n)n=1;
  bytes+=(size_t)n;chars++;
  if(cp==' '||cp=='\n'){cut_bytes=bytes-(size_t)n;cut_chars=chars-1;}
 }
 size_t line_bytes;int line_chars;
 if(!s[bytes]){line_bytes=bytes;line_chars=chars;}
 else if(cut_bytes){line_bytes=cut_bytes;line_chars=cut_chars;}
 else{line_bytes=bytes;line_chars=chars;}
 if(line_bytes>=cap)line_bytes=cap-1;
 memcpy(out,p,line_bytes);out[line_bytes]=0;
 const char *next=p+line_bytes;
 while(*next==' '||*next=='\n'||*next=='\r'||*next=='\t')next++;
 *cursor=next;
 (void)line_chars;
 return 1;
}

int mz_search_match(const char *name,const char *query){
 return maizo_text_match(name,query);
}

/* ---- AC-09 plain-language errors ---- */
/* Two sentences each: what happened, what to do next. No raw codes,
 * no jargon alone; the technical code is appended separately. */
static const char *error_texts[MZ_ERR_COUNT][MZ_LANG_COUNT]={
 {NULL,NULL,NULL}, /* MZ_ERR_NONE */
 {"O USB ou o SD não foi encontrado. Conecte o dispositivo, aguarde alguns segundos e tente de novo.",
  "The USB or SD card was not found. Connect the device, wait a few seconds and try again.",
  "No se encontró el USB o la SD. Conecta el dispositivo, espera unos segundos y vuelve a intentarlo."},
 {"Não foi possível gravar no USB ou no SD. Confira se o dispositivo está conectado e com espaço livre, depois tente de novo.",
  "Could not save to the USB or SD card. Check that the device is connected and has free space, then try again.",
  "No se pudo guardar en el USB o la SD. Comprueba que el dispositivo esté conectado y con espacio libre, y vuelve a intentarlo."},
 {"Este jogo não foi encontrado no dispositivo. Confira o USB ou SD e reindexe a biblioteca.",
  "This game was not found on the device. Check the USB or SD card and reindex the library.",
  "Este juego no se encontró en el dispositivo. Comprueba el USB o la SD y vuelve a indexar la biblioteca."},
 {"O programa que abre este jogo não está instalado. Instale o módulo indicado na pasta apps do SD ou USB e tente de novo.",
  "The program that opens this game is not installed. Install the module shown in the apps folder of the SD or USB and try again.",
  "El programa que abre este juego no está instalado. Instala el módulo indicado en la carpeta apps de la SD o el USB y vuelve a intentarlo."},
 {"O arquivo do programa está danificado ou incompleto. Copie ou reinstale o módulo e tente de novo.",
  "The program file is damaged or incomplete. Copy or reinstall the module and try again.",
  "El archivo del programa está dañado o incompleto. Copia o reinstala el módulo y vuelve a intentarlo."},
 {"Não foi possível falar com o servidor. Confira a internet do Wii e tente de novo em alguns minutos.",
  "Could not reach the server. Check the Wii internet connection and try again in a few minutes.",
  "No se pudo contactar con el servidor. Comprueba la conexión a internet de la Wii y vuelve a intentarlo en unos minutos."},
 {"A conexão segura falhou porque a data e a hora do Wii parecem erradas. Ajuste a data e a hora nas configurações do Wii e tente de novo.",
  "The secure connection failed because the Wii date and time look wrong. Set the date and time in the Wii settings and try again.",
  "La conexión segura falló porque la fecha y la hora de la Wii parecen incorrectas. Ajusta la fecha y la hora en los ajustes de la Wii y vuelve a intentarlo."},
 {"A conexão segura não pôde ser confirmada. Confira a data e a hora do Wii; se estiverem certas, o servidor pode estar com problema.",
  "The secure connection could not be verified. Check the Wii date and time; if they are right, the server may have a problem.",
  "No se pudo verificar la conexión segura. Comprueba la fecha y la hora de la Wii; si están bien, el servidor puede tener un problema."},
 {"O servidor demorou demais para responder. Confira a internet do Wii e tente de novo.",
  "The server took too long to answer. Check the Wii internet connection and try again.",
  "El servidor tardó demasiado en responder. Comprueba la conexión a internet de la Wii y vuelve a intentarlo."},
 {"O arquivo pedido não existe no servidor. Ele pode ter sido removido; tente outra fonte ou tente mais tarde.",
  "The requested file does not exist on the server. It may have been removed; try another source or try later.",
  "El archivo pedido no existe en el servidor. Puede haber sido eliminado; prueba otra fuente o inténtalo más tarde."},
 {"O servidor teve um problema agora. Aguarde alguns minutos e tente de novo.",
  "The server had a problem just now. Wait a few minutes and try again.",
  "El servidor tuvo un problema ahora. Espera unos minutos y vuelve a intentarlo."},
 {"Nenhuma capa foi encontrada para este jogo. O jogo continua funcionando; você pode tentar de novo depois.",
  "No cover was found for this game. The game still works; you can try again later.",
  "No se encontró ninguna portada para este juego. El juego sigue funcionando; puedes intentarlo de nuevo más tarde."},
 {"O modo gráfico rápido não iniciou, então o modo seguro foi ativado. Você pode continuar usando normalmente.",
  "The fast graphics mode did not start, so safe mode was turned on. You can keep using it normally.",
  "El modo gráfico rápido no se inició, así que se activó el modo seguro. Puedes seguir usándolo normalmente."},
 {"Algo não saiu como esperado. Tente de novo; se repetir, confira o USB ou SD e reinicie o Maizo.",
  "Something did not work as expected. Try again; if it repeats, check the USB or SD card and restart Maizo.",
  "Algo no salió como se esperaba. Vuelve a intentarlo; si se repite, comprueba el USB o la SD y reinicia Maizo."},
};

static int folded_has(const char *folded,const char *needle){
 return strstr(folded,needle)!=NULL;
}
int mz_error_classify(const char *raw){
 if(!raw||!*raw)return MZ_ERR_UNKNOWN;
 char f[192];
 maizo_fold_text(raw,f,(int)sizeof(f));
 if(folded_has(f,"curl 60")){
  if(folded_has(f,"hora")||folded_has(f,"data")||folded_has(f,"clock")||
     folded_has(f,"relogio"))
   return MZ_ERR_TLS_CLOCK;
  return MZ_ERR_TLS_CERT;
 }
 if(folded_has(f,"certificado")||folded_has(f,"certificate")||
    folded_has(f,"ssl")||folded_has(f,"tls"))
  return MZ_ERR_TLS_CERT;
 if(folded_has(f,"curl 28")||folded_has(f,"timeout")||
    folded_has(f,"timed out"))
  return MZ_ERR_TIMEOUT;
 if(folded_has(f,"http 404")||folded_has(f,"not found"))
  return MZ_ERR_HTTP_NOT_FOUND;
 if(folded_has(f,"http 5"))return MZ_ERR_HTTP_SERVER;
 if(folded_has(f,"dol")&&(folded_has(f,"invalido")||
    folded_has(f,"grande")||folded_has(f,"invalid")))
  return MZ_ERR_DOL_INVALID;
 if(folded_has(f,"sem capa")||folded_has(f,"nenhuma capa")||
    folded_has(f,"no cover"))
  return MZ_ERR_COVER_NOT_FOUND;
 if(folded_has(f,"gx nao iniciou")||folded_has(f,"vi seguro foi ativado")||
    folded_has(f,"gx falhou"))
  return MZ_ERR_GX_FALLBACK;
 if(folded_has(f,"modulo ausente")||folded_has(f,"nao abre o modulo")||
    folded_has(f,"sem modulo")||folded_has(f,"module missing")||
    folded_has(f,"bootstub"))
  return MZ_ERR_MODULE_MISSING;
 if(folded_has(f,"jogo indisponivel")||folded_has(f,"jogo nao encontrado")||
    folded_has(f,"game missing"))
  return MZ_ERR_GAME_MISSING;
 if(folded_has(f,"gravar")||folded_has(f,"salvar")||folded_has(f,"save")||
    folded_has(f,"nao foi possivel aplicar"))
  return MZ_ERR_SAVE;
 if(folded_has(f,"ausente")||folded_has(f,"nao montado")||
    folded_has(f,"sem storage")||folded_has(f,"storage missing"))
  return MZ_ERR_STORAGE;
 if(folded_has(f,"curl")||folded_has(f,"http")||folded_has(f,"servidor")||
    folded_has(f,"rede")||folded_has(f,"network"))
  return MZ_ERR_NETWORK;
 return MZ_ERR_UNKNOWN;
}
int mz_error_text(int lang,int err,const char *code,char *out,size_t cap){
 if(!out||cap<2)return 0;
 int e=(err>0&&err<MZ_ERR_COUNT)?err:MZ_ERR_UNKNOWN;
 const char *body=error_texts[e][mz_lang_sanitize((unsigned)lang)];
 if(code&&*code){
  static const char *label[MZ_LANG_COUNT]={"código","code","código"};
  int n=snprintf(out,cap,"%s (%s %s)",body,
                 label[mz_lang_sanitize((unsigned)lang)],code);
  return n<0?0:(n>=(int)cap?(int)cap-1:n);
 }
 int n=snprintf(out,cap,"%s",body);
 return n<0?0:(n>=(int)cap?(int)cap-1:n);
}
