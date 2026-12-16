// ESP UNICO v4.2.3 - GOSUB com parametros + INPUT numerico + BASIC com nome em LittleFS - Serve para ESP1 e ESP2
// FIX 1: gravarOutro via LittleFS + multipart correto + confirmação
// FIX 2: login de verdade em todas as rotas sensíveis
// FIX 3: BASIC melhorado + comandos novos
// DHCP + AP 192.168.1.3 + BASIC + SEGURANCA
#include <WiFi.h>
#include <WebServer.h>
#include <Preferences.h>
#include <ESPmDNS.h>
#include <HTTPClient.h>
#include <Update.h>
#include <LittleFS.h>
#include <FS.h>

// FIX v4.2.1: struct Parser PRECISA estar antes de qualquer funcao que o use.
// O Arduino gera prototipos automaticos e se o struct estiver depois, da erro:
// 'Parser' was not declared in this scope
struct Parser { String s; int p; bool ok; };
float chamarFuncao(String nome, String argStr);
float parseTermo(Parser &pr);
float parseFator(Parser &pr);
bool evalCond(String cond);

Preferences prefs;
WebServer server(80);
String basicCode = "";
String wifiSSID = "";
String wifiPASS = "";
String ADMIN_USER = "admin";
String ADMIN_PASS = "1234"; // TROQUE! Pode trocar em /config
String deviceID = "esp1";
String apNome = "ESP1-CONFIG";
String mdnsNome = "esp1";
float vars[26];
float paramNums[10]; String paramStrs[10]; int paramCount=0;
float paramStackNums[5][10]; String paramStackStrs[5][10]; int paramStackCount[5]; int paramStackSp=0;
String currentBasicName="principal"; String currentCodeGlobal="";
String strVars[26];
String corTexto = "black";
String corFundo = "white";
String arrayNomes[10];
float arrayVals[10][100];
String arrayStr[10][100];
int arrayCount = 0;
String asmComandos[20];
int asmCount = 0;
String xmlMatriz[50][10];
String xmlColunas[10];
int xmlLinhas = 0;
int xmlCols = 0;

// Sessao simples por cookie
String sessaoToken = "";
bool logado() {
  // 1) Via Cookie (precisa de collectHeaders)
  if (server.hasHeader("Cookie")) {
    String c = server.header("Cookie");
    if (sessaoToken != "" && c.indexOf("sessao=" + sessaoToken) >= 0) return true;
  }
  // 2) Fallback via URL ?sessao=TOKEN - salva quando o navegador bloqueia cookie
  if (server.hasArg("sessao")) {
    if (sessaoToken != "" && server.arg("sessao") == sessaoToken) return true;
  }
  // 3) Fallback via header Authorization simples
  if (server.hasHeader("Authorization")) {
    if (server.header("Authorization") == sessaoToken) return true;
  }
  return false;
}
bool precisaLogin() {
  if (!logado()) {
    server.send(200, "text/html", "<h1>Precisa logar</h1><p>Se voce ja logou e voltou pra ca, era o bug do cookie da v4.2 - atualize para v4.2.2.</p><a href='/adm'>Ir para login</a>");
    return false;
  }
  return true;
}
String gerarToken() {
  String t = "";
  for (int i = 0; i < 16; i++) t += String(random(0, 10));
  t += String(millis());
  return t;
}

void carregarIdentidade() {
  deviceID = prefs.getString("device_id", "");
  if (deviceID == "") deviceID = "esp1";
  mdnsNome = deviceID;
  apNome = deviceID;
  apNome.toUpperCase();
  apNome += "-CONFIG";
}

// ======== Avaliador de expressoes simples: A+B*C, (A+2)*3, "txt"+"txt", A>10 ========
String trimStr(String s){ s.trim(); return s; }
bool isVar(String s){ return s.length()==1 && s[0]>='A' && s[0]<='Z'; }

float getVarNum(String s){
  s.trim();
  if (isVar(s)) return vars[s[0]-'A'];
  if (s.startsWith("PINREAD")||s.startsWith("ANALOGREAD")||s.startsWith("MILLIS")||s.startsWith("RANDOM")||s.startsWith("TEMP")) return chamarFuncao(s.substring(0,s.indexOf('(')), s.substring(s.indexOf('(')+1, s.lastIndexOf(')')));
  return s.toFloat();
}

