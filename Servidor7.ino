// ESP1.ino - OS FINAL - DHCP + AP 192.168.1.3 + mDNS esp1.local
// Gravar UMA VEZ via USB. Depois tudo pelo celular.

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

// ============ HARDWARE FUTURO - MOCKADO ============
float chamarFuncao(String nome, float arg) {
  nome.toUpperCase();
  if (nome == "PINREAD") {
    // FUTURO: return digitalRead((int)arg);
    return ((int)arg % 2 == 0) ? 1 : 0;
  }
  if (nome == "ANALOGREAD") {
    // FUTURO: return analogRead((int)arg);
    return 2048;
  }
  if (nome == "MILLIS") return millis();
  if (nome == "RANDOM") return random(0, 100);
  if (nome == "TEMP") return 25.5;
  return 0;
}

void executarASM(String cmd) {
  cmd.trim();
  Serial.println("[ASM] " + cmd);
  // FUTURO: pinMode, digitalWrite, etc. aqui.
  // Agora nao toca no hardware.
  if (cmd.startsWith("DELAY")) {
    delay(cmd.substring(6).toInt());
  }
}

// ============ INTERPRETADOR BASIC ============
String executarBasic(String codigo) {
  String saida = "<html><body style='font-family:sans-serif;padding:20px'>";
  String linhas[200];
  int linhasCount = 0;
  int start = 0;

  // Quebra em linhas
  for (int i = 0; i <= codigo.length(); i++) {
    if (i == codigo.length() || codigo[i] == '\n') {
      String l = codigo.substring(start, i);
      l.trim();
      // Ignora linha vazia
      if (l.length() > 0) linhas[linhasCount++] = l;
      start = i + 1;
      if (linhasCount >= 200) break;
    }
  }

  // PASSADA 1: Mapear os rotulos - ex: "outralinha:" -> linha 2
  // Guardamos nome do rotulo e em qual linha ele esta
  String rotulosNome[50];
  int rotulosLinha[50];
  int rotulosCount = 0;

  for (int i = 0; i < linhasCount; i++) {
    String l = linhas[i];
    l.trim();
    // Se termina com : e nao tem espaco, e um rotulo
    // Ex: "outralinha:" ou "OUTRALINHA:"
    if (l.endsWith(":")) {
      String nome = l.substring(0, l.length() - 1);
      nome.trim();
      nome.toUpperCase();
      if (rotulosCount < 50) {
        rotulosNome[rotulosCount] = nome;
        rotulosLinha[rotulosCount] = i;
        rotulosCount++;
      }
    }
  }

  // Funcao para achar um rotulo
  auto acharRotulo = [&](String nome) -> int {
    nome.trim();
    nome.toUpperCase();
    for (int i = 0; i < rotulosCount; i++) {
      if (rotulosNome[i] == nome) return rotulosLinha[i];
    }
    return -1;
  };

  float vars[26];
  for (int i = 0; i < 26; i++) vars[i] = 0;
  bool emASM = false;
  int stack[20];
  int sp = 0;
  int pc = 0;
  int loops = 0;

  // PASSADA 2: Executar
  while (pc < linhasCount && loops < 5000) {
    loops++;
    String linha = linhas[pc];
    linha.trim();

    // Se for rotulo, so pula - nao faz nada
    // Ex: "outralinha:"
    if (linha.endsWith(":")) { pc++; continue; }

    // Se comecar com numero antigo "10 PRINT", tira o numero para manter compatibilidade
    int p = 0;
    while (p < linha.length() && linha[p] >= '0' && linha[p] <= '9') p++;
    if (p > 0) {
      linha = linha.substring(p);
      linha.trim();
    }

    // Converte comando para maiusculo, mantendo texto entre aspas
    String cmd = "";
    bool dentroAspas = false;
    for (int i = 0; i < linha.length(); i++) {
      char c = linha[i];
      if (c == '"') dentroAspas = !dentroAspas;
      if (!dentroAspas) c = toupper(c);
      cmd += c;
    }

    if (cmd == "ASM") { emASM = true; pc++; continue; }
    if (cmd == "ENDASM") { emASM = false; pc++; continue; }
    if (emASM) { executarASM(cmd); pc++; continue; }
    if (cmd.startsWith("ASM ")) { executarASM(cmd.substring(4)); pc++; continue; }

    // PRINT
    if (cmd.startsWith("PRINT")) {
      String resto = cmd.substring(5); resto.trim();
      if (resto.startsWith("\"")) {
        int fim = resto.indexOf('"', 1);
        if (fim > 0) saida += resto.substring(1, fim) + "<br>";
      } else if (resto.length() == 1) {
        saida += String(vars[resto[0] - 'A']) + "<br>";
      } else if (resto.indexOf('(') > 0) {
        int a = resto.indexOf('(');
        int b = resto.indexOf(')');
        String fn = resto.substring(0, a);
        float arg = resto.substring(a + 1, b).toFloat();
        saida += String(chamarFuncao(fn, arg)) + "<br>";
      } else if (resto.length() > 0) {
        saida += resto + "<br>";
      }
      pc++; continue;
    }

    // LET - let a = 5  ou  let a = pinread(2)
    if (cmd.startsWith("LET")) {
      String resto = cmd.substring(3); resto.trim();
      char varNome = resto[0];
      int eq = resto.indexOf('=');
      String valStr = resto.substring(eq + 1); valStr.trim();
      float v = 0;
      if (valStr.indexOf('(') > 0) {
        int a = valStr.indexOf('(');
        int b = valStr.indexOf(')');
        String fn = valStr.substring(0, a);
        float arg = valStr.substring(a + 1, b).toFloat();
        v = chamarFuncao(fn, arg);
      } else if (valStr.length() == 1 && valStr[0] >= 'A' && valStr[0] <= 'Z') {
        v = vars[valStr[0] - 'A'];
      } else {
        v = valStr.toFloat();
      }
      vars[varNome - 'A'] = v;
      pc++; continue;
    }

    // GOTO - goto outralinha  ou  goto 70 (antigo)
    if (cmd.startsWith("GOTO")) {
      String alvo = cmd.substring(4); alvo.trim();
      int destino = acharRotulo(alvo);
      if (destino >= 0) { pc = destino + 1; continue; }
      // Compatibilidade: se for numero antigo, procura linha com numero
      for (int i = 0; i < linhasCount; i++) {
        if (linhas[i].startsWith(alvo + " ") || linhas[i] == alvo) { pc = i; break; }
      }
      continue;
    }

    // GOSUB - gosub minhafuncao - vai e volta com RETURN
    if (cmd.startsWith("GOSUB")) {
      String alvo = cmd.substring(5); alvo.trim();
      int destino = acharRotulo(alvo);
      if (destino >= 0) {
        if (sp < 20) stack[sp++] = pc + 1;
        pc = destino + 1;
        continue;
      }
      pc++; continue;
    }

    if (cmd == "RETURN") {
      if (sp > 0) pc = stack[--sp]; else pc++;
      continue;
    }

    // IF - if a = 1 then goto fim
    if (cmd.startsWith("IF")) {
      int thenPos = cmd.indexOf("THEN");
      if (thenPos > 0) {
        String cond = cmd.substring(2, thenPos); cond.trim();
        String acao = cmd.substring(thenPos + 4); acao.trim();
        char v = cond[0];
        int eq = cond.indexOf('=');
        float esperado = cond.substring(eq + 1).toFloat();
        bool ok = (vars[v - 'A'] == esperado);
        if (ok && acao.startsWith("GOTO")) {
          String alvo = acao.substring(4); alvo.trim();
          int destino = acharRotulo(alvo);
          if (destino >= 0) { pc = destino + 1; continue; }
        }
      }
      pc++; continue;
    }

    if (cmd == "END" || cmd == "STOP") break;
    pc++;
  }

  saida += "<hr><a href='/'>Voltar</a> | <a href='/adm'>Admin</a></body></html>";
  return saida;
}

