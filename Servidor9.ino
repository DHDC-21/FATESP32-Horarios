// ESP1.ino - FINAL COMPLETO - VERSAO 2.0
// DHCP + AP 192.168.1.3 + mDNS esp1.local + BASIC MODERNO
// Comandos: FOR NEXT DIM LET PRINT IF ELSE ENDIF ARRAY SEARCH ASM ENDASM
//           BLOAD BSEVA COLOR BCOLOR LINE INPUT FORM LOCATE XML GOTO GOSUB RETURN
#include <WiFi.h>
#include <WebServer.h>
#include <Preferences.h>
#include <ESPmDNS.h>
#include <HTTPClient.h>
#include <Update.h>

Preferences prefs;
WebServer server(80);
String basicCode = "";
String wifiSSID = "";
String wifiPASS = "";
String ADMIN_USER = "admin";
String ADMIN_PASS = "1234";

// ============ MEMORIA BASIC ============
float vars[26];
String strVars[26];
String corTexto = "black";
String corFundo = "white";

// Arrays DIM
String arrayNomes[10];
float arrayVals[10][100];
String arrayStr[10][100];
int arrayCount = 0;

// Comandos ASM
String asmComandos[20];
int asmCount = 0;

// Matriz XML - 50 linhas x 10 colunas
String xmlMatriz[50][10];
String xmlColunas[10];
int xmlLinhas = 0;
int xmlCols = 0;

// ============ FUNCOES ============
float chamarFuncao(String nome, String argStr) {
  nome.toUpperCase();
  if (nome == "PINREAD") return ((int)argStr.toInt() % 2 == 0) ? 1 : 0;
  if (nome == "ANALOGREAD") return 2048;
  if (nome == "MILLIS") return millis();
  if (nome == "RANDOM") return random(0, 100);
  if (nome == "TEMP") return 25.5;
  if (nome == "SEARCH") {
    int sep = argStr.indexOf('|');
    if (sep < 0) return -1;
    String texto = argStr.substring(0, sep);
    String busca = argStr.substring(sep + 1);
    return texto.indexOf(busca);
  }
  return 0;
}

void executarASM(String cmd) {
  cmd.trim();
  Serial.println("[ASM] " + cmd);
  if (cmd.startsWith("DEF ")) {
    String nome = cmd.substring(4); nome.trim(); nome.toUpperCase();
    if (asmCount < 20) { asmComandos[asmCount] = nome; asmCount++; }
  }
  if (cmd.startsWith("DELAY")) delay(cmd.substring(6).toInt());
}

void xmlCarregar(String conteudo) {
  xmlLinhas = 0; xmlCols = 0;
  for (int i = 0; i < 50; i++) for (int j = 0; j < 10; j++) xmlMatriz[i][j] = "";
  int pos = 0; int linha = 0; int col = 0;
  while (pos < (int)conteudo.length() && linha < 50) {
    int abre = conteudo.indexOf('<', pos);
    if (abre < 0) break;
    if (conteudo[abre + 1] == '/') { pos = abre + 1; continue; }
    int fechaTag = conteudo.indexOf('>', abre);
    if (fechaTag < 0) break;
    String tag = conteudo.substring(abre + 1, fechaTag);
    tag.trim();
    if (tag == "jogadores" || tag == "jogador" || tag == "item" || tag == "row" || tag == "dados") {
      if (tag == "jogador" || tag == "item" || tag == "row") {
        if (col > 0) { linha++; col = 0; }
      }
      pos = fechaTag + 1; continue;
    }
    String fimTag = "</" + tag + ">";
    int fimVal = conteudo.indexOf(fimTag, fechaTag);
    if (fimVal < 0) break;
    String valor = conteudo.substring(fechaTag + 1, fimVal);
    valor.trim();
    if (linha == 0) { xmlColunas[col] = tag; xmlCols = col + 1; }
    xmlMatriz[linha][col] = valor;
    col++;
    if (col >= 10) { linha++; col = 0; }
    pos = fimVal + fimTag.length();
  }
  if (col > 0) xmlLinhas = linha + 1; else xmlLinhas = linha;
}