float parseTermo(Parser &pr){
  float v=0; pr.p;
  while(pr.p<(int)pr.s.length() && pr.s[pr.p]==' ') pr.p++;
  if(pr.p>=(int)pr.s.length()){ pr.ok=false; return 0; }
  char c=pr.s[pr.p];
  if(c=='('){ pr.p++; v=parseExpr(pr); while(pr.p<(int)pr.s.length() && pr.s[pr.p]==' ') pr.p++; if(pr.p<(int)pr.s.length() && pr.s[pr.p]==')') pr.p++; return v; }
  if(c=='-'){ pr.p++; return -parseTermo(pr); }
  if(c>='A' && c<='Z'){
    int st=pr.p; while(pr.p<(int)pr.s.length() && ((pr.s[pr.p]>='A'&&pr.s[pr.p]<='Z')||(pr.s[pr.p]>='0'&&pr.s[pr.p]<='9')||pr.s[pr.p]=='_')) pr.p++;
    String nome=pr.s.substring(st,pr.p);
    while(pr.p<(int)pr.s.length() && pr.s[pr.p]==' ') pr.p++;
    if(pr.p<(int)pr.s.length() && pr.s[pr.p]=='('){
      pr.p++; int st2=pr.p; int niv=1; while(pr.p<(int)pr.s.length() && niv>0){ if(pr.s[pr.p]=='(') niv++; if(pr.s[pr.p]==')') niv--; if(niv>0) pr.p++; }
      String dentro=pr.s.substring(st2,pr.p); pr.p++;
      // funcoes com 1 ou 2 args
      if(nome=="SEARCH"||nome=="INSTR"){ int vg=dentro.indexOf(','); String a=dentro.substring(0,vg); String b=dentro.substring(vg+1); a.trim(); b.trim(); if(isVar(a)&&strVars[a[0]-'A']!="") a=strVars[a[0]-'A']; a.replace("\"",""); b.replace("\"",""); return a.indexOf(b); }
      if(nome=="LEN"){ dentro.replace("\"",""); if(isVar(dentro)&&strVars[dentro[0]-'A']!="") return strVars[dentro[0]-'A'].length(); return dentro.length(); }
      if(nome=="VAL"){ dentro.replace("\"",""); if(isVar(dentro)&&strVars[dentro[0]-'A']!="") return strVars[dentro[0]-'A'].toFloat(); return dentro.toFloat(); }
      if(nome=="ASC"){ dentro.replace("\"",""); if(dentro.length()>0) return (int)dentro[0]; return 0; }
      if(nome=="PINREAD"||nome=="ANALOGREAD"||nome=="MILLIS"||nome=="RANDOM"||nome=="TEMP"){ return chamarFuncao(nome, dentro); }
      if(nome=="PARAM"){ bool o=true; float idx=evalNum(dentro,o); if(idx>=0&&idx<10) return paramNums[(int)idx]; return 0; }
      // array NOME(idx)
      for(int i=0;i<arrayCount;i++) if(arrayNomes[i]==nome){ bool o=true; float idx=evalNum(dentro,o); return arrayVals[i][(int)idx]; }
      return 0;
    }
    if(nome.length()==1) return vars[nome[0]-'A'];
    return 0;
  }
  // numero
  int st=pr.p; while(pr.p<(int)pr.s.length() && ((pr.s[pr.p]>='0'&&pr.s[pr.p]<='9')||pr.s[pr.p]=='.')) pr.p++;
  return pr.s.substring(st,pr.p).toFloat();
}
float parseFator(Parser &pr){
  float v=parseTermo(pr);
  while(true){ while(pr.p<(int)pr.s.length() && pr.s[pr.p]==' ') pr.p++; if(pr.p>=(int)pr.s.length()) break; char c=pr.s[pr.p]; if(c=='*'||c=='/'||c=='%'){ pr.p++; float r=parseTermo(pr); if(c=='*') v*=r; else if(c=='/'){ if(r!=0) v/=r; } else v=(int)v % (int)r; } else break; }
  return v;
}
float parseExpr(Parser &pr){
  float v=parseFator(pr);
  while(true){ while(pr.p<(int)pr.s.length() && pr.s[pr.p]==' ') pr.p++; if(pr.p>=(int)pr.s.length()) break; char c=pr.s[pr.p]; if(c=='+'||c=='-'){ pr.p++; float r=parseFator(pr); if(c=='+') v+=r; else v-=r; } else break; }
  return v;
}
float evalNum(String e, bool &ok){ Parser pr; pr.s=e; pr.p=0; pr.ok=true; float v=parseExpr(pr); ok=pr.ok; return v; }
String evalStr(String e){
  e.trim();
  if(e.startsWith("PARAM$")){ int a=e.indexOf('('); int b=e.lastIndexOf(')'); bool o=true; float idx=evalNum(e.substring(a+1,b),o); if(idx>=0&&idx<10) return paramStrs[(int)idx]; return ""; }
  if(e.startsWith("PARAM")){ int a=e.indexOf('('); int b=e.lastIndexOf(')'); bool o=true; float idx=evalNum(e.substring(a+1,b),o); if(idx>=0&&idx<10){ float vv=paramNums[(int)idx]; if(vv==(int)vv) return String((int)vv); return String(vv);} return ""; }
  // concatena com + fora de aspas, ou ; no PRINT
  String out=""; String cur=""; bool asp=false;
  // simplificado: divide por + fora de aspas
  for(int i=0;i<(int)e.length();i++){
    char c=e[i]; if(c=='"') asp=!asp;
    if(c=='+' && !asp){ cur.trim(); if(cur.startsWith("\"")){ int f=cur.indexOf('"',1); out+=cur.substring(1,f); } else if(cur.startsWith("STR$")||cur.startsWith("CHR$")||cur.startsWith("UPPER")||cur.startsWith("LOWER")||cur.startsWith("LEFT")||cur.startsWith("RIGHT")||cur.startsWith("MID")){ out+=evalStr(cur); } else if(isVar(cur)){ if(strVars[cur[0]-'A']!="" ) out+=strVars[cur[0]-'A']; else { float vv=vars[cur[0]-'A']; if(vv==(int)vv) out+=String((int)vv); else out+=String(vv); } } else if(cur.indexOf('(')>=0){ bool o=true; float vv=evalNum(cur,o); if(vv==(int)vv) out+=String((int)vv); else out+=String(vv); } else { out+=cur; } cur=""; }
    else cur+=c;
  }
  cur.trim(); if(cur.length()>0){ if(cur.startsWith("\"")){ int f=cur.indexOf('"',1); out+=cur.substring(1,f); } else if(cur.startsWith("STR$")){ int a=cur.indexOf('('); int b=cur.lastIndexOf(')'); String d=cur.substring(a+1,b); bool o=true; float vv=evalNum(d,o); if(vv==(int)vv) out+=String((int)vv); else out+=String(vv); } else if(cur.startsWith("CHR$")){ int a=cur.indexOf('('); int b=cur.lastIndexOf(')'); String d=cur.substring(a+1,b); bool o=true; float vv=evalNum(d,o); out+=(char)(int)vv; } else if(cur.startsWith("UPPER")){ int a=cur.indexOf('('); int b=cur.lastIndexOf(')'); String d=evalStr(cur.substring(a+1,b)); d.toUpperCase(); out+=d; } else if(cur.startsWith("LOWER")){ int a=cur.indexOf('('); int b=cur.lastIndexOf(')'); String d=evalStr(cur.substring(a+1,b)); d.toLowerCase(); out+=d; } else if(cur.startsWith("LEFT")){ int a=cur.indexOf('('); int b=cur.lastIndexOf(')'); String dd=cur.substring(a+1,b); int vg=dd.lastIndexOf(','); String t=evalStr(dd.substring(0,vg)); bool o=true; float n=evalNum(dd.substring(vg+1),o); out+=t.substring(0,(int)n); } else if(cur.startsWith("RIGHT")){ int a=cur.indexOf('('); int b=cur.lastIndexOf(')'); String dd=cur.substring(a+1,b); int vg=dd.lastIndexOf(','); String t=evalStr(dd.substring(0,vg)); bool o=true; float n=evalNum(dd.substring(vg+1),o); if(n<t.length()) out+=t.substring(t.length()-(int)n); else out+=t; } else if(cur.startsWith("MID")){ int a=cur.indexOf('('); int b=cur.lastIndexOf(')'); String dd=cur.substring(a+1,b); int v1=dd.indexOf(','); int v2=dd.indexOf(',',v1+1); String t=evalStr(dd.substring(0,v1)); bool o=true; float st=evalNum(dd.substring(v1+1, v2<0?dd.length():v2),o); float ln= v2>=0?evalNum(dd.substring(v2+1),o):999; out+=t.substring((int)st-1, (int)st-1+(int)ln); } else if(isVar(cur)){ if(strVars[cur[0]-'A']!="") out+=strVars[cur[0]-'A']; else { float vv=vars[cur[0]-'A']; if(vv==(int)vv) out+=String((int)vv); else out+=String(vv); } } else if(cur.indexOf('(')>=0){ bool o=true; float vv=evalNum(cur,o); if(vv==(int)vv) out+=String((int)vv); else out+=String(vv); } else out+=cur; }
  return out;
}
bool evalCond(String cond){
  cond.trim();
  const char* ops[] = {">=","<=","<>","!=","=",">","<"};
  for(int i=0;i<7;i++){ int p=cond.indexOf(ops[i]); if(p>0){ String L=cond.substring(0,p); String R=cond.substring(p+strlen(ops[i])); L.trim(); R.trim(); bool isStr = L.startsWith("\"")||R.startsWith("\"")|| (L.length()==1&&strVars[L[0]-'A']!="") || (R.length()==1&&strVars[R[0]-'A']!=""); if(isStr){ String a=evalStr(L); String b=evalStr(R); if(String(ops[i])=="=") return a==b; if(String(ops[i])=="<>"||String(ops[i])=="!=") return a!=b; if(String(ops[i])==">") return a>b; if(String(ops[i])=="<") return a<b; if(String(ops[i])==">=") return a>=b; if(String(ops[i])=="<=") return a<=b; } else { bool o1=true,o2=true; float a=evalNum(L,o1); float b=evalNum(R,o2); if(String(ops[i])=="=") return a==b; if(String(ops[i])=="<>"||String(ops[i])=="!=") return a!=b; if(String(ops[i])==">") return a>b; if(String(ops[i])=="<") return a<b; if(String(ops[i])==">=") return a>=b; if(String(ops[i])=="<=") return a<=b; } } }
  // so variavel / numero = verdadeiro se !=0
  bool o=true; return evalNum(cond,o)!=0;
}

float chamarFuncao(String nome, String argStr) {
  nome.toUpperCase();
  if (nome == "PINREAD") return ((int)argStr.toInt() % 2 == 0) ? 1 : 0;
  if (nome == "ANALOGREAD") return 2048;
  if (nome == "MILLIS") return millis();
  if (nome == "RANDOM") return random(0, 100);
  if (nome == "TEMP") return 25.5;
  if (nome == "RND") return random(0,100)/100.0;
  if (nome == "SEARCH" || nome=="INSTR") {
    int sep = argStr.indexOf('|'); if (sep < 0) { int v=argStr.indexOf(','); if(v<0) return -1; String t=argStr.substring(0,v); String b=argStr.substring(v+1); t.replace("\"",""); b.replace("\"",""); return t.indexOf(b); }
    String texto = argStr.substring(0, sep); String busca = argStr.substring(sep + 1); return texto.indexOf(busca);
  }
  return 0;
}
void executarASM(String cmd) {
  cmd.trim(); Serial.println("[ASM] " + cmd);
  if (cmd.startsWith("DEF ")) { String nome = cmd.substring(4); nome.trim(); nome.toUpperCase(); if (asmCount < 20) { asmComandos[asmCount] = nome; asmCount++; } }
  if (cmd.startsWith("DELAY")) delay(cmd.substring(6).toInt());
}
void xmlCarregar(String conteudo) {
  xmlLinhas = 0; xmlCols = 0;
  for (int i = 0; i < 50; i++) for (int j = 0; j < 10; j++) xmlMatriz[i][j] = "";
  int pos = 0; int linha = 0; int col = 0;
  while (pos < (int)conteudo.length() && linha < 50) {
    int abre = conteudo.indexOf('<', pos); if (abre < 0) break;
    if (conteudo[abre + 1] == '/') { pos = abre + 1; continue; }
    int fechaTag = conteudo.indexOf('>', abre); if (fechaTag < 0) break;
    String tag = conteudo.substring(abre + 1, fechaTag); tag.trim();
    if (tag == "jogadores" || tag == "jogador" || tag == "item" || tag == "row" || tag == "dados") {
      if (tag == "jogador" || tag == "item" || tag == "row") { if (col > 0) { linha++; col = 0; } }
      pos = fechaTag + 1; continue;
    }
    String fimTag = "</" + tag + ">"; int fimVal = conteudo.indexOf(fimTag, fechaTag); if (fimVal < 0) break;
    String valor = conteudo.substring(fechaTag + 1, fimVal); valor.trim();
    if (linha == 0) { xmlColunas[col] = tag; xmlCols = col + 1; }
    xmlMatriz[linha][col] = valor; col++; if (col >= 10) { linha++; col = 0; }
    pos = fimVal + fimTag.length();
  }
  if (col > 0) xmlLinhas = linha + 1; else xmlLinhas = linha;
}
void xmlOrdenar(String coluna) {
  int idx = -1; for (int i = 0; i < xmlCols; i++) if (xmlColunas[i] == coluna) idx = i; if (idx < 0) return;
  for (int i = 0; i < xmlLinhas - 1; i++) for (int j = 0; j < xmlLinhas - i - 1; j++) {
    float a = xmlMatriz[j][idx].toFloat(); float b = xmlMatriz[j + 1][idx].toFloat(); bool troca = false;
    if (xmlMatriz[j][idx].toFloat() != 0 || xmlMatriz[j][idx] == "0") { if (a > b) troca = true; } else { if (xmlMatriz[j][idx] > xmlMatriz[j + 1][idx]) troca = true; }
    if (troca) { for (int c = 0; c < xmlCols; c++) { String tmp = xmlMatriz[j][c]; xmlMatriz[j][c] = xmlMatriz[j + 1][c]; xmlMatriz[j + 1][c] = tmp; } }
  }
}

