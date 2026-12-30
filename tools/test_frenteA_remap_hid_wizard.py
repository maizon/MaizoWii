#!/usr/bin/env python3
"""Frente A: IN-08 remapeamento + IN-14 perfil HID assistido (host).

Compila o nucleo de producao (integrations/maizo_remap.h via
include/input_remap.h, include/hid_wizard.h) com GCC do host e confere
os contratos de integracao (config/settings, UI de captura, launch
record, captura crua HID). Hardware/IOS/modulo real NAO sao provados
aqui; isso exige Wii fisico.
"""
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
HARNESS = r"""
#include <assert.h>
#include <string.h>
#include "input_map.h"
#include "input_remap.h"
#include "hid_wizard.h"

static void feed2(MzWiz*w,const unsigned char*r,int len){
 /* candidato precisa confirmar em 2 relatorios iguais */
 assert(mz_wiz_feed(w,r,len)==0);
 assert(mz_wiz_feed(w,r,len)==1);
}
static void release(MzWiz*w,const unsigned char*base,int len){
 assert(mz_wiz_feed(w,base,len)==0); /* volta ao neutro */
}
int main(void){
 /* indices/bits do remapeamento == MZ_ACT_* de producao */
 assert(MZ_RA_UP==0&&MZ_RA_ACCEPT==4&&MZ_RA_HOME==12);
 assert((1u<<MZ_RA_ACCEPT)==MZ_ACT_ACCEPT);
 assert((1u<<MZ_RA_HOME)==MZ_ACT_HOME);
 assert((int)MZ_REMAP_PAD_A==(int)MZ_PAD_A&&(int)MZ_REMAP_PAD_START==(int)MZ_PAD_START);

 /* identidade nao muda nada, em nenhum dispositivo (mascara abstrata) */
 MzRemap r; mz_remap_identity(&r);
 assert(mz_remap_validate(&r)&&mz_remap_is_identity(&r));
 assert(mz_remap_apply(&r,MZ_ACT_ACCEPT|MZ_ACT_UP)==(MZ_ACT_ACCEPT|MZ_ACT_UP));
 assert(mz_remap_apply_pad(&r,MZ_PAD_A|MZ_PAD_UP)==(MZ_PAD_A|MZ_PAD_UP));

 /* captura: CONFIRMAR passa a vir do botao que hoje faz VOLTAR (swap) */
 assert(mz_remap_assign_capture(&r,MZ_RA_ACCEPT,MZ_RA_BACK)==1);
 assert(mz_remap_validate(&r));
 assert(mz_remap_apply(&r,MZ_ACT_BACK)==MZ_ACT_ACCEPT);
 assert(mz_remap_apply(&r,MZ_ACT_ACCEPT)==MZ_ACT_BACK);
 /* HOME e recuperacao: nunca remapeavel, nem como fonte nem alvo */
 assert(mz_remap_assign_capture(&r,MZ_RA_HOME,MZ_RA_ACCEPT)==0);
 assert(mz_remap_assign_capture(&r,MZ_RA_ACCEPT,MZ_RA_HOME)==0);
 assert(mz_remap_apply(&r,MZ_ACT_HOME)==MZ_ACT_HOME);
 /* modulo adaptado (bits PAD do HID): A/B trocam igual */
 assert(mz_remap_apply_pad(&r,MZ_PAD_B)==MZ_PAD_A);
 assert(mz_remap_apply_pad(&r,MZ_PAD_A)==MZ_PAD_B);

 /* serializacao round-trip + validacao estrita */
 char buf[128]; assert(mz_remap_serialize(&r,buf,sizeof(buf))>0);
 MzRemap r2; assert(mz_remap_parse(buf,&r2)==1);
 assert(!memcmp(&r,&r2,sizeof(r)));
 assert(mz_remap_parse("0,1,2",&r2)==0);                 /* curto */
 assert(mz_remap_parse("0,0,2,3,4,5,6,7,8,9,10,11,12,13,14",&r2)==0); /* dup */
 assert(mz_remap_parse("0,1,2,3,4,5,6,7,8,9,10,11,4,13,14",&r2)==0);  /* HOME */
 assert(mz_remap_parse("0,1,2,3,4,5,6,7,8,9,10,11,12,13,99",&r2)==0);
 assert(mz_remap_parse("0,1,2,3,4,5,6,7,8,9,10,11,12,13,14x",&r2)==0);
 assert(mz_remap_parse("",&r2)==0); assert(mz_remap_parse(NULL,&r2)==0);
 /* parse rejeitado nao destroi o destino */
 mz_remap_identity(&r2);
 assert(mz_remap_parse("lixo",&r2)==0&&mz_remap_is_identity(&r2));

 /* resolucao de escopo: jogo > sistema > global > identidade */
 MzRemap g,s,j,out; int scope=-1;
 mz_remap_identity(&g); mz_remap_identity(&s); mz_remap_identity(&j);
 mz_remap_assign_capture(&g,MZ_RA_SEARCH,MZ_RA_DETAIL);
 mz_remap_assign_capture(&s,MZ_RA_SEARCH,MZ_RA_REFRESH);
 mz_remap_assign_capture(&j,MZ_RA_ACCEPT,MZ_RA_BACK);
 mz_remap_resolve(&g,&s,1,&j,1,&out,&scope);
 assert(scope==MZ_REMAP_SCOPE_GAME&&out.src[MZ_RA_ACCEPT]==MZ_RA_BACK);
 mz_remap_resolve(&g,&s,1,&j,0,&out,&scope);
 assert(scope==MZ_REMAP_SCOPE_SYSTEM&&out.src[MZ_RA_SEARCH]==MZ_RA_REFRESH);
 mz_remap_resolve(&g,&s,0,&j,0,&out,&scope);
 assert(scope==MZ_REMAP_SCOPE_GLOBAL&&out.src[MZ_RA_SEARCH]==MZ_RA_DETAIL);
 MzRemap id; mz_remap_identity(&id);
 mz_remap_resolve(&id,&s,0,&j,0,&out,&scope);
 assert(scope==MZ_REMAP_SCOPE_IDENTITY&&mz_remap_is_identity(&out));

 /* declaracao honesta por sistema (ordem do enum System) */
 assert(mz_remap_support_level(0)==MZ_REMAP_SUPPORT_NONE);   /* Wii/GX */
 assert(mz_remap_support_level(1)==MZ_REMAP_SUPPORT_NONE);   /* GC */
 assert(mz_remap_support_level(3)==MZ_REMAP_SUPPORT_HID_MODULE); /* SNES */
 assert(mz_remap_support_level(7)==MZ_REMAP_SUPPORT_HID_MODULE); /* WiiMC */
 assert(mz_remap_support_level(8)==MZ_REMAP_SUPPORT_NONE);   /* HB */
 assert(strstr(mz_remap_support_text(0),"NAO RESPEITA"));
 assert(strstr(mz_remap_support_text(3),"SO HID"));
 assert(mz_remap_action_label(MZ_RA_ACCEPT)[0]);

 /* maquina de captura "aperte o botao": soltar, apertar, timeout, HOME */
 MzRemapCapture cap; mz_remap_capture_begin(&cap,MZ_RA_ACCEPT);
 assert(mz_remap_capture_step(&cap,MZ_ACT_ACCEPT,MZ_ACT_ACCEPT,600)==-1);
 assert(mz_remap_capture_step(&cap,0,0,600)==-1);           /* soltou */
 assert(mz_remap_capture_step(&cap,MZ_ACT_SEARCH,MZ_ACT_SEARCH,600)==MZ_RA_SEARCH);
 mz_remap_capture_begin(&cap,MZ_RA_ACCEPT);
 assert(mz_remap_capture_step(&cap,0,0,600)==-1);
 assert(mz_remap_capture_step(&cap,MZ_ACT_HOME,MZ_ACT_HOME,600)==-2);
 mz_remap_capture_begin(&cap,MZ_RA_ACCEPT);
 assert(mz_remap_capture_step(&cap,0,0,600)==-1);
 assert(mz_remap_capture_step(&cap,MZ_ACT_UP|MZ_ACT_DOWN,
                              MZ_ACT_UP|MZ_ACT_DOWN,600)==-3); /* ambiguo */
 assert(mz_remap_capture_step(&cap,0,0,600)==-1);
 assert(mz_remap_capture_step(&cap,MZ_ACT_UP,MZ_ACT_UP,600)==MZ_RA_UP);
 mz_remap_capture_begin(&cap,MZ_RA_ACCEPT);
 int res=-1; for(int f=0;f<700&&res==-1;f++)
  res=mz_remap_capture_step(&cap,MZ_ACT_ACCEPT,0,600);
 assert(res==-2); /* timeout mesmo sem soltar */

 /* ---- IN-14: assistente de perfil, botoes individuais + eixos ---- */
 /* relatorio sintetico estilo Microntek: eixos 0,1,3,4; hat byte5
  * neutro 0x0f; botoes bytes5/6. NAO e captura de hardware real. */
 unsigned char base[8]={128,128,0,128,128,0x0f,0,0};
 MzWiz w; mz_wiz_init(&w,0x0810,0x0001);
 assert(mz_wiz_feed(&w,base,8)==-1);        /* sem baseline */
 assert(mz_wiz_set_baseline(&w,base,8)==1);
 assert(w.step==MZ_WIZ_A);
 unsigned char rep[8];
 memcpy(rep,base,8); rep[5]|=0x40; feed2(&w,rep,8); release(&w,base,8); /* A */
 memcpy(rep,base,8); rep[5]|=0x80; feed2(&w,rep,8); release(&w,base,8); /* B */
 /* duplicado (mesmo bit do A) e rejeitado, nao avanca */
 memcpy(rep,base,8); rep[5]|=0x40;
 assert(mz_wiz_feed(&w,rep,8)==0);
 assert(mz_wiz_feed(&w,rep,8)==-1&&w.last_error==MZ_WIZ_ERR_DUPLICATE);
 assert(w.step==MZ_WIZ_X); release(&w,base,8);
 memcpy(rep,base,8); rep[5]|=0x20; feed2(&w,rep,8); release(&w,base,8); /* X */
 /* ambiguo: dois bits novos de uma vez */
 memcpy(rep,base,8); rep[5]|=0x10; rep[6]|=0x01;
 assert(mz_wiz_feed(&w,rep,8)==-1&&w.last_error==MZ_WIZ_ERR_AMBIGUOUS);
 release(&w,base,8);
 memcpy(rep,base,8); rep[5]|=0x10; feed2(&w,rep,8); release(&w,base,8); /* Y */
 memcpy(rep,base,8); rep[6]|=0x01; feed2(&w,rep,8); release(&w,base,8); /* L */
 memcpy(rep,base,8); rep[6]|=0x02; feed2(&w,rep,8); release(&w,base,8); /* R */
 memcpy(rep,base,8); rep[6]|=0x08; feed2(&w,rep,8); release(&w,base,8); /* Z */
 memcpy(rep,base,8); rep[6]|=0x20; feed2(&w,rep,8); release(&w,base,8); /* Start */
 memcpy(rep,base,8); rep[6]|=0x10; feed2(&w,rep,8); release(&w,base,8); /* Power */
 /* D-pad hat: nibble baixo 0f->00 cima, 02 dir, 04 baixo, 06 esq */
 const unsigned char hat[4]={0x00,0x02,0x04,0x06};
 for(int i=0;i<4;i++){memcpy(rep,base,8);rep[5]=(unsigned char)(0x00|hat[i]);
  feed2(&w,rep,8);release(&w,base,8);}
 assert(mz_wiz_dpad_mode(&w)==1);
 /* eixos: direita/baixo aumentam o byte (convencao do loader) */
 memcpy(rep,base,8); rep[0]=230; feed2(&w,rep,8); release(&w,base,8);
 memcpy(rep,base,8); rep[1]=230; feed2(&w,rep,8); release(&w,base,8);
 memcpy(rep,base,8); rep[3]=230; feed2(&w,rep,8); release(&w,base,8);
 memcpy(rep,base,8); rep[4]=230; feed2(&w,rep,8);
 assert(w.step==MZ_WIZ_DONE);
 assert(mz_wiz_can_save(&w)==1);
 char ini[1024]; int n=mz_wiz_serialize(&w,ini,sizeof(ini));
 assert(n>0);
 assert(strstr(ini,"VID=0810\n")&&strstr(ini,"PID=0001\n"));
 assert(strstr(ini,"DPAD=1\n"));
 assert(strstr(ini,"A=5,40\n")&&strstr(ini,"B=5,80\n"));
 assert(strstr(ini,"S=6,20\n")&&strstr(ini,"Power=6,10\n"));
 assert(strstr(ini,"Up=5,00\n")&&strstr(ini,"Right=5,02\n"));
 assert(strstr(ini,"RightUp=5,01\n")&&strstr(ini,"UpLeft=5,07\n"));
 assert(strstr(ini,"StickX=0,10,00\n")&&strstr(ini,"CStickY=4,10,00\n"));
 assert(mz_wiz_validate_ini(ini,0x0810,0x0001)==1);
 assert(mz_wiz_validate_ini(ini,0x0079,0x0006)==0); /* VID/PID errado */
 assert(mz_wiz_validate_ini("VID=0810\nPID=0001\nA=5,40\n",0x0810,0x0001)==0);
 assert(mz_wiz_validate_ini("VID=0810\nPID=0001\nA=99,40\nB=5,80\nX=5,20\nY=5,10\n",
                            0x0810,0x0001)==0);     /* offset fora */

 /* eixo invertido / centro fora: rejeita, nao salva errado */
 MzWiz w2; mz_wiz_init(&w2,0x1234,0x5678);
 assert(mz_wiz_set_baseline(&w2,base,8)==1);
 while(w2.step<MZ_WIZ_STICKX)assert(mz_wiz_skip(&w2)==1);
 release(&w2,base,8);
 memcpy(rep,base,8); rep[0]=20;             /* direita diminui: invertido */
 assert(mz_wiz_feed(&w2,rep,8)==-1&&w2.last_error==MZ_WIZ_ERR_INVERTED);
 release(&w2,base,8);
 assert(mz_wiz_skip(&w2)==1);
 assert(mz_wiz_can_save(&w2)==0);           /* sem A/B nao salva */
 char ini2[512]; assert(mz_wiz_serialize(&w2,ini2,sizeof(ini2))==0);
 /* voltar limpa o passo anterior */
 MzWiz w3; mz_wiz_init(&w3,0x1234,0x5678);
 assert(mz_wiz_set_baseline(&w3,base,8)==1);
 memcpy(rep,base,8); rep[5]|=0x40; feed2(&w3,rep,8); release(&w3,base,8);
 assert(w3.step==MZ_WIZ_B&&mz_wiz_captured_count(&w3)==1);
 assert(mz_wiz_back(&w3)==1);
 assert(w3.step==MZ_WIZ_A&&mz_wiz_captured_count(&w3)==0);
 /* baseline invalida */
 MzWiz w4; mz_wiz_init(&w4,0,0);
 assert(mz_wiz_set_baseline(&w4,base,8)==0);
 mz_wiz_init(&w4,0x1,0x2);
 assert(mz_wiz_set_baseline(&w4,base,3)==0);
 return 0;
}
"""


