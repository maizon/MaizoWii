#!/usr/bin/env python3
"""Frente H: RD-04 CA bundle/cacert do usuario, RD-05 HTTP legado
opt-in rotulado nunca AUTO, RD-12 privacidade/offline, ES-03 registro
de crashes/DSI, MD-03 decisao WiiMC adaptado + gate.

Executa o C de producao (host, ASan/UBSan) e as ferramentas Python de
producao; contratos de substring so no fim, para provar fiacao.
"""
from pathlib import Path
import base64, hashlib, os, shutil, subprocess, sys, tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]

HARNESS = r"""
#include "net_trust.h"
#include "cover_transport.h"
#include "media_gate.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static int fails;
#define CHECK(c) do{ if(!(c)){ printf("FAIL %d %s\n",__LINE__,#c); fails++; } }while(0)
static char *slurp(const char*p,size_t*n){
 FILE*f=fopen(p,"rb"); if(!f)return NULL;
 fseek(f,0,SEEK_END); long s=ftell(f); fseek(f,0,SEEK_SET);
 char*b=malloc((size_t)s+1);
 if(!b||fread(b,1,(size_t)s,f)!=(size_t)s){fclose(f);return NULL;}
 fclose(f); b[s]=0; *n=(size_t)s; return b;
}
int main(int argc,char**argv){
 if(argc<2)return 9;
 if(!strcmp(argv[1],"ca")){ /* ca <path> */
  size_t n; char*b=slurp(argv[2],&n); if(!b)return 9;
  MzCaReport r; int ok=mz_ca_pem_validate(b,n,&r);
  printf("ok=%d valid=%d certs=%u bytes=%u days=%ld err=%d trusted=%d\n",
   ok,r.valid,r.certs,r.bytes,r.bundle_days,r.error,mz_ca_user_trusted(&r));
  free(b); return 0;
 }
 if(!strcmp(argv[1],"ca_mem")){
  /* synthetic bundles built by the python side arrive via stdin file */
  size_t n; char*b=slurp(argv[2],&n); if(!b)return 9;
  MzCaReport r; int ok=mz_ca_pem_validate(b,n,&r);
  printf("ok=%d certs=%u err=%d trusted=%d days=%ld\n",
   ok,r.certs,r.error,mz_ca_user_trusted(&r),r.bundle_days);
  free(b); return 0;
 }
 if(!strcmp(argv[1],"stale")){
  long emb=MZ_CA_EMBEDDED_DAYS;
  CHECK(emb==19990); /* 2024-09-24 */
  CHECK(mz_ca_is_stale(emb,emb)==0);
  CHECK(mz_ca_is_stale(emb,emb+MZ_CA_STALE_DAYS)==0);
  CHECK(mz_ca_is_stale(emb,emb+MZ_CA_STALE_DAYS+1)==1);
  CHECK(mz_ca_is_stale(-1,emb)==1);          /* sem data = nao confiar na idade */
  CHECK(mz_ca_is_stale(emb+4000,emb)==1);    /* data futura absurda */
  CHECK(mz_ca_is_stale(emb,emb-10)==0);      /* relogio um pouco atras nao alarma */
  printf("stale fails=%d\n",fails); return fails?1:0;
 }
 if(!strcmp(argv[1],"transport")){
  const char *g="https://art.gametdb.com/wii/cover/US/RMCE01.png";
  const char *l="https://thumbnails.libretro.com/x/y.png";
  /* RD-05: AUTO (0) e HTTPS (1) NUNCA permitem HTTP, nem apos erro 60 */
  for(unsigned mode=0;mode<=1;mode++){
   CHECK(mz_cover_transport_allows_http(mode,g)==0);
   CHECK(maizo_cover_allow_legacy_retry(mode,60,g)==0);
  }
  CHECK(mz_cover_transport_allows_http(2,g)==1);   /* opt-in explicito */
  CHECK(mz_cover_transport_allows_http(2,l)==0);   /* so GameTDB capa */
  CHECK(mz_cover_transport_allows_http(3,g)==0);   /* modo invalido = AUTO */
  CHECK(mz_cover_transport_allows_http(99,g)==0);
  CHECK(strstr(mz_cover_transport_label(0),"HTTPS")!=NULL);
  CHECK(strstr(mz_cover_transport_label(0),"SEM HTTP")!=NULL);
  CHECK(strstr(mz_cover_transport_label(2),"SEM TLS")!=NULL);
  CHECK(strstr(mz_cover_transport_label(2),"LEGADO")!=NULL);
  CHECK(strstr(mz_cover_transport_label(99),"HTTPS")!=NULL);
  char buf[160];
  mz_cover_result_text(10,3,1,buf,sizeof(buf));
  CHECK(strstr(buf,"3")!=NULL&&strstr(buf,"SEM TLS")!=NULL);
  mz_cover_result_text(10,0,0,buf,sizeof(buf));
  CHECK(strstr(buf,"SEM TLS")==NULL);
  mz_cover_result_text(0,0,5,buf,sizeof(buf));
  CHECK(buf[0]!=0);
  printf("transport fails=%d\n",fails); return fails?1:0;
 }
 if(!strcmp(argv[1],"offline")){
  CHECK(mz_net_may_use_network(0,0)==1);
  CHECK(mz_net_may_use_network(0,1)==1);
  CHECK(mz_net_may_use_network(1,0)==0);  /* offline: nada sai */
  CHECK(mz_net_may_use_network(1,1)==1);  /* arte local nao e rede */
  const char *t=mz_net_privacy_text();
  CHECK(strstr(t,"ID6")!=NULL);
  CHECK(strstr(t,"GAMETDB")!=NULL&&strstr(t,"LIBRETRO")!=NULL);
  CHECK(strstr(t,"GITHUB")!=NULL);
  CHECK(strstr(t,"OFFLINE")!=NULL);
  printf("offline fails=%d\n",fails); return fails?1:0;
 }
 if(!strcmp(argv[1],"media")){
  MzMediaDecision d;
  /* MD-03 gate: padrao estavel (media_player=1) NUNCA cai no adaptado,
   * nem com autoboot ligado (era o buraco: default autoboot=1 usava o
   * adaptado mesmo no modo "original"), nem com TV forcada. */
  d=mz_media_gate(1,1,0,1,1);
  CHECK(d.engine==MZ_MEDIA_OFFICIAL&&d.autoboot==0&&d.experimental==0);
  d=mz_media_gate(1,1,1,1,1);
  CHECK(d.engine==MZ_MEDIA_OFFICIAL&&d.tv_ignored==1);
  d=mz_media_gate(1,0,0,0,1); /* sem oficial: erro claro, sem fallback silencioso */
  CHECK(d.engine==MZ_MEDIA_NONE&&strstr(d.reason,"WiiMC-official")!=NULL);
  d=mz_media_gate(1,1,0,0,0);
  CHECK(d.engine==MZ_MEDIA_NONE);
  /* opt-in experimental explicito (media_player=0): adaptado rotulado */
  d=mz_media_gate(0,1,0,1,1);
  CHECK(d.engine==MZ_MEDIA_ADAPTED&&d.autoboot==1&&d.experimental==1);
  d=mz_media_gate(0,0,0,1,1);
  CHECK(d.engine==MZ_MEDIA_ADAPTED&&d.autoboot==0);
  d=mz_media_gate(0,1,0,1,0); /* adaptado ausente: oficial navegador */
  CHECK(d.engine==MZ_MEDIA_OFFICIAL&&d.autoboot==0);
  d=mz_media_gate(0,1,0,0,0);
  CHECK(d.engine==MZ_MEDIA_NONE);
  printf("media fails=%d\n",fails); return fails?1:0;
 }
 return 9;
}
"""