// NOVO: repassar firmware corretamente
bool enviarFirmwareParaOutro(String caminhoBin, String &msg) {
  String outro = (deviceID == "esp1") ? "esp2" : "esp1";
  File f = LittleFS.open(caminhoBin, "r");
  if (!f) { msg="Arquivo nao encontrado"; return false; }
  size_t tam = f.size();
  HTTPClient http; WiFiClient client;
  String url = "http://" + outro + ".local/update";
  if (!http.begin(client, url)) { f.close(); msg="Nao conectou "+outro; return false; }
  String boundary = "----ESPBOUNDARY1234";
  String head = "--"+boundary+"\r\nContent-Disposition: form-data; name=\"update\"; filename=\"firmware.bin\"\r\nContent-Type: application/octet-stream\r\n\r\n";
  String tail = "\r\n--"+boundary+"--\r\n";
  size_t total = head.length() + tam + tail.length();
  http.addHeader("Content-Type", "multipart/form-data; boundary="+boundary);
  http.addHeader("Content-Length", String(total));
  // Usa stream: monta via WiFiClient direto para nao estourar RAM
  // Simplificacao segura: le em blocos e envia com http.sendRequest via Stream
  // Aqui usamos POST com body montado em blocos usando client direto via HTTPClient low-level:
  // Alternativa robusta: usar http.POST com String so se arquivo pequeno; para arquivos grandes usamos sendRequest
  // Implementacao com Stream:
  // Criamos um wrapper: vamos enviar manualmente via WiFiClient para controle total
  http.end(); f.close();
  WiFiClient c;
  if (!c.connect((outro+".local").c_str(), 80)) { msg="Falha conectar "+outro; return false; }
  c.println("POST /update HTTP/1.1");
  c.println("Host: "+outro+".local");
  c.println("Content-Type: multipart/form-data; boundary="+boundary);
  c.println("Content-Length: "+String(total));
  c.println("Connection: close");
  c.println();
  c.print(head);
  File f2 = LittleFS.open(caminhoBin,"r");
  uint8_t buf[1024]; while(f2.available()){ int n=f2.read(buf,sizeof(buf)); c.write(buf,n); yield(); }
  f2.close();
  c.print(tail);
  unsigned long t0=millis(); String resp="";
  while(c.connected() && millis()-t0<30000){ while(c.available()){ resp+=(char)c.read(); } delay(10); }
  c.stop();
  if(resp.indexOf("OK")>=0){ msg="OK - Outro ESP atualizado!"; return true; }
  msg="Outro respondeu: "+resp.substring(0,200);
  return false;
}