void xmlOrdenar(String coluna) {
  int idx = -1;
  for (int i = 0; i < xmlCols; i++) if (xmlColunas[i] == coluna) idx = i;
  if (idx < 0) return;
  for (int i = 0; i < xmlLinhas - 1; i++) {
    for (int j = 0; j < xmlLinhas - i - 1; j++) {
      float a = xmlMatriz[j][idx].toFloat();
      float b = xmlMatriz[j + 1][idx].toFloat();
      bool troca = false;
      if (xmlMatriz[j][idx].toFloat() != 0 || xmlMatriz[j][idx] == "0") { if (a > b) troca = true; }
      else { if (xmlMatriz[j][idx] > xmlMatriz[j + 1][idx]) troca = true; }
      if (troca) {
        for (int c = 0; c < xmlCols; c++) {
          String tmp = xmlMatriz[j][c];
          xmlMatriz[j][c] = xmlMatriz[j + 1][c];
          xmlMatriz[j + 1][c] = tmp;
        }
      }
    }
  }
}

// ============ INTERPRETADOR BASIC ============
String executarBasic(String codigo) {
  String saida = "<html><body style='font-family:sans-serif;padding:20px;background:" + corFundo + ";color:" + corTexto + "'>";
  String linhas[200]; int linhasCount = 0; int start = 0;
  for (int i = 0; i <= codigo.length(); i++) {
    if (i == codigo.length() || codigo[i] == '\n') {
      String l = codigo.substring(start, i); l.trim();
      if (l.length() > 0) linhas[linhasCount++] = l;
      start = i + 1; if (linhasCount >= 200) break;
    }
  }
  String rotN[50]; int rotL[50]; int rotC = 0;
  for (int i = 0; i < linhasCount; i++) {
    String l = linhas[i]; l.trim();
    if (l.endsWith(":")) {
      String n = l.substring(0, l.length() - 1); n.trim(); n.toUpperCase();
      if (rotC < 50) { rotN[rotC] = n; rotL[rotC] = i; rotC++; }
    }
  }
  auto acharRotulo = [&](String nome) -> int {
    nome.trim(); nome.toUpperCase();
    for (int i = 0; i < rotC; i++) if (rotN[i] == nome) return rotL[i];
    return -1;
  };

  int stackGosub[20]; int spG = 0;
  char forVar[10]; float forFim[10]; float forStep[10]; int forVolta[10]; int forSp = 0;
  bool emASM = false; bool emForm = false; String formTitulo = "";
  String htmlForm = "";
  int pc = 0; int loops = 0;

  while (pc < linhasCount && loops < 5000) {
    loops++;
    String linha = linhas[pc]; linha.trim();
    if (linha.endsWith(":")) { pc++; continue; }
    int p = 0; while (p < (int)linha.length() && linha[p] >= '0' && linha[p] <= '9') p++;
    if (p > 0) { linha = linha.substring(p); linha.trim(); }
    String cmd = ""; bool asp = false;
    for (int i = 0; i < (int)linha.length(); i++) { char c = linha[i]; if (c == '"') asp = !asp; if (!asp) c = toupper(c); cmd += c; }

    // ASM
    if (cmd == "ASM") { emASM = true; pc++; continue; }
    if (cmd == "ENDASM") { emASM = false; pc++; continue; }
    if (emASM) { executarASM(cmd); pc++; continue; }
    if (cmd.startsWith("ASM ")) { executarASM(cmd.substring(4)); pc++; continue; }

    // FORM
    if (cmd.startsWith("FORM")) {
      String t = cmd.substring(4); t.trim(); t.replace("\"", "");
      formTitulo = t; emForm = true;
      htmlForm += "<div style='border:1px solid #000;padding:15px;border-radius:10px;max-width:400px;margin:10px 0;background:#fff;color:#000'><h3>" + formTitulo + "</h3><form method='GET' action='/formres'>";
      pc++; continue;
    }
    if (cmd == "ENDFORM") {
      if (emForm) { htmlForm += "<button type='submit'>OK</button></form></div>"; saida += htmlForm; htmlForm = ""; emForm = false; }
      pc++; continue;
    }

    // INPUT
    if (cmd.startsWith("INPUT")) {
      String resto = cmd.substring(5); resto.trim();
      int virg = resto.indexOf(',');
      String pergunta = resto.substring(0, virg); pergunta.replace("\"", ""); pergunta.trim();
      String varNome = resto.substring(virg + 1); varNome.trim();
      if (emForm) {
        htmlForm += pergunta + "<br><input name='" + varNome + "' style='width:100%;padding:8px;margin:5px 0'><br>";
      } else {
        saida += "<form method='GET' action='/formres'>" + pergunta + "<br><input name='" + varNome + "' style='padding:8px'><button>OK</button></form><br>";
      }
      String v = prefs.getString(("inp_" + varNome).c_str(), "");
      if (v != "" && varNome.length() == 1) {
        if (v.toFloat() != 0 || v == "0") vars[varNome[0] - 'A'] = v.toFloat();
        strVars[varNome[0] - 'A'] = v;
      }
      pc++; continue;
    }

    // LOCATE
    if (cmd.startsWith("LOCATE")) {
      String resto = cmd.substring(6); resto.trim();
      int virg = resto.indexOf(',');
      String xs = resto.substring(0, virg); xs.trim();
      String ys = resto.substring(virg + 1); ys.trim();
      saida += "<div style='position:absolute;left:" + xs + "px;top:" + ys + "px'>";
      pc++; continue;
    }

    // COLOR BCOLOR LINE
    if (cmd.startsWith("COLOR")) { corTexto = cmd.substring(5); corTexto.trim(); corTexto.toLowerCase(); saida += "<span style='color:" + corTexto + "'>"; pc++; continue; }
    if (cmd.startsWith("BCOLOR")) { corFundo = cmd.substring(6); corFundo.trim(); corFundo.toLowerCase(); saida += "<div style='background:" + corFundo + ";padding:5px'>"; pc++; continue; }
    if (cmd.startsWith("LINE")) { saida += "<hr style='border:2px solid " + corTexto + ";background:" + corFundo + "'>"; pc++; continue; }

    // DIM
    if (cmd.startsWith("DIM")) {
      String resto = cmd.substring(3); resto.trim();
      int a = resto.indexOf('(');
      String nome = resto.substring(0, a); nome.trim();
      if (arrayCount < 10) { arrayNomes[arrayCount] = nome; arrayCount++; }
      pc++; continue;
    }

    // XML
    if (cmd.startsWith("XML")) {
      String resto = cmd.substring(3); resto.trim();
      if (resto.startsWith("LOAD")) {
        String nome = resto.substring(4); nome.trim(); nome.replace("\"", "");
        String conteudo = prefs.getString(("xml_" + nome).c_str(), "");
        if (conteudo == "") conteudo = "<jogadores><jogador><nome>Joao</nome><pontos>100</pontos></jogador><jogador><nome>Maria</nome><pontos>250</pontos></jogador><jogador><nome>Pedro</nome><pontos>50</pontos></jogador></jogadores>";
        xmlCarregar(conteudo);
        saida += "[XML] Carregado " + nome + " com " + String(xmlLinhas) + " linhas<br>";
      } else if (resto.startsWith("PRINT")) {
        saida += "<table border='1' style='border-collapse:collapse;margin:10px 0'>";
        saida += "<tr>";
        for (int c = 0; c < xmlCols; c++) saida += "<th style='padding:5px'>" + xmlColunas[c] + "</th>";
        saida += "</tr>";
        for (int l = 0; l < xmlLinhas; l++) {
          saida += "<tr>";
          for (int c = 0; c < xmlCols; c++) saida += "<td style='padding:5px'>" + xmlMatriz[l][c] + "</td>";
          saida += "</tr>";
        }
        saida += "</table>";
      } else if (resto.startsWith("SORT")) {
        String col = resto.substring(4); col.trim(); col.replace("\"", "");
        xmlOrdenar(col);
        saida += "[XML] Ordenado por " + col + "<br>";
      } else if (resto.startsWith("FILTER")) {
        String dentro = resto.substring(6); dentro.trim();
        int virg = dentro.indexOf(',');
        String col = dentro.substring(0, virg); col.replace("\"", ""); col.trim();
        String val = dentro.substring(virg + 1); val.replace("\"", ""); val.trim();
        int idx = -1;
        for (int i = 0; i < xmlCols; i++) if (xmlColunas[i] == col) idx = i;
        if (idx >= 0) {
          int novaLinhas = 0; String temp[50][10];
          for (int l = 0; l < xmlLinhas; l++) {
            if (xmlMatriz[l][idx] == val) {
              for (int c = 0; c < xmlCols; c++) temp[novaLinhas][c] = xmlMatriz[l][c];
              novaLinhas++;
            }
          }
          for (int l = 0; l < novaLinhas; l++) for (int c = 0; c < xmlCols; c++) xmlMatriz[l][c] = temp[l][c];
          xmlLinhas = novaLinhas;
          saida += "[XML] Filtrado " + col + " = " + val + " -> " + String(xmlLinhas) + " linhas<br>";
        }
      } else if (resto.startsWith("SAVE")) {
        String nome = resto.substring(4); nome.trim(); nome.replace("\"", "");
        String out = "<jogadores>";
        for (int l = 0; l < xmlLinhas; l++) {
          out += "<jogador>";
          for (int c = 0; c < xmlCols; c++) out += "<" + xmlColunas[c] + ">" + xmlMatriz[l][c] + "</" + xmlColunas[c] + ">";
          out += "</jogador>";
        }
        out += "</jogadores>";
        prefs.putString(("xml_" + nome).c_str(), out);
        saida += "[XML] Salvo " + nome + "<br>";
      }
      pc++; continue;
    }

    // BSEVA BLOAD
    if (cmd.startsWith("BSEVA")) {
      String resto = cmd.substring(5); resto.trim();
      int virg = resto.indexOf(',');
      String nome = resto.substring(0, virg); nome.replace("\"", ""); nome.trim();
      prefs.putFloat(("bseva_" + nome + "_A").c_str(), vars[0]);
      prefs.putString(("bseva_" + nome + "_STR").c_str(), strVars[0]);
      saida += "[BSEVA] Salvo " + nome + "<br>";
      pc++; continue;
    }
    if (cmd.startsWith("BLOAD")) {
      String resto = cmd.substring(5); resto.trim();
      int virg = resto.indexOf(',');
      String nome = resto.substring(0, virg); nome.replace("\"", ""); nome.trim();
      vars[0] = prefs.getFloat(("bseva_" + nome + "_A").c_str(), 0);
      strVars[0] = prefs.getString(("bseva_" + nome + "_STR").c_str(), "");
      saida += "[BLOAD] Carregado " + nome + "<br>";
      pc++; continue;
    }

    // PRINT
    if (cmd.startsWith("PRINT")) {
      String resto = cmd.substring(5); resto.trim();
      if (resto.startsWith("\"")) {
        int fim = resto.indexOf('"', 1);
        if (fim > 0) saida += "<span style='color:" + corTexto + "'>" + resto.substring(1, fim) + "</span><br>";
      } else if (resto.indexOf('(') > 0) {
        if (resto.startsWith("SEARCH")) {
          int a = resto.indexOf('('); int b = resto.lastIndexOf(')');
          String dentro = resto.substring(a + 1, b);
          int virg = dentro.indexOf(',');
          String t1 = dentro.substring(0, virg); t1.replace("\"", ""); t1.trim();
          String t2 = dentro.substring(virg + 1); t2.replace("\"", ""); t2.trim();
          saida += String(chamarFuncao("SEARCH", t1 + "|" + t2)) + "<br>";
        } else {
          int a = resto.indexOf('('); String nome = resto.substring(0, a);
          int idx = resto.substring(a + 1, resto.indexOf(')')).toInt();
          for (int i = 0; i < arrayCount; i++) if (arrayNomes[i] == nome) {
            if (arrayStr[i][idx] != "") saida += arrayStr[i][idx] + "<br>";
            else saida += String(arrayVals[i][idx]) + "<br>";
          }
        }
      } else if (resto.length() == 1) {
        if (strVars[resto[0] - 'A'] != "" && vars[resto[0] - 'A'] == 0) saida += strVars[resto[0] - 'A'] + "<br>";
        else saida += String(vars[resto[0] - 'A']) + "<br>";
      } else if (resto.length() > 0) saida += resto + "<br>";
      pc++; continue;
    }

    // IF ELSE ENDIF
    if (cmd.startsWith("IF") && cmd.indexOf("THEN") > 0) {
      int thenPos = cmd.indexOf("THEN");
      String cond = cmd.substring(2, thenPos); cond.trim();
      String acao = cmd.substring(thenPos + 4); acao.trim();
      char v = cond[0]; int eq = cond.indexOf('=');
      float esperado = cond.substring(eq + 1).toFloat();
      bool ok = (vars[v - 'A'] == esperado);
      if (acao == "") {
        if (!ok) {
          int nivel = 1;
          for (int i = pc + 1; i < linhasCount; i++) {
            String l2 = linhas[i]; l2.trim(); l2.toUpperCase();
            if (l2.startsWith("IF ")) nivel++;
            if (l2 == "ENDIF") { nivel--; if (nivel == 0) { pc = i + 1; break; } }
            if (l2 == "ELSE" && nivel == 1) { pc = i + 1; break; }
          }
        } else { pc++; }
        continue;
      } else {
        if (ok && acao.startsWith("GOTO")) {
          String alvo = acao.substring(4); alvo.trim();
          int dest = acharRotulo(alvo);
          if (dest >= 0) { pc = dest + 1; continue; }
        }
        pc++; continue;
      }
    }
    if (cmd == "ELSE") {
      int nivel = 1;
      for (int i = pc + 1; i < linhasCount; i++) {
        String l2 = linhas[i]; l2.trim(); l2.toUpperCase();
        if (l2.startsWith("IF ")) nivel++;
        if (l2 == "ENDIF") { nivel--; if (nivel == 0) { pc = i + 1; break; } }
      }
      continue;
    }
    if (cmd == "ENDIF") { pc++; continue; }

    // FOR NEXT
    if (cmd.startsWith("FOR")) {
      String resto = cmd.substring(3); resto.trim();
      char varNome = resto[0]; int eq = resto.indexOf('=');
      int toPos = resto.indexOf(" TO ");
      String iniS = resto.substring(eq + 1, toPos); iniS.trim();
      String resto2 = resto.substring(toPos + 4); resto2.trim();
      float fimV = 0; float stepV = 1;
      int sPos = resto2.indexOf(" STEP ");
      if (sPos >= 0) { fimV = resto2.substring(0, sPos).toFloat(); stepV = resto2.substring(sPos + 6).toFloat(); }
      else fimV = resto2.toFloat();
      float iniV = iniS.toFloat();
      if (iniS.length() == 1 && iniS[0] >= 'A' && iniS[0] <= 'Z') iniV = vars[iniS[0] - 'A'];
      vars[varNome - 'A'] = iniV;
      if (forSp < 10) { forVar[forSp] = varNome; forFim[forSp] = fimV; forStep[forSp] = stepV; forVolta[forSp] = pc + 1; forSp++; }
      pc++; continue;
    }
    if (cmd.startsWith("NEXT")) {
      String resto = cmd.substring(4); resto.trim(); char varNome = resto[0];
      for (int i = forSp - 1; i >= 0; i--) if (forVar[i] == varNome) {
        vars[varNome - 'A'] += forStep[i];
        bool cont = (forStep[i] > 0) ? (vars[varNome - 'A'] <= forFim[i]) : (vars[varNome - 'A'] >= forFim[i]);
        if (cont) pc = forVolta[i]; else { forSp = i; pc++; }
        break;
      }
      continue;
    }

    // GOTO GOSUB RETURN
    if (cmd.startsWith("GOTO")) {
      String alvo = cmd.substring(4); alvo.trim(); int d = acharRotulo(alvo);
      if (d >= 0) { pc = d + 1; continue; }
      pc++; continue;
    }
    if (cmd.startsWith("GOSUB")) {
      String alvo = cmd.substring(5); alvo.trim(); int d = acharRotulo(alvo);
      if (d >= 0) { if (spG < 20) stackGosub[spG++] = pc + 1; pc = d + 1; continue; }
      pc++; continue;
    }
    if (cmd == "RETURN") { if (spG > 0) pc = stackGosub[--spG]; else pc++; continue; }

    // ATRIBUICAO - LET A = 5 ou A = 5 ou NOTAS(0) = 10 ou A = SEARCH(...)
    if (cmd.startsWith("LET")) cmd = cmd.substring(3);
    {
      int eq = cmd.indexOf('=');
      if (eq > 0) {
        String esquerda = cmd.substring(0, eq); esquerda.trim();
        String direita = cmd.substring(eq + 1); direita.trim();
        if (esquerda.indexOf('(') > 0) {
          int a = esquerda.indexOf('('); String nome = esquerda.substring(0, a); int idx = esquerda.substring(a + 1, esquerda.indexOf(')')).toInt();
          for (int i = 0; i < arrayCount; i++) if (arrayNomes[i] == nome) {
            if (direita.startsWith("\"")) { int f = direita.indexOf('"', 1); arrayStr[i][idx] = direita.substring(1, f); }
            else arrayVals[i][idx] = direita.toFloat();
          }
          pc++; continue;
        }
        if (esquerda.length() == 1 && esquerda[0] >= 'A' && esquerda[0] <= 'Z') {
          char vn = esquerda[0];
          if (direita.startsWith("\"")) { int f = direita.indexOf('"', 1); strVars[vn - 'A'] = direita.substring(1, f); vars[vn - 'A'] = 0; }
          else if (direita.startsWith("SEARCH")) {
            int a = direita.indexOf('('); int b = direita.lastIndexOf(')');
            String dentro = direita.substring(a + 1, b);
            int virg = dentro.indexOf(',');
            String t1 = dentro.substring(0, virg); t1.replace("\"", ""); t1.trim();
            String t2 = dentro.substring(virg + 1); t2.replace("\"", ""); t2.trim();
            if (t1.length() == 1 && t1[0] >= 'A' && t1[0] <= 'Z' && strVars[t1[0] - 'A'] != "") t1 = strVars[t1[0] - 'A'];
            vars[vn - 'A'] = chamarFuncao("SEARCH", t1 + "|" + t2);
          }
          else if (direita.indexOf('(') > 0) {
            int a = direita.indexOf('('); int b = direita.indexOf(')');
            String fn = direita.substring(0, a); float arg = direita.substring(a + 1, b).toFloat();
            vars[vn - 'A'] = chamarFuncao(fn, String(arg));
          } else if (direita.length() == 1 && direita[0] >= 'A' && direita[0] <= 'Z') {
            vars[vn - 'A'] = vars[direita[0] - 'A'];
          } else {
            vars[vn - 'A'] = direita.toFloat();
          }
          pc++; continue;
        }
      }
    }

    if (cmd == "END" || cmd == "STOP") break;
    for (int i = 0; i < asmCount; i++) if (cmd == asmComandos[i]) { Serial.println("ASM CMD: " + cmd); pc++; break; }
    pc++;
  }

  saida += "<hr><a href='/'>Voltar</a> | <a href='/adm'>Admin</a></body></html>";
  return saida;
}