def fake_cert(seed: int) -> str:
    """DER SEQUENCE minimo plausivel: 0x30 len + payload."""
    payload = bytes((seed + i) & 0xFF for i in range(600))
    der = b"\x30\x82" + len(payload).to_bytes(2, "big") + payload
    b64 = base64.encodebytes(der).decode()
    return f"-----BEGIN CERTIFICATE-----\n{b64}-----END CERTIFICATE-----\n"


class FrenteH(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cc = shutil.which("gcc") or shutil.which("cc")
        if not cc:
            raise unittest.SkipTest("host C compiler unavailable")
        cls.temp = tempfile.TemporaryDirectory()
        tmp = Path(cls.temp.name)
        (tmp / "harness.c").write_text(HARNESS)
        cls.exe = tmp / "harness"
        subprocess.run(
            [cc, "-std=c11", "-Wall", "-Wextra", "-Werror",
             "-fsanitize=address,undefined", "-fno-sanitize-recover=all",
             "-I", str(ROOT / "include"), str(tmp / "harness.c"),
             str(ROOT / "source/net_trust.c"),
             str(ROOT / "source/cover_transport.c"),
             str(ROOT / "source/media_gate.c"),
             "-o", str(cls.exe)],
            check=True, capture_output=True, text=True)

    @classmethod
    def tearDownClass(cls):
        cls.temp.cleanup()

    def run_h(self, *args):
        r = subprocess.run([str(self.exe), *args], capture_output=True, text=True)
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
        return r.stdout

    def ca_of(self, text: str) -> dict:
        p = Path(self.temp.name) / "probe.pem"
        p.write_text(text)
        out = self.run_h("ca_mem", str(p))
        return dict(kv.split("=") for kv in out.split())

    # ---- RD-04 ----
    def test_embedded_bundle_valid_and_pinned(self):
        out = self.run_h("ca", str(ROOT / "data/cacert.pem"))
        d = dict(kv.split("=") for kv in out.split())
        self.assertEqual(d["ok"], "1")
        self.assertEqual(d["err"], "0")
        self.assertGreaterEqual(int(d["certs"]), 100)
        self.assertEqual(d["days"], "19990")  # 2024-09-24
        self.assertEqual(d["trusted"], "1")
        # pin reproduzivel: hash/contagem/data do arquivo == constantes
        hdr = (ROOT / "include/net_trust.h").read_text()
        digest = hashlib.sha256((ROOT / "data/cacert.pem").read_bytes()).hexdigest()
        self.assertIn(digest, hdr)
        self.assertIn(f"MZ_CA_EMBEDDED_CERTS {d['certs']}", hdr)

    def test_user_pem_hostile_or_truncated_rejected(self):
        good = "".join(fake_cert(i) for i in range(60))
        d = self.ca_of(good)
        self.assertEqual((d["ok"], d["certs"], d["trusted"]), ("1", "60", "1"))
        cases = {
            "vazio": "",
            "so_begin": "-----BEGIN CERTIFICATE-----\nAAAA\n",
            "truncado_meio": good[: len(good) // 2 + 100],
            "base64_lixo": "-----BEGIN CERTIFICATE-----\n!!!!####\n-----END CERTIFICATE-----\n",
            "der_errado": "-----BEGIN CERTIFICATE-----\n" +
                          base64.encodebytes(b"\x02\x01\x05" * 200).decode() +
                          "-----END CERTIFICATE-----\n",
            "chave_privada": good + "-----BEGIN PRIVATE KEY-----\nAAAA\n-----END PRIVATE KEY-----\n",
            "html_erro": "<html><body>404</body></html>" * 40,
            "um_cert_so": fake_cert(1),  # valido mas nao substitui bundle Mozilla
        }
        for name, text in cases.items():
            with self.subTest(name=name):
                d = self.ca_of(text)
                self.assertEqual(d["trusted"], "0", d)
                if name != "um_cert_so":
                    self.assertEqual(d["ok"], "0", d)
                else:
                    self.assertEqual(d["ok"], "1", d)

    def test_ca_staleness(self):
        self.assertIn("fails=0", self.run_h("stale"))

    def test_ca_bundle_tool_check_and_pin(self):
        tool = ROOT / "tools/ca_bundle.py"
        r = subprocess.run([sys.executable, str(tool), "--check",
                            str(ROOT / "data/cacert.pem")],
                           capture_output=True, text=True)
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
        self.assertIn("2024-09-24", r.stdout)
        # candidato truncado e recusado pela ferramenta
        bad = Path(self.temp.name) / "bad.pem"
        bad.write_bytes((ROOT / "data/cacert.pem").read_bytes()[:4000])
        r = subprocess.run([sys.executable, str(tool), "--check", str(bad)],
                           capture_output=True, text=True)
        self.assertNotEqual(r.returncode, 0)

    # ---- RD-05 / RD-12 / MD-03 cores ----
    def test_transport_legacy_optin_labelled_never_auto(self):
        self.assertIn("fails=0", self.run_h("transport"))

    def test_offline_privacy_core(self):
        self.assertIn("fails=0", self.run_h("offline"))

    def test_media_gate_md03(self):
        self.assertIn("fails=0", self.run_h("media"))

    # ---- ES-03 ----
    def test_crash_registry_valid_and_complete(self):
        tool = ROOT / "tools/crash_registry.py"
        reg = ROOT / "docs/REGISTRO_CRASHES.md"
        r = subprocess.run([sys.executable, str(tool), str(reg)],
                           capture_output=True, text=True)
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
        text = reg.read_text()
        # o DSI conhecido do WiiMC adaptado esta arquivado com stack e decisao
        for needle in ("80551550", "805A2310", "WiiMC", "MD-03",
                       "aberto-com-decisao", "addr2line"):
            self.assertIn(needle, text)
        # registro sem dono/decisao e recusado
        bad = Path(self.temp.name) / "bad.md"
        bad.write_text("## CRASH-999 x\n- modulo: Y\n- stack: 80000000\n"
                       "- elf: desconhecido\n- addr2line: nao\n"
                       "- estado: aberto\n- dono: -\n- decisao: -\n")
        r = subprocess.run([sys.executable, str(tool), str(bad)],
                           capture_output=True, text=True)
        self.assertNotEqual(r.returncode, 0)

    # ---- fiacao ----
    def test_wiring(self):
        def get(p):
            return (ROOT / p).read_text(encoding="utf-8")
        dl = get("source/cover_download.c")
        self.assertIn("mz_ca_pem_validate", dl)          # RD-04 valida antes de confiar
        self.assertIn("mz_ca_user_trusted", dl)
        self.assertIn("ca_user_rejected", dl)            # invalido nao quebra: fallback embutida
        self.assertIn("mz_cover_transport_allows_http", dl)  # RD-05 gate no start_transfer
        self.assertIn("mz_cover_result_text", dl)        # resultado conta SEM TLS
        self.assertIn("mz_net_may_use_network", dl)      # RD-12 offline
        self.assertIn("maizo_cover_download_set_offline", dl)
        cfg = get("source/config.c")
        self.assertIn("offline_mode", cfg)
        main = get("source/main.c")
        self.assertIn("maizo_cover_download_set_offline(config.offline_mode)", main)
        ui = get("source/ui.c")
        self.assertIn("mz_net_privacy_text()", ui)
        self.assertIn("SEM TLS", ui)
        self.assertIn("MODO OFFLINE", ui)
        launch = get("source/launch.c")
        self.assertIn("mz_media_gate", launch)           # MD-03 gate no lancamento
        self.assertNotIn("if(c->media_autoboot)return modules_present[sys]", launch)
        # default continua estavel + AUTO HTTPS + online (offline e opt-in)
        self.assertIn("c->media_player=1;", cfg)


if __name__ == "__main__":
    unittest.main()