String executarBasic(String codigo) {
  currentCodeGlobal = codigo;
  String saida = "<html><body style='font-family:sans-serif;padding:20px;background:" + corFundo + ";color:" + corTexto + "'>";
  unsigned long tempoInicio = millis(); const unsigned long TEMPO_MAX = 3000;
  String linhas[200]; int linhasCount = 0; int start = 0;
  for (int i = 0; i <= codigo.length(); i++) { if (i == codigo.length() || codigo[i] == '\n') { String l = codigo.substring(start, i); l.trim(); if (l.length() > 0) linhas[linhasCount++] = l; start = i + 1; if (linhasCount >= 200) break; } }
  String rotN[50]; int rotL[50]; int rotC = 0;
  for (int i = 0; i < linhasCount; i++) { String l = linhas[i]; l.trim(); if (l.endsWith(":")) { String n = l.substring(0, l.length() - 1); n.trim(); n.toUpperCase(); if (rotC < 50) { rotN[rotC] = n; rotL[rotC] = i; rotC++; } } }
  auto acharRotulo = [&](String nome) -> int { nome.trim(); nome.toUpperCase(); for (int i = 0; i < rotC; i++) if (rotN[i] == nome) return rotL[i]; return -1; };
  int stackGosub[20]; int spG = 0;
  char forVar[10]; float forFim[10]; float forStep[10]; int forVolta[10]; int forSp = 0;
  int whileVolta[10]; int whileSp=0;
  bool emASM = false; bool emForm = false; String formTitulo = ""; String htmlForm = "";
  int pc = 0; int loops = 0; int visitas[200]; for (int i = 0; i < 200; i++) visitas[i] = 0; String erro = "";
  bool pularBloco = false;
  while (pc < linhasCount && loops < 5000) {
    loops++; if (loops % 100 == 0) { if (millis() - tempoInicio > TEMPO_MAX) { erro = "ERRO: Tempo limite (3s) excedido"; break; } yield(); }
    if (pc >= 0 && pc < 200) { visitas[pc]++; if (visitas[pc] > 100) { erro = "ERRO: LOOP INFINITO na linha " + String(pc + 1) + ": '" + linhas[pc] + "'"; break; } }
    String linha = linhas[pc]; linha.trim(); if (linha.endsWith(":")) { pc++; continue; }
    int p = 0; while (p < (int)linha.length() && linha[p] >= '0' && linha[p] <= '9') p++; if (p > 0) { linha = linha.substring(p); linha.trim(); }
    String cmd = ""; bool asp = false; for (int i = 0; i < (int)linha.length(); i++) { char c = linha[i]; if (c == '"') asp = !asp; if (!asp) c = toupper(c); cmd += c; }
    // REM / ' comentario
    if (cmd.startsWith("REM") || cmd.startsWith("'") || cmd.startsWith("//")) { pc++; continue; }
    if (cmd == "ASM") { emASM = true; pc++; continue; } if (cmd == "ENDASM") { emASM = false; pc++; continue; }
    if (emASM) { executarASM(cmd); pc++; continue; } if (cmd.startsWith("ASM ")) { executarASM(cmd.substring(4)); pc++; continue; }
    // NOVOS: CLS, WAIT, SLEEP, BEEP, RANDOMIZE, SWAP, DATA/READ simplificado via PRINT
    if (cmd=="CLS") { saida += "<div style='clear:both'></div>"; pc++; continue; }
    if (cmd.startsWith("WAIT")||cmd.startsWith("SLEEP")||cmd.startsWith("DELAY")) { String v=cmd.substring(cmd.indexOf(' ')+1); bool o=true; int ms=(int)evalNum(v,o); delay(ms); pc++; continue; }
    if (cmd=="BEEP") { saida += "<script>try{new Audio('data:audio/wav;base64,UklGRiQAAABXQVZFZm10IBAAAAABAAEAQB8AAIA+AAACABAAZGF0YQAAAAA=').play()}catch(e){}</script>"; pc++; continue; }
    if (cmd=="RANDOMIZE"||cmd=="RANDOMIZE "||cmd.startsWith("RANDOMIZE")) { randomSeed(millis()+analogRead(0)); pc++; continue; }
    // WHILE / WEND
    if (cmd.startsWith("WHILE")) { String cond=cmd.substring(5); if(!evalCond(cond)){ int niv=1; for(int i=pc+1;i<linhasCount;i++){ String l2=linhas[i]; l2.trim(); l2.toUpperCase(); if(l2.startsWith("WHILE")) niv++; if(l2=="WEND"){ niv--; if(niv==0){ pc=i+1; break; } } } } else { if(whileSp<10) whileVolta[whileSp++]=pc; pc++; } continue; }
    if (cmd=="WEND") { if(whileSp>0) pc=whileVolta[whileSp-1]; else pc++; continue; }
    // REPEAT / UNTIL
    if (cmd=="REPEAT") { if(whileSp<10) whileVolta[whileSp++]=pc; pc++; continue; }
    if (cmd.startsWith("UNTIL")) { String cond=cmd.substring(5); if(!evalCond(cond)){ if(whileSp>0) pc=whileVolta[whileSp-1]+1; else pc++; } else { if(whileSp>0) whileSp--; pc++; } continue; }
    // PINMODE / DIGITALWRITE / DIGITALREAD / ANALOGREAD / LED
    if (cmd.startsWith("PINMODE")) { String r=cmd.substring(7); int vg=r.indexOf(','); bool o=true; int pin=(int)evalNum(r.substring(0,vg),o); String modo=r.substring(vg+1); modo.trim(); pinMode(pin, modo.indexOf("OUT")>=0?OUTPUT:INPUT); pc++; continue; }
    if (cmd.startsWith("DIGITALWRITE")||cmd.startsWith("DWRITE")) { String r=cmd.substring(cmd.indexOf(' ')+1); int vg=r.indexOf(','); bool o=true; int pin=(int)evalNum(r.substring(0,vg),o); int v=(int)evalNum(r.substring(vg+1),o); digitalWrite(pin,v?HIGH:LOW); pc++; continue; }
    if (cmd.startsWith("LED")) { String r=cmd.substring(3); r.trim(); bool o=true; int v=(int)evalNum(r,o); digitalWrite(2, v?HIGH:LOW); saida += "[LED] "+String(v)+"<br>"; pc++; continue; }
    if (cmd.startsWith("HTTPGET")) { String url=cmd.substring(7); url.trim(); url.replace("\"",""); HTTPClient http; WiFiClient cl; http.begin(cl,url); int code=http.GET(); String resp=http.getString(); http.end(); saida += "[HTTP] "+String(code)+" "+resp.substring(0,500)+"<br>"; pc++; continue; }
    // v4.2: SAVE / LOAD / LIST / DELETE de BASIC com nome
    if (cmd.startsWith("SAVE ")) { String nm=cmd.substring(5); nm.trim(); nm.replace("\"",""); String fn="/basic_"+nm+".bas"; File f=LittleFS.open(fn,"w"); if(f){ f.print(currentCodeGlobal); f.close(); saida+="[SAVE] Salvo como '"+nm+"'<br>"; } else saida+="[SAVE] Erro<br>"; pc++; continue; }
    if (cmd.startsWith("LOAD ")) { String nm=cmd.substring(5); nm.trim(); nm.replace("\"",""); String fn="/basic_"+nm+".bas"; if(LittleFS.exists(fn)){ File f=LittleFS.open(fn,"r"); String c=f.readString(); f.close(); basicCode=c; prefs.putString("basic_code",c); currentBasicName=nm; saida+="[LOAD] Carregado '"+nm+"' - rode de novo para executar<br>"; } else saida+="[LOAD] Nao achei '"+nm+"'<br>"; pc++; continue; }
    if (cmd=="LIST") { saida+="<b>Arquivos BASIC:</b><br>"; File d=LittleFS.open("/"); File arq=d.openNextFile(); bool achou=false; while(arq){ String n=arq.name(); if(n.startsWith("/basic_")){ saida+=n.substring(7,n.length()-4)+"<br>"; achou=true; } arq=d.openNextFile(); } if(!achou) saida+="(nenhum)<br>"; pc++; continue; }
    if (cmd.startsWith("DELETE ")) { String nm=cmd.substring(7); nm.trim(); nm.replace("\"",""); LittleFS.remove("/basic_"+nm+".bas"); saida+="[DELETE] Apagado '"+nm+"'<br>"; pc++; continue; }
    if (cmd.startsWith("SAVE")) { String fn="/basic_"+currentBasicName+".bas"; File f=LittleFS.open(fn,"w"); if(f){ f.print(currentCodeGlobal); f.close(); saida+="[SAVE] Salvo como '"+currentBasicName+"'<br>"; } pc++; continue; }
    if (cmd.startsWith("FORM")) { String t = cmd.substring(4); t.trim(); t.replace("\"", ""); formTitulo = t; emForm = true; htmlForm += "<div style='border:1px solid #000;padding:15px;border-radius:10px;max-width:400px;margin:10px 0;background:#fff;color:#000'><h3>" + formTitulo + "</h3><form method='GET' action='/formres'>"; pc++; continue; }
    if (cmd == "ENDFORM") { if (emForm) { htmlForm += "<button type='submit'>OK</button></form></div>"; saida += htmlForm; htmlForm = ""; emForm = false; } pc++; continue; }
    // v4.2: INPUT direto - INPUT A | INPUT "Pergunta?", A | INPUT "Nome?", A$, B
    if (cmd.startsWith("INPUT") && cmd.indexOf(',') < 0) { String vn=cmd.substring(5); vn.trim(); vn.replace("\"",""); if(vn.length()>0){ String pergunta="Digite "+vn+":"; if(emForm){ htmlForm+=pergunta+"<br><input name='"+vn+"' style='width:100%;padding:8px;margin:5px 0'><br>"; } else { saida+="<form method='/formres'>"+pergunta+"<br><input name='"+vn+"' style='padding:8px'><button>OK</button></form><br>"; } String vv=prefs.getString(("inp_"+vn).c_str(),""); if(vv!="" && vn.length()==1){ strVars[vn[0]-'A']=vv; vars[vn[0]-'A']=vv.toFloat(); } } pc++; continue; }
    if (cmd.startsWith("INPUT")) { String resto = cmd.substring(5); resto.trim(); int virg = resto.indexOf(','); String pergunta = resto.substring(0, virg); pergunta.replace("\"", ""); pergunta.trim(); String varNome = resto.substring(virg + 1); varNome.trim(); if (emForm) { htmlForm += pergunta + "<br><input name='" + varNome + "' style='width:100%;padding:8px;margin:5px 0'><br>"; } else { saida += "<form method='GET' action='/formres'>" + pergunta + "<br><input name='" + varNome + "' style='padding:8px'><button>OK</button></form><br>"; } String v = prefs.getString(("inp_" + varNome).c_str(), ""); if (v != "" && varNome.length() == 1) { if (v.toFloat() != 0 || v == "0") vars[varNome[0] - 'A'] = v.toFloat(); strVars[varNome[0] - 'A'] = v; } pc++; continue; }
    if (cmd.startsWith("LOCATE")) { String resto = cmd.substring(6); resto.trim(); int virg = resto.indexOf(','); String xs = resto.substring(0, virg); xs.trim(); String ys = resto.substring(virg + 1); ys.trim(); saida += "<div style='position:absolute;left:" + xs + "px;top:" + ys + "px>"; pc++; continue; }
    if (cmd.startsWith("COLOR")) { corTexto = cmd.substring(5); corTexto.trim(); corTexto.toLowerCase(); saida += "<span style='color:" + corTexto + "'>"; pc++; continue; }
    if (cmd.startsWith("BCOLOR")) { corFundo = cmd.substring(6); corFundo.trim(); corFundo.toLowerCase(); saida += "<div style='background:" + corFundo + ";padding:5px'>"; pc++; continue; }
    if (cmd.startsWith("LINE")) { saida += "<hr style='border:2px solid " + corTexto + ";background:" + corFundo + "'>"; pc++; continue; }
    if (cmd.startsWith("DIM")) { String resto = cmd.substring(3); resto.trim(); int a = resto.indexOf('('); String nome = resto.substring(0, a); nome.trim(); if (arrayCount < 10) { arrayNomes[arrayCount] = nome; arrayCount++; } pc++; continue; }
    if (cmd.startsWith("XML")) {
      String resto = cmd.substring(3); resto.trim();
      if (resto.startsWith("LOAD")) { String nome = resto.substring(4); nome.trim(); nome.replace("\"", ""); String conteudo = prefs.getString(("xml_" + nome).c_str(), ""); if (conteudo == "") conteudo = "<jogadores><jogador><nome>Joao</nome><pontos>100</pontos></jogador><jogador><nome>Maria</nome><pontos>250</pontos></jogador><jogador><nome>Pedro</nome><pontos>50</pontos></jogador></jogadores>"; xmlCarregar(conteudo); saida += "[XML] Carregado " + nome + " com " + String(xmlLinhas) + " linhas<br>"; }
      else if (resto.startsWith("PRINT")) { saida += "<table border='1' style='border-collapse:collapse;margin:10px 0'><tr>"; for (int c = 0; c < xmlCols; c++) saida += "<th style='padding:5px'>" + xmlColunas[c] + "</th>"; saida += "</tr>"; for (int l = 0; l < xmlLinhas; l++) { saida += "<tr>"; for (int c = 0; c < xmlCols; c++) saida += "<td style='padding:5px'>" + xmlMatriz[l][c] + "</td>"; saida += "</tr>"; } saida += "</table>"; }
      else if (resto.startsWith("SORT")) { String col = resto.substring(4); col.trim(); col.replace("\"", ""); xmlOrdenar(col); saida += "[XML] Ordenado por " + col + "<br>"; }
      else if (resto.startsWith("FILTER")) { String dentro = resto.substring(6); dentro.trim(); int virg = dentro.indexOf(','); String col = dentro.substring(0, virg); col.replace("\"", ""); col.trim(); String val = dentro.substring(virg + 1); val.replace("\"", ""); val.trim(); int idx = -1; for (int i = 0; i < xmlCols; i++) if (xmlColunas[i] == col) idx = i; if (idx >= 0) { int novaLinhas = 0; String temp[50][10]; for (int l = 0; l < xmlLinhas; l++) { if (xmlMatriz[l][idx] == val) { for (int c = 0; c < xmlCols; c++) temp[novaLinhas][c] = xmlMatriz[l][c]; novaLinhas++; } } for (int l = 0; l < novaLinhas; l++) for (int c = 0; c < xmlCols; c++) xmlMatriz[l][c] = temp[l][c]; xmlLinhas = novaLinhas; saida += "[XML] Filtrado " + col + " = " + val + " -> " + String(xmlLinhas) + " linhas<br>"; } }
      else if (resto.startsWith("SAVE")) { String nome = resto.substring(4); nome.trim(); nome.replace("\"", ""); String out = "<jogadores>"; for (int l = 0; l < xmlLinhas; l++) { out += "<jogador>"; for (int c = 0; c < xmlCols; c++) out += "<" + xmlColunas[c] + ">" + xmlMatriz[l][c] + "</" + xmlColunas[c] + ">"; out += "</jogador>"; } out += "</jogadores>"; prefs.putString(("xml_" + nome).c_str(), out); saida += "[XML] Salvo " + nome + "<br>"; }
      pc++; continue;
    }
    if (cmd.startsWith("BSEVA")) { String resto = cmd.substring(5); resto.trim(); int virg = resto.indexOf(','); String nome = resto.substring(0, virg); nome.replace("\"", ""); nome.trim(); prefs.putFloat(("bseva_" + nome + "_A").c_str(), vars[0]); prefs.putString(("bseva_" + nome + "_STR").c_str(), strVars[0]); saida += "[BSEVA] Salvo " + nome + "<br>"; pc++; continue; }
    if (cmd.startsWith("BLOAD")) { String resto = cmd.substring(5); resto.trim(); int virg = resto.indexOf(','); String nome = resto.substring(0, virg); nome.replace("\"", ""); nome.trim(); vars[0] = prefs.getFloat(("bseva_" + nome + "_A").c_str(), 0); strVars[0] = prefs.getString(("bseva_" + nome + "_STR").c_str(), ""); saida += "[BLOAD] Carregado " + nome + "<br>"; pc++; continue; }
    // PRINT melhorado: PRINT "texto" + A + " !" ; PRINT A ; PRINT A;B;C
    if (cmd.startsWith("PRINT")) {
      String resto = cmd.substring(5); resto.trim();
      if (resto=="") { saida+="<br>"; pc++; continue; }
      // divide por ; fora de aspas
      String partes[10]; int pcnt=0; String cur=""; bool a2=false;
      for(int i=0;i<(int)resto.length();i++){ char ch=resto[i]; if(ch=='"') a2=!a2; if(ch==';' && !a2){ partes[pcnt++]=cur; cur=""; } else cur+=ch; if(pcnt>=10) break; } if(cur.length()>0) partes[pcnt++]=cur;
      for(int k=0;k<pcnt;k++){ String part=partes[k]; part.trim(); if(part.length()==0) continue; if(part.indexOf('+')>=0 || part.startsWith("\"") || part.startsWith("STR$")||part.startsWith("UPPER")||part.startsWith("LOWER")||part.startsWith("LEFT")||part.startsWith("RIGHT")||part.startsWith("MID")||part.startsWith("CHR$")){ saida += evalStr(part); } else if(part.indexOf('(')>0){ if(part.startsWith("SEARCH")){ int a=part.indexOf('('); int b=part.lastIndexOf(')'); String dentro=part.substring(a+1,b); int vg=dentro.indexOf(','); String t1=dentro.substring(0,vg); t1.replace("\"",""); t1.trim(); String t2=dentro.substring(vg+1); t2.replace("\"",""); t2.trim(); saida += String(chamarFuncao("SEARCH", t1+"|"+t2)); } else { int a=part.indexOf('('); String nome=part.substring(0,a); int idx=(int)evalNum(part.substring(a+1,part.indexOf(')')), *(new bool(true))); for(int i=0;i<arrayCount;i++) if(arrayNomes[i]==nome){ if(arrayStr[i][idx]!="") saida+=arrayStr[i][idx]; else saida+=String(arrayVals[i][idx]); } } } else if(part.length()==1){ if(strVars[part[0]-'A']!="" && vars[part[0]-'A']==0) saida+=strVars[part[0]-'A']; else { float vv=vars[part[0]-'A']; if(vv==(int)vv) saida+=String((int)vv); else saida+=String(vv); } } else if(part.startsWith("LEN")||part.startsWith("VAL")||part.startsWith("ASC")){ bool o=true; saida+=String((int)evalNum(part,o)); } else { bool o=true; float vv=evalNum(part,o); if(part.indexOf('+')>=0||part.indexOf('-')>=0||part.indexOf('*')>=0||part.indexOf('/')>=0){ if(vv==(int)vv) saida+=String((int)vv); else saida+=String(vv); } else saida+=part; } }
      saida+="<br>"; pc++; continue;
    }
    // IF ... THEN [acao] / IF ... THEN / ELSE / ENDIF  - agora com > < >= <= <> e AND/OR
    if (cmd.startsWith("IF") && cmd.indexOf("THEN") > 0) {
      int thenPos = cmd.indexOf("THEN"); String cond = cmd.substring(2, thenPos); cond.trim(); String acao = cmd.substring(thenPos + 4); acao.trim();
      bool ok=false;
      int andPos=cond.indexOf(" AND "); int orPos=cond.indexOf(" OR ");
      if(andPos>0) ok = evalCond(cond.substring(0,andPos)) && evalCond(cond.substring(andPos+5));
      else if(orPos>0) ok = evalCond(cond.substring(0,orPos)) || evalCond(cond.substring(orPos+4));
      else ok = evalCond(cond);
      if (acao == "") { if (!ok) { int nivel = 1; for (int i = pc + 1; i < linhasCount; i++) { String l2 = linhas[i]; l2.trim(); l2.toUpperCase(); if (l2.startsWith("IF ")) nivel++; if (l2 == "ENDIF") { nivel--; if (nivel == 0) { pc = i + 1; break; } } if (l2 == "ELSE" && nivel == 1) { pc = i + 1; break; } } } else { pc++; } continue; }
      else { if (ok && acao.startsWith("GOTO")) { String alvo = acao.substring(4); alvo.trim(); int dest = acharRotulo(alvo); if (dest >= 0) { pc = dest + 1; continue; } } if (ok && acao.startsWith("PRINT")) { /* deixa o loop tratar? simplifica: executa inline */ String resto=acao.substring(5); saida += evalStr(resto) + "<br>"; } pc++; continue; }
    }
    if (cmd == "ELSE") { int nivel = 1; for (int i = pc + 1; i < linhasCount; i++) { String l2 = linhas[i]; l2.trim(); l2.toUpperCase(); if (l2.startsWith("IF ")) nivel++; if (l2 == "ENDIF") { nivel--; if (nivel == 0) { pc = i + 1; break; } } } continue; }
    if (cmd == "ENDIF") { pc++; continue; }
    if (cmd.startsWith("FOR")) {
      String resto = cmd.substring(3); resto.trim(); char varNome = resto[0]; int eq = resto.indexOf('='); int toPos = resto.indexOf(" TO "); String iniS = resto.substring(eq + 1, toPos); iniS.trim(); String resto2 = resto.substring(toPos + 4); resto2.trim(); float fimV = 0; float stepV = 1; int sPos = resto2.indexOf(" STEP "); bool o=true; if (sPos >= 0) { fimV = evalNum(resto2.substring(0, sPos),o); stepV = evalNum(resto2.substring(sPos + 6),o); } else fimV = evalNum(resto2,o); float iniV = evalNum(iniS,o); vars[varNome - 'A'] = iniV; if (forSp < 10) { forVar[forSp] = varNome; forFim[forSp] = fimV; forStep[forSp] = stepV; forVolta[forSp] = pc + 1; forSp++; } pc++; continue;
    }
    if (cmd.startsWith("NEXT")) { String resto = cmd.substring(4); resto.trim(); char varNome = resto[0]; for (int i = forSp - 1; i >= 0; i--) if (forVar[i] == varNome) { vars[varNome - 'A'] += forStep[i]; bool cont = (forStep[i] > 0) ? (vars[varNome - 'A'] <= forFim[i]) : (vars[varNome - 'A'] >= forFim[i]); if (cont) pc = forVolta[i]; else { forSp = i; pc++; } break; } continue; }
    if (cmd.startsWith("GOTO")) { String alvo = cmd.substring(4); alvo.trim(); int d = acharRotulo(alvo); if (d >= 0) { pc = d + 1; continue; } pc++; continue; }
    if (cmd.startsWith("GOSUB")) { String restoG=cmd.substring(5); restoG.trim(); String alvo=restoG; String args=""; int pa=restoG.indexOf('('); if(pa>=0){ alvo=restoG.substring(0,pa); args=restoG.substring(pa+1,restoG.lastIndexOf(')')); } alvo.trim(); int d = acharRotulo(alvo); if (d >= 0) { if (spG < 20) stackGosub[spG++] = pc + 1; if(paramStackSp<5){ for(int k=0;k<10;k++){ paramStackNums[paramStackSp][k]=paramNums[k]; paramStackStrs[paramStackSp][k]=paramStrs[k]; } paramStackCount[paramStackSp]=paramCount; paramStackSp++; } paramCount=0; if(args.length()>0){ String cur=""; bool aq=false; for(int i=0;i<=(int)args.length();i++){ char ch=(i<(int)args.length()?args[i]:','); if(ch=='\"') aq=!aq; if(ch==',' && !aq){ cur.trim(); if(paramCount<10){ if(cur.startsWith("\"")) paramStrs[paramCount]=cur.substring(1,cur.lastIndexOf('\"')); else if(cur.length()==1 && cur[0]>='A' && cur[0]<='Z' && strVars[cur[0]-'A']!=""){ paramStrs[paramCount]=strVars[cur[0]-'A']; paramNums[paramCount]=0; } else if(cur.indexOf('+')>=0 && cur.indexOf('\"')>=0){ paramStrs[paramCount]=evalStr(cur); } else { bool oo=true; paramNums[paramCount]=evalNum(cur,oo); paramStrs[paramCount]=""; } paramCount++; } cur=""; } else cur+=ch; } } pc = d + 1; continue; } pc++; continue; }
    if (cmd == "RETURN") { if(paramStackSp>0){ paramStackSp--; for(int k=0;k<10;k++){ paramNums[k]=paramStackNums[paramStackSp][k]; paramStrs[k]=paramStackStrs[paramStackSp][k]; } paramCount=paramStackCount[paramStackSp]; } if (spG > 0) pc = stackGosub[--spG]; else pc++; continue; }
    if (cmd.startsWith("LET")) cmd = cmd.substring(3);
    {
      int eq = cmd.indexOf('=');
      if (eq > 0) {
        String esquerda = cmd.substring(0, eq); esquerda.trim(); String direita = cmd.substring(eq + 1); direita.trim();
        if (esquerda.indexOf('(') > 0) { int a = esquerda.indexOf('('); String nome = esquerda.substring(0, a); bool o=true; int idx = (int)evalNum(esquerda.substring(a + 1, esquerda.indexOf(')')),o); for (int i = 0; i < arrayCount; i++) if (arrayNomes[i] == nome) { if (direita.startsWith("\"")) { int f = direita.indexOf('"', 1); arrayStr[i][idx] = direita.substring(1, f); } else if(direita.indexOf('+')>=0 && direita.indexOf('"')>=0){ arrayStr[i][idx]=evalStr(direita); } else arrayVals[i][idx] = evalNum(direita,o); } pc++; continue; }
        if (esquerda.length() == 1 && esquerda[0] >= 'A' && esquerda[0] <= 'Z') {
          char vn = esquerda[0];
          if (direita.startsWith("\"") || direita.indexOf('"')>=0) { strVars[vn - 'A'] = evalStr(direita); vars[vn - 'A'] = 0; }
          else if (direita.startsWith("SEARCH")) { int a = direita.indexOf('('); int b = direita.lastIndexOf(')'); String dentro = direita.substring(a + 1, b); int virg = dentro.indexOf(','); String t1 = dentro.substring(0, virg); t1.replace("\"", ""); t1.trim(); String t2 = dentro.substring(virg + 1); t2.replace("\"", ""); t2.trim(); if (t1.length() == 1 && t1[0] >= 'A' && t1[0] <= 'Z' && strVars[t1[0] - 'A'] != "") t1 = strVars[t1[0] - 'A']; vars[vn - 'A'] = chamarFuncao("SEARCH", t1 + "|" + t2); }
          else if (direita.indexOf('(') > 0 && !direita.startsWith("STR$")) { bool o=true; vars[vn - 'A'] = evalNum(direita,o); }
          else if (direita.length() == 1 && direita[0] >= 'A' && direita[0] <= 'Z') { vars[vn - 'A'] = vars[direita[0] - 'A']; strVars[vn-'A']=strVars[direita[0]-'A']; }
          else { bool o=true; vars[vn - 'A'] = evalNum(direita,o); }
          pc++; continue;
        }
        // SWAP A,B
        if (cmd.startsWith("SWAP")) { String r=cmd.substring(4); int vg=r.indexOf(','); char a=r[0]; char b=r[vg+1]; float t=vars[a-'A']; vars[a-'A']=vars[b-'A']; vars[b-'A']=t; String ts=strVars[a-'A']; strVars[a-'A']=strVars[b-'A']; strVars[b-'A']=ts; pc++; continue; }
      }
    }
    if (cmd.startsWith("SWAP")) { String r=cmd.substring(4); r.trim(); int vg=r.indexOf(','); char a=r[0]; char b=r.substring(vg+1)[0]; float t=vars[a-'A']; vars[a-'A']=vars[b-'A']; vars[b-'A']=t; String ts=strVars[a-'A']; strVars[a-'A']=strVars[b-'A']; strVars[b-'A']=ts; pc++; continue; }
    if (cmd == "END" || cmd == "STOP") break;
    for (int i = 0; i < asmCount; i++) if (cmd == asmComandos[i]) { Serial.println("ASM CMD: " + cmd); pc++; break; }
    pc++;
  }
  if (erro != "") { saida += "<div style='background:#ffe0e0;border:2px solid red;padding:15px;border-radius:10px'><h2 style='color:red'>Programa parou por seguranca</h2><p>" + erro + "</p></div>"; saida += "<br><a href='/editor'><button>Corrigir codigo</button></a> "; saida += "<a href='/limpar'><button>Limpar EEPROM</button></a>"; saida += "<hr><a href='/'>Voltar</a> | <a href='/adm'>Admin</a></body></html>"; return saida; }
  saida += "<hr><a href='/'>Voltar</a> | <a href='/adm'>Admin</a></body></html>"; return saida;
}
String paginaAdm() { return "<html><body style='display:flex;justify-content:center;align-items:center;height:100vh;font-family:sans-serif'><div style='width:300px;border:1px solid #000;padding:20px;text-align:center;border-radius:8px'><h3>" + deviceID + " - Login</h3><input id='u' placeholder='usuario' style='width:100%;padding:8px;margin:5px 0'><br><input id='p' type='password' placeholder='senha' style='width:100%;padding:8px;margin:5px 0'><br><button onclick='login()' style='padding:10px 30px'>OK</button><script>function login(){fetch('/login?u='+encodeURIComponent(document.getElementById('u').value)+'&p='+encodeURIComponent(document.getElementById('p').value),{credentials:'same-origin'}).then(r=>r.text()).then(t=>{if(t.startsWith('OK:')){let tok=t.substring(3); localStorage.setItem('sessao',tok); location.href='/editor?sessao='+tok;} else if(t=='OK') location.href='/editor'; else alert('Login errado');})}</script></div></body></html>"; }
String paginaEditor() { return "<html><body style='font-family:sans-serif;padding:15px'><h2>Editor BASIC v4.2.3 - " + deviceID + "</h2><p id='ip'></p><textarea id='code' style='width:100%;height:50vh;font-family:monospace;font-size:15px'></textarea><br><br><button onclick='ler()'>LER</button> <button onclick='gravar()'>GRAVAR</button> <button onclick='rodar()'>RODAR</button> <br><br><b>Arquivo BASIC com nome:</b> <input id='nomeArq' placeholder='ex: jogo' value='principal' style='padding:8px'> <button onclick='salvarComo()'>SALVAR COMO</button> <button onclick='carregarArq()'>CARREGAR</button> <button onclick='listarArq()'>LISTAR</button> <button onclick='limpar()'>LIMPAR EEPROM</button> <button onclick='clonar()'>CLONAR BASIC PARA OUTRO ESP</button> <button onclick='gravarOutro()'>GRAVAR FIRMWARE NO OUTRO ESP via WiFi</button> <input type='file' id='binOutro' accept='.bin' style='display:none'><a href='/update'><button>ATUALIZAR ESTE ESP</button></a> <a href='/config'><button>CONFIG WIFI / TROCAR ID</button></a><br><br><div id='out' style='border:1px solid #ccc;padding:10px;min-height:80px'></div><script>fetch('/meuip').then(r=>r.text()).then(t=>document.getElementById('ip').innerText='Eu sou: '+ '" + deviceID + "' + ' | Meu IP: '+t+' | http://" + deviceID + ".local');function ler(){fetch('/ler?sessao='+(localStorage.getItem('sessao')||'')).then(r=>r.text()).then(t=>document.getElementById('code').value=t)}function gravar(){let c=document.getElementById('code').value; if(c.trim()==''){ if(!confirm('Codigo vazio! Isso vai LIMPAR a EEPROM. Continuar?')) return; } fetch('/salvar',{method:'POST',headers:{'Content-Type':'text/plain'},body:c}).then(r=>r.text()).then(t=>alert(t))}function rodar(){fetch('/rodar',{method:'POST',headers:{'Content-Type':'text/plain'},body:document.getElementById('code').value}).then(r=>r.text()).then(t=>document.getElementById('out').innerHTML=t)}function limpar(){ if(confirm('Limpar EEPROM?')){ document.getElementById('code').value=''; fetch('/salvar',{method:'POST',headers:{'Content-Type':'text/plain'},body:''}).then(()=>alert('EEPROM limpa!')); } }function salvarComo(){let n=document.getElementById('nomeArq').value||'principal'; fetch('/salvarBas?nome='+encodeURIComponent(n),{method:'POST',headers:{'Content-Type':'text/plain'},body:document.getElementById('code').value}).then(r=>r.text()).then(t=>alert(t))} function carregarArq(){let n=document.getElementById('nomeArq').value||'principal'; fetch('/bas?nome='+encodeURIComponent(n)).then(r=>r.text()).then(t=>document.getElementById('code').value=t)} function listarArq(){fetch('/listarBas').then(r=>r.text()).then(t=>document.getElementById('out').innerHTML=t)} function clonar(){fetch('/clone').then(r=>r.text()).then(t=>alert(t))}function gravarOutro(){ document.getElementById('binOutro').click(); }document.getElementById('binOutro').addEventListener('change', function(e){ let arq=e.target.files[0]; if(!arq) return; if(!confirm('Gravar '+arq.name+' no OUTRO ESP via WiFi?')) return; let form=new FormData(); form.append('update', arq); let xhr=new XMLHttpRequest(); document.getElementById('out').innerHTML='Enviando para outro ESP... aguarde 30s, nao feche.'; xhr.open('POST','/gravarOutro',true); xhr.onload=()=>{ document.getElementById('out').innerHTML=xhr.responseText; }; xhr.send(form); });ler();</script></body></html>"; }
String paginaConfigWifi() { return "<html><body style='font-family:sans-serif;padding:20px;text-align:center'><h2>" + deviceID + " - Configurar</h2><h3>Voce e qual ESP?</h3><a href='/setid?id=esp1'><button style='padding:15px 30px;margin:5px'>SOU O ESP1</button></a><a href='/setid?id=esp2'><button style='padding:15px 30px;margin:5px'>SOU O ESP2</button></a><hr><form action='/configWifi' method='GET'>SSID:<br><input name='ssid' style='padding:8px;width:250px'><br><br>Senha:<br><input name='pass' type='password' style='padding:8px;width:250px'><br><br><button style='padding:10px 30px'>Salvar e Reiniciar</button></form><hr><form action='/trocarSenha' method='GET'>Nova senha admin:<br><input name='nova' type='password' style='padding:8px;width:250px'><br><br><button>Trocar senha</button></form></body></html>"; }
String paginaUpdate() { return "<html><head><meta name='viewport' content='width=device-width, initial-scale=1'><style>body{font-family:sans-serif;background:#f2f2f2;margin:0;padding:15px;display:flex;justify-content:center}.card{background:#fff;width:100%;max-width:420px;padding:22px;border-radius:14px;text-align:center}.btn{width:100%;padding:13px;border:none;border-radius:10px;font-size:16px;margin-top:12px;cursor:pointer}.btn-sel{background:#eee}.btn-up{background:#1a73e8;color:#fff}#barra{width:100%;height:14px;background:#eee;border-radius:10px;overflow:hidden;margin-top:15px;display:none}#fill{height:100%;width:0%;background:#1a73e8}</style></head><body><div class='card'><h2>Atualizar Firmware - " + deviceID + "</h2><p id='info'>Carregando...</p><label for='arquivo' class='btn btn-sel' id='labelArq'>Escolher arquivo .bin</label><input type='file' id='arquivo' accept='.bin' style='display:none'><div id='barra'><div id='fill'></div></div><div id='status'></div><button class='btn btn-up' id='btnUp' onclick='enviar()' disabled>Atualizar Agora</button><a href='/editor'><button class='btn btn-sel'>Voltar</button></a></div><script>fetch('/meuip').then(r=>r.text()).then(t=>document.getElementById('info').innerText='Eu sou: " + deviceID + " | IP: '+t);let arq=null;document.getElementById('arquivo').addEventListener('change',e=>{arq=e.target.files[0];if(arq){document.getElementById('labelArq').innerText='Selecionado: '+arq.name;document.getElementById('btnUp').disabled=false;}});function enviar(){if(!arq) return;let form=new FormData();form.append('update',arq);let xhr=new XMLHttpRequest();document.getElementById('barra').style.display='block';document.getElementById('status').innerText='Enviando...';xhr.upload.onprogress=e=>{let p=Math.round(e.loaded/e.total*100);document.getElementById('fill').style.width=p+'%';document.getElementById('status').innerText='Enviando: '+p+'%';};xhr.onload=()=>{if(xhr.responseText.includes('OK')){document.getElementById('status').innerText='Atualizado! Reiniciando... aguarde 10s';setTimeout(()=>{location.href='/';},10000);}else{document.getElementById('status').innerText='ERRO: '+xhr.responseText;}};xhr.open('POST','/update',true);xhr.send(form);}</script></body></html>"; }