// ============ PAGINAS ============
String paginaAdm() {
  return "<html><body style='display:flex;justify-content:center;align-items:center;height:100vh;font-family:sans-serif'>"
    "<div style='width:300px;border:1px solid #000;padding:20px;text-align:center;border-radius:8px'>"
    "<h3>ESP1 - Login</h3>"
    "<input id='u' placeholder='usuario' style='width:100%;padding:8px;margin:5px 0'><br>"
    "<input id='p' type='password' placeholder='senha' style='width:100%;padding:8px;margin:5px 0'><br>"
    "<button onclick='login()' style='padding:10px 30px'>OK</button>"
    "<script>function login(){fetch('/login?u='+document.getElementById('u').value+'&p='+document.getElementById('p').value).then(r=>r.text()).then(t=>{if(t=='OK') location.href='/editor'; else alert('Login errado');})}</script>"
    "</div></body></html>";
}

String paginaEditor() {
  return "<html><body style='font-family:sans-serif;padding:15px'>"
    "<h2>Editor BASIC - ESP1</h2><p id='ip'></p>"
    "<textarea id='code' style='width:100%;height:50vh;font-family:monospace;font-size:15px'></textarea><br><br>"
    "<button onclick='ler()'>LER</button> "
    "<button onclick='gravar()'>GRAVAR</button> "
    "<button onclick='rodar()'>RODAR</button> "
    "<button onclick='clonar()'>CLONAR PARA ESP2</button> "
    "<a href='/config'><button>CONFIG WIFI</button></a><br><br>"
    "<div id='out' style='border:1px solid #ccc;padding:10px;min-height:80px'></div>"
    "<script>"
    "fetch('/meuip').then(r=>r.text()).then(t=>document.getElementById('ip').innerText='Meu IP: '+t+' | Acesse tambem por http://esp1.local');"
    "function ler(){fetch('/ler').then(r=>r.text()).then(t=>document.getElementById('code').value=t)}"
    "function gravar(){fetch('/salvar',{method:'POST',body:document.getElementById('code').value}).then(()=>alert('Gravado!'))}"
    "function rodar(){fetch('/rodar',{method:'POST',body:document.getElementById('code').value}).then(r=>r.text()).then(t=>document.getElementById('out').innerHTML=t)}"
    "function clonar(){fetch('/clone').then(r=>r.text()).then(t=>alert(t))}"
    "ler();"
    "</script></body></html>";
}