// ============ PAGINAS ============
String paginaAdm() {
  return "<html><body style='display:flex;justify-content:center;align-items:center;height:100vh;font-family:sans-serif'><div style='width:300px;border:1px solid #000;padding:20px;text-align:center;border-radius:8px'><h3>ESP1 - Login</h3><input id='u' placeholder='usuario' style='width:100%;padding:8px;margin:5px 0'><br><input id='p' type='password' placeholder='senha' style='width:100%;padding:8px;margin:5px 0'><br><button onclick='login()' style='padding:10px 30px'>OK</button><script>function login(){fetch('/login?u='+document.getElementById('u').value+'&p='+document.getElementById('p').value).then(r=>r.text()).then(t=>{if(t=='OK') location.href='/editor'; else alert('Login errado');})}</script></div></body></html>";
}
String paginaEditor() {
  return "<html><body style='font-family:sans-serif;padding:15px'><h2>Editor BASIC - ESP1</h2><p id='ip'></p><textarea id='code' style='width:100%;height:50vh;font-family:monospace;font-size:15px'></textarea><br><br><button onclick='ler()'>LER</button> <button onclick='gravar()'>GRAVAR</button> <button onclick='rodar()'>RODAR</button> <button onclick='clonar()'>CLONAR PARA ESP2</button> <a href='/update'><button>ATUALIZAR FIRMWARE</button></a> <a href='/config'><button>CONFIG WIFI</button></a><br><br><div id='out' style='border:1px solid #ccc;padding:10px;min-height:80px'></div><script>fetch('/meuip').then(r=>r.text()).then(t=>document.getElementById('ip').innerText='Meu IP: '+t+' | http://esp1.local');function ler(){fetch('/ler').then(r=>r.text()).then(t=>document.getElementById('code').value=t)}function gravar(){fetch('/salvar',{method:'POST',body:document.getElementById('code').value}).then(()=>alert('Gravado!'))}function rodar(){fetch('/rodar',{method:'POST',body:document.getElementById('code').value}).then(r=>r.text()).then(t=>document.getElementById('out').innerHTML=t)}function clonar(){fetch('/clone').then(r=>r.text()).then(t=>alert(t))}ler();</script></body></html>";
}
String paginaConfigWifi() {
  return "<html><body style='font-family:sans-serif;padding:20px;text-align:center'><h2>ESP1 - Configurar WiFi</h2><form action='/configWifi' method='GET'>SSID:<br><input name='ssid' style='padding:8px;width:250px'><br><br>Senha:<br><input name='pass' type='password' style='padding:8px;width:250px'><br><br><button style='padding:10px 30px'>Salvar e Reiniciar</button></form></body></html>";
}
String paginaUpdate() {
  return "<html><head><meta name='viewport' content='width=device-width, initial-scale=1'><style>body{font-family:sans-serif;background:#f2f2f2;margin:0;padding:15px;display:flex;justify-content:center}.card{background:#fff;width:100%;max-width:420px;padding:22px;border-radius:14px;text-align:center}.btn{width:100%;padding:13px;border:none;border-radius:10px;font-size:16px;margin-top:12px;cursor:pointer}.btn-sel{background:#eee}.btn-up{background:#1a73e8;color:#fff}#barra{width:100%;height:14px;background:#eee;border-radius:10px;overflow:hidden;margin-top:15px;display:none}#fill{height:100%;width:0%;background:#1a73e8}</style></head><body><div class='card'><h2>Atualizar Firmware</h2><p id='info'>Carregando...</p><label for='arquivo' class='btn btn-sel' id='labelArq'>Escolher arquivo .bin</label><input type='file' id='arquivo' accept='.bin' style='display:none'><div id='barra'><div id='fill'></div></div><div id='status'></div><button class='btn btn-up' id='btnUp' onclick='enviar()' disabled>Atualizar Agora</button><a href='/editor'><button class='btn btn-sel'>Voltar</button></a></div><script>fetch('/meuip').then(r=>r.text()).then(t=>document.getElementById('info').innerText='IP: '+t);let arq=null;document.getElementById('arquivo').addEventListener('change',e=>{arq=e.target.files[0];if(arq){document.getElementById('labelArq').innerText='Selecionado: '+arq.name;document.getElementById('btnUp').disabled=false;}});function enviar(){if(!arq) return;let form=new FormData();form.append('update',arq);let xhr=new XMLHttpRequest();document.getElementById('barra').style.display='block';document.getElementById('status').innerText='Enviando...';xhr.upload.onprogress=e=>{let p=Math.round(e.loaded/e.total*100);document.getElementById('fill').style.width=p+'%';document.getElementById('status').innerText='Enviando: '+p+'%';};xhr.onload=()=>{if(xhr.responseText.includes('OK')){document.getElementById('status').innerText='Atualizado! Reiniciando... aguarde 10s';setTimeout(()=>{location.href='/';},10000);}else{document.getElementById('status').innerText='ERRO: '+xhr.responseText;}};xhr.open('POST','/update',true);xhr.send(form);}</script></body></html>";
}