class FrenteATests(unittest.TestCase):
    def test_core(self):
        cc = shutil.which("cc") or shutil.which("gcc")
        if not cc:
            self.skipTest("host C compiler unavailable")
        with tempfile.TemporaryDirectory() as td:
            src = Path(td) / "harness.c"
            exe = Path(td) / "harness"
            src.write_text(HARNESS)
            subprocess.run(
                [cc, "-std=c99", "-Wall", "-Wextra", "-Werror", "-Wno-unused-function",
                 "-I", str(ROOT / "include"), str(src), "-o", str(exe)],
                check=True, capture_output=True, text=True)
            subprocess.run([str(exe)], check=True,
                           capture_output=True, text=True)

    def read(self, rel):
        return (ROOT / rel).read_text(errors="replace")

    def test_persistence_contract(self):
        cfg = self.read("source/config.c")
        app = self.read("include/app.h")
        # global + por sistema em settings.ini, por jogo no perfil do jogo
        for key in ("remap_global", "remap_sys_", "remap_game"):
            self.assertIn(key, cfg)
        self.assertIn("mz_remap_parse", cfg)      # validacao na leitura
        self.assertIn("mz_remap_serialize", cfg)
        self.assertIn("remap_system", app)
        self.assertIn("hid_profile_save", cfg)    # controllers/VID_PID.ini
        self.assertIn("controllers/%04X_%04X.ini", cfg)

    def test_frontend_integration_contract(self):
        inp = self.read("source/input.c")
        main = self.read("source/main.c")
        ui = self.read("source/ui.c")
        self.assertIn("input_set_remap", inp)
        self.assertIn("mz_remap_apply", inp)
        self.assertIn("raw_pressed", inp)         # captura pre-remapeamento
        self.assertIn("PAGE_REMAP", main)
        self.assertIn("PAGE_HID_WIZARD", main)
        self.assertIn("APERTE O BOTAO", ui)
        self.assertIn("PERFIL HID ASSISTIDO", ui)
        self.assertIn("REMAPEAR BOTOES", ui)
        # declaracao de onde o modulo nao respeita, visivel na UI
        self.assertIn("mz_remap_support_text", ui)

    def test_module_and_raw_capture_contract(self):
        hid = self.read("integrations/maizo_hid.inc")
        launch = self.read("source/launch.c")
        self.assertIn("input_remap=", launch)     # launch record
        self.assertIn("mz_remap_apply_pad", hid)  # modulo adaptado: so HID
        self.assertIn("maizo_remap.h", hid)
        self.assertIn("mh_raw_capture", hid)      # desconhecido: relatorio cru
        self.assertIn("maizo_hid_raw_snapshot", hid)
        # patchers copiam o header novo junto do shim
        self.assertIn("maizo_remap.h", self.read("tools/patch_upstreams.py"))
        self.assertIn("maizo_remap.h", self.read("tools/patch_yawm.py"))


if __name__ == "__main__":
    unittest.main()