String paginaConfigWifi() {
  return "<html><body style='font-family:sans-serif;padding:20px;text-align:center'>"
    "<h2>ESP1 - Configurar WiFi</h2>"
    "<form action='/configWifi' method='GET'>"
    "SSID (nome da rede):<br><input name='ssid' style='padding:8px;width:250px'><br><br>"
    "Senha:<br><input name='pass' type='password' style='padding:8px;width:250px'><br><br>"
    "<button style='padding:10px 30px'>Salvar e Reiniciar</button></form></body></html>";
}

void setup() {
  Serial.begin(115200);
  prefs.begin("esp1", false);
  wifiSSID = prefs.getString("ssid", "");
  wifiPASS = prefs.getString("pass", "");
  basicCode = prefs.getString("basic_code", "");

  // --- DHCP: tenta conectar ---
  WiFi.mode(WIFI_STA);
  bool conectou = false;
  if (wifiSSID != "") {
    WiFi.begin(wifiSSID.c_str(), wifiPASS.c_str());
    unsigned long t0 = millis();
    while (WiFi.status() != WL_CONNECTED && millis() - t0 < 10000) delay(500);
    if (WiFi.status() == WL_CONNECTED) conectou = true;
  }

  if (!conectou) {
    // --- AP: IP 192.168.1.3 ---
    WiFi.mode(WIFI_AP);
    IPAddress apIP(192, 168, 1, 3);
    IPAddress apGW(192, 168, 1, 3);
    IPAddress apMask(255, 255, 255, 0);
    WiFi.softAPConfig(apIP, apGW, apMask);
    WiFi.softAP("ESP1-CONFIG", "");
    Serial.println("Modo AP: http://192.168.1.3");
  } else {
    Serial.println("DHCP IP: " + WiFi.localIP().toString());
  }

  MDNS.begin("esp1");
  MDNS.addService("http", "tcp", 80);

  server.on("/", []() {
    if (basicCode == "") server.send(200, "text/html", "<h1>servidor parado</h1><a href='/adm'>Admin</a> | <a href='/config'>Config WiFi</a>");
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

  server.on("/rodar", HTTP_POST, []() {
    server.send(200, "text/html", executarBasic(server.arg("plain")));
  });

  server.on("/config", []() { server.send(200, "text/html", paginaConfigWifi()); });

  server.on("/configWifi", []() {
    prefs.putString("ssid", server.arg("ssid"));
    prefs.putString("pass", server.arg("pass"));
    server.send(200, "text/html", "<h1>Salvo! Reiniciando... Conecte no WiFi normal e acesse http://esp1.local</h1>");
    delay(1000); ESP.restart();
  });

  server.on("/clone", []() {
    WiFiClient client;
    HTTPClient http;
    http.begin(client, "http://esp2.local/receberBasic");
    http.addHeader("Content-Type", "text/plain");
    int code = http.POST(basicCode);
    http.end();
    if (code == 200) server.send(200, "text/plain", "Clonado para ESP2 com sucesso!");
    else server.send(200, "text/plain", "Falha ao clonar ESP2. Ele esta ligado e na mesma rede? Cod: " + String(code));
  });

  server.on("/receberBasic", HTTP_POST, []() {
    basicCode = server.arg("plain");
    prefs.putString("basic_code", basicCode);
    server.send(200, "text/plain", "OK");
  });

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