void setup() {
  Serial.begin(115200);
  prefs.begin("esp1", false);
  wifiSSID = prefs.getString("ssid", "");
  wifiPASS = prefs.getString("pass", "");
  basicCode = prefs.getString("basic_code", "");
  WiFi.mode(WIFI_STA);
  bool conectou = false;
  if (wifiSSID != "") {
    WiFi.begin(wifiSSID.c_str(), wifiPASS.c_str());
    unsigned long t0 = millis();
    while (WiFi.status() != WL_CONNECTED && millis() - t0 < 10000) delay(500);
    if (WiFi.status() == WL_CONNECTED) conectou = true;
  }
  if (!conectou) {
    WiFi.mode(WIFI_AP);
    IPAddress apIP(192, 168, 1, 3); IPAddress apGW(192, 168, 1, 3); IPAddress apMask(255, 255, 255, 0);
    WiFi.softAPConfig(apIP, apGW, apMask);
    WiFi.softAP("ESP1-CONFIG", "");
    Serial.println("Modo AP: http://192.168.1.3");
  } else {
    Serial.println("DHCP IP: " + WiFi.localIP().toString());
  }
  MDNS.begin("esp1"); MDNS.addService("http", "tcp", 80);

  server.on("/", []() {
    if (basicCode == "") server.send(200, "text/html", "<h1>servidor parado</h1><a href='/adm'>Admin</a>");
    else server.send(200, "text/html", executarBasic(basicCode));
  });
  server.on("/meuip", []() { server.send(200, "text/plain", WiFi.localIP().toString()); });
  server.on("/adm", []() { server.send(200, "text/html", paginaAdm()); });
  server.on("/login", []() {
    if (server.arg("u") == ADMIN_USER && server.arg("p") == ADMIN_PASS) server.send(200, "text/plain", "OK");
    else server.send(200, "text/plain", "ERRO");
  });
  server.on("/editor", []() { server.send(200, "text/html", paginaEditor()); });
  server.on("/ler", []() { server.send(200, "text/plain", basicCode); });
  server.on("/salvar", HTTP_POST, []() {
    basicCode = server.arg("plain");
    prefs.putString("basic_code", basicCode);
    server.send(200, "text/plain", "OK");
  });
  server.on("/rodar", HTTP_POST, []() { server.send(200, "text/html", executarBasic(server.arg("plain"))); });
  server.on("/config", []() { server.send(200, "text/html", paginaConfigWifi()); });
  server.on("/configWifi", []() {
    prefs.putString("ssid", server.arg("ssid"));
    prefs.putString("pass", server.arg("pass"));
    server.send(200, "text/html", "<h1>Salvo! Reiniciando...</h1>");
    delay(1000); ESP.restart();
  });
  server.on("/formres", []() {
    for (int i = 0; i < server.args(); i++) prefs.putString(("inp_" + server.argName(i)).c_str(), server.arg(i));
    server.send(200, "text/html", executarBasic(basicCode));
  });
  server.on("/clone", []() {
    WiFiClient client; HTTPClient http;
    http.begin(client, "http://esp2.local/receberBasic");
    http.addHeader("Content-Type", "text/plain");
    int code = http.POST(basicCode); http.end();
    if (code == 200) server.send(200, "text/plain", "Clonado!");
    else server.send(200, "text/plain", "Falha ESP2 Cod: " + String(code));
  });
  server.on("/receberBasic", HTTP_POST, []() {
    basicCode = server.arg("plain");
    prefs.putString("basic_code", basicCode);
    server.send(200, "text/plain", "OK");
  });
  server.on("/update", HTTP_GET, []() { server.send(200, "text/html", paginaUpdate()); });
  server.on("/update", HTTP_POST, []() {
    server.send(200, "text/plain", Update.hasError() ? "ERRO" : "OK - Reiniciando");
    delay(1000); ESP.restart();
  }, []() {
    HTTPUpload& upload = server.upload();
    if (upload.status == UPLOAD_FILE_START) Update.begin(UPDATE_SIZE_UNKNOWN);
    else if (upload.status == UPLOAD_FILE_WRITE) Update.write(upload.buf, upload.currentSize);
    else if (upload.status == UPLOAD_FILE_END) Update.end(true);
  });
  server.begin();
}
void loop() { server.handleClient(); }