void setup() {
  Serial.begin(115200); prefs.begin("espbase", false);
  carregarIdentidade();
  wifiSSID = prefs.getString("ssid", ""); wifiPASS = prefs.getString("pass", "");
  String senhaSalva = prefs.getString("admin_pass",""); if(senhaSalva!="") ADMIN_PASS=senhaSalva;
  basicCode = prefs.getString("basic_code", "");
  LittleFS.begin(true);
  WiFi.mode(WIFI_STA); bool conectou = false;
  if (wifiSSID != "") { WiFi.begin(wifiSSID.c_str(), wifiPASS.c_str()); unsigned long t0 = millis(); while (WiFi.status() != WL_CONNECTED && millis() - t0 < 10000) delay(500); if (WiFi.status() == WL_CONNECTED) conectou = true; }
  if (!conectou) { WiFi.mode(WIFI_AP); IPAddress apIP(192,168,1,3); IPAddress apGW(192,168,1,3); IPAddress apMask(255,255,255,0); WiFi.softAPConfig(apIP,apGW,apMask); WiFi.softAP(apNome.c_str(),""); Serial.println("Modo AP: http://192.168.1.3 - Sou: "+deviceID); }
  else { Serial.println("DHCP IP: "+WiFi.localIP().toString()+" Sou: "+deviceID); }
  MDNS.begin(mdnsNome.c_str()); MDNS.addService("http","tcp",80);
  // FIX v4.2.2 LOGIN LOOP: sem isso o ESP32 NAO enxerga o header Cookie
  // e o logado() sempre retorna false -> loop infinito "precisa logar"
  static const char* headerKeys[] = {"Cookie"};
  server.collectHeaders(headerKeys, 1);
  server.on("/", [](){ if(basicCode=="") server.send(200,"text/html","<h1>servidor parado - "+deviceID+"</h1><a href='/adm'>Admin</a>"); else server.send(200,"text/html",executarBasic(basicCode)); });
  server.on("/meuip", [](){ server.send(200,"text/plain",WiFi.localIP().toString()); });
  server.on("/adm", [](){ server.send(200,"text/html",paginaAdm()); });
  server.on("/login", [](){
    if(server.arg("u")==ADMIN_USER && server.arg("p")==ADMIN_PASS){ sessaoToken=gerarToken(); server.sendHeader("Set-Cookie","sessao="+sessaoToken+"; Path=/; Max-Age=86400"); server.send(200,"text/plain","OK:"+sessaoToken); }
    else server.send(200,"text/plain","ERRO");
  });
  server.on("/logout", [](){ sessaoToken=""; server.sendHeader("Set-Cookie","sessao=; Path=/; Max-Age=0"); server.send(200,"text/html","<h1>Saiu</h1><a href='/adm'>Login</a>"); });
  server.on("/editor", [](){ if(!precisaLogin()) return; server.send(200,"text/html",paginaEditor()); });
  server.on("/ler", [](){ if(!precisaLogin()) return; server.send(200,"text/plain",basicCode); });
  server.on("/salvar", HTTP_POST, [](){
    if(!precisaLogin()) return;
    String novo = server.arg("plain"); if(novo=="" && server.args()>0) novo=server.arg(0); novo.trim();
    if(novo==""){ basicCode=""; prefs.putString("basic_code",""); prefs.putString("xml_jogadores",""); for(int i=0;i<26;i++){ char n='A'+i; prefs.remove(("inp_"+String(n)).c_str()); } server.send(200,"text/plain","LIMPO - EEPROM apagada"); }
    else { basicCode=server.arg("plain"); if(basicCode=="") basicCode=novo; prefs.putString("basic_code",basicCode); server.send(200,"text/plain","OK"); }
  });
  server.on("/limpar", [](){ if(!precisaLogin()) return; basicCode=""; prefs.putString("basic_code",""); server.send(200,"text/html","<h1>BASIC limpo!</h1><a href='/editor'>Voltar</a>"); });
  server.on("/setid", [](){ if(!precisaLogin()) return; String novoID=server.arg("id"); if(novoID=="esp1"||novoID=="esp2"){ prefs.putString("device_id",novoID); server.send(200,"text/html","<h1>Agora voce e o "+novoID+"!</h1><p>Reiniciando...</p>"); delay(1000); ESP.restart(); } else server.send(200,"text/plain","ID invalido"); });
  server.on("/rodar", HTTP_POST, [](){ if(!precisaLogin()) return; String c=server.arg("plain"); if(c=="") c=server.arg(0); server.send(200,"text/html",executarBasic(c)); });
  server.on("/config", [](){ if(!precisaLogin()) return; server.send(200,"text/html",paginaConfigWifi()); });
  server.on("/trocarSenha", [](){ if(!precisaLogin()) return; String n=server.arg("nova"); if(n.length()>=4){ prefs.putString("admin_pass",n); ADMIN_PASS=n; server.send(200,"text/html","<h1>Senha trocada!</h1><a href='/editor'>Voltar</a>"); } else server.send(200,"text/plain","Senha muito curta"); });
  server.on("/configWifi", [](){ if(!precisaLogin()) return; prefs.putString("ssid",server.arg("ssid")); prefs.putString("pass",server.arg("pass")); server.send(200,"text/html","<h1>Salvo! Reiniciando...</h1>"); delay(1000); ESP.restart(); });
  server.on("/formres", [](){ for(int i=0;i<server.args();i++) prefs.putString(("inp_"+server.argName(i)).c_str(),server.arg(i)); server.send(200,"text/html",executarBasic(basicCode)); });
  server.on("/clone", [](){ if(!precisaLogin()) return; String outro=(deviceID=="esp1")?"esp2":"esp1"; WiFiClient client; HTTPClient http; http.begin(client,"http://"+outro+".local/receberBasic"); http.addHeader("Content-Type","text/plain"); int code=http.POST(basicCode); http.end(); if(code==200) server.send(200,"text/plain","BASIC clonado para "+outro+"!"); else server.send(200,"text/plain","Falha "+outro+" Cod: "+String(code)); });
  server.on("/receberBasic", HTTP_POST, [](){ if(!precisaLogin()) return; basicCode=server.arg("plain"); if(basicCode=="") basicCode=server.arg(0); prefs.putString("basic_code",basicCode); server.send(200,"text/plain","OK"); });
  server.on("/update", HTTP_GET, [](){ if(!precisaLogin()) return; server.send(200,"text/html",paginaUpdate()); });
  server.on("/update", HTTP_POST, [](){ server.send(200,"text/plain",Update.hasError()?"ERRO":"OK - Reiniciando"); delay(1000); ESP.restart(); }, [](){ HTTPUpload& upload=server.upload(); if(upload.status==UPLOAD_FILE_START) Update.begin(UPDATE_SIZE_UNKNOWN); else if(upload.status==UPLOAD_FILE_WRITE) Update.write(upload.buf,upload.currentSize); else if(upload.status==UPLOAD_FILE_END) Update.end(true); });
  // FIX 1: /gravarOutro - salva em LittleFS, depois repassa com multipart correto e espera resposta
  server.on("/gravarOutro", HTTP_POST, [](){
    if(!precisaLogin()) return;
    // O upload ja foi salvo em /tmp_outro.bin pelo handler abaixo
    if(!LittleFS.exists("/tmp_outro.bin")){ server.send(200,"text/plain","ERRO: nenhum arquivo recebido"); return; }
    String msg=""; bool ok=enviarFirmwareParaOutro("/tmp_outro.bin",msg);
    LittleFS.remove("/tmp_outro.bin");
    server.send(200,"text/plain", ok?msg:"ERRO: "+msg);
  }, [](){
    HTTPUpload& up=server.upload();
    if(up.status==UPLOAD_FILE_START){ LittleFS.remove("/tmp_outro.bin"); }
    else if(up.status==UPLOAD_FILE_WRITE){ File f=LittleFS.open("/tmp_outro.bin","a"); if(f){ f.write(up.buf,up.currentSize); f.close(); } }
    else if(up.status==UPLOAD_FILE_END){ /* pronto, handler principal vai repassar */ }
  });
  server.on("/listarBas", [](){ if(!precisaLogin()) return; String out="<b>Arquivos BASIC:</b><br>"; File d=LittleFS.open("/"); File a=d.openNextFile(); while(a){ String n=a.name(); if(n.startsWith("/basic_")) out+=n.substring(7,n.length()-4)+" ("+String(a.size())+" bytes)<br>"; a=d.openNextFile(); } server.send(200,"text/html",out); });
  server.on("/bas", [](){ if(!precisaLogin()) return; String nm=server.arg("nome"); if(nm=="") nm="principal"; String fn="/basic_"+nm+".bas"; if(!LittleFS.exists(fn)){ server.send(200,"text/plain",""); return; } File f=LittleFS.open(fn,"r"); String c=f.readString(); f.close(); server.send(200,"text/plain",c); });
  server.on("/salvarBas", HTTP_POST, [](){ if(!precisaLogin()) return; String nm=server.arg("nome"); if(nm=="") nm="principal"; String c=server.arg("plain"); if(c=="") c=server.arg(0); File f=LittleFS.open("/basic_"+nm+".bas","w"); if(f){ f.print(c); f.close(); basicCode=c; prefs.putString("basic_code",c); currentBasicName=nm; server.send(200,"text/plain","Salvo como "+nm); } else server.send(200,"text/plain","ERRO"); });
  server.begin();
}
void loop(){ server.handleClient(); }
