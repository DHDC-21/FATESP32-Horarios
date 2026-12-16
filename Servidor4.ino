// Servidor 4
// Não grava, ou não lê código da eeprom

#include <WiFi.h>
#include <WebServer.h>
#include <Preferences.h>

const char* ssid = "Sala de Projetos";
const char* password = "saladeprojetos";
const char* adminRoute = "/gato123";

WebServer server(80);
Preferences prefs;

#include <vector>
std::vector<float> vars(26, 0.0);
String strVar = "";
String varA_str = "";
String varM_str = "";

struct LoopFrame {
  int varIndex;
  float endVal;
  float stepVal;
  int startLineIdx;
};

struct BasicLine {
  int num;
  String text;
};

const char defaultAdminBasic[] PROGMEM = R"rawliteral(
10 REM PAINEL ADMINISTRATIVO ESCRITO EM BASIC
20 A$ = ARG("acao")
30 IF A$ = "GRAVAR" THEN SAVE "app", ARG("codigo")
40 IF A$ = "GRAVAR" THEN M$ = "Codigo gravado na EEPROM!"
50 IF A$ = "LER" THEN LOAD "app"
60 IF A$ = "LER" THEN M$ = "Codigo carregado da EEPROM!"
70 IF A$ = "" THEN LOAD "app"
80 PRINT "<!DOCTYPE html><html><head><meta charset='UTF-8'><title>ESP32 BASIC Admin</title>"
90 PRINT "<style>body{font-family:monospace;background:#1e1e1e;color:#eee;max-width:750px;margin:30px auto;padding:15px;}"
100 PRINT "textarea{width:100%;height:260px;background:#252526;color:#4ec9b0;border:1px solid #444;padding:10px;font-size:15px;}"
110 PRINT "button{padding:10px 20px;font-size:15px;margin-top:10px;margin-right:10px;cursor:pointer;font-weight:bold;}"
120 PRINT ".msg{color:#00ff66;margin:10px 0;}</style></head><body>"
130 PRINT "<h2>Painel Admin (Gerado em BASIC)</h2>"
140 PRINT "<div class='msg'>" + M$ + "</div>"
150 PRINT "<form method='POST'>"
160 PRINT "<textarea name='codigo'>" + S$ + "</textarea><br>"
170 PRINT "<button type='submit' name='acao' value='LER'>LER EEPROM</button>"
180 PRINT "<button type='submit' name='acao' value='GRAVAR'>GRAVAR EEPROM</button>"
190 PRINT "</form><br><a href='/' style='color:#4ec9b0;'>Testar Acesso Raiz (/)</a></body></html>"
)rawliteral";

float getVal(String token) {
  token.trim();
  if (token.length() == 0) return 0;
  char c = toupper(token.charAt(0));
  if (c >= 'A' && c <= 'Z' && token.length() == 1) {
    return vars[c - 'A'];
  }
  return token.toFloat();
}

float evalExpr(String expr) {
  expr.trim();
  int opPos = -1;
  char op = 0;

  for (int i = 1; i < expr.length(); i++) {
    char c = expr.charAt(i);
    if (c == '+' || c == '-' || c == '*' || c == '/') {
      opPos = i;
      op = c;
      break;
    }
  }

  if (opPos == -1) return getVal(expr);

  float left = getVal(expr.substring(0, opPos));
  float right = getVal(expr.substring(opPos + 1));

  switch (op) {
    case '+': return left + right;
    case '-': return left - right;
    case '*': return left * right;
    case '/': return (right != 0) ? (left / right) : 0;
  }
  return 0;
}

String evalStringExpr(String expr) {
  expr.trim();
  int plusPos = -1;
  bool inQuotes = false;
  for (int i = 0; i < expr.length(); i++) {
    if (expr.charAt(i) == '"') inQuotes = !inQuotes;
    else if (expr.charAt(i) == '+' && !inQuotes) {
      plusPos = i;
      break;
    }
  }

  if (plusPos != -1) {
    return evalStringExpr(expr.substring(0, plusPos)) + evalStringExpr(expr.substring(plusPos + 1));
  }

  if (expr.startsWith("\"") && expr.endsWith("\"") && expr.length() >= 2) {
    return expr.substring(1, expr.length() - 1);
  }
  if (expr == "S$") return strVar;
  if (expr == "A$") return varA_str;
  if (expr == "M$") return varM_str;
  if (expr.startsWith("ARG(\"") && expr.endsWith("\")")) {
    String paramName = expr.substring(5, expr.length() - 2);
    return server.hasArg(paramName) ? server.arg(paramName) : "";
  }
  return "";
}

String executeBasicProgram(String rawCode) {
  for (int i = 0; i < 26; i++) vars[i] = 0;
  strVar = "";
  varA_str = "";
  varM_str = "";

  const int MAX_LINES = 120;
  BasicLine prog[MAX_LINES];
  int count = 0;

  int start = 0;
  while (start < rawCode.length() && count < MAX_LINES) {
    int end = rawCode.indexOf('\n', start);
    if (end == -1) end = rawCode.length();
    String line = rawCode.substring(start, end);
    line.trim();
    if (line.length() > 0 && isDigit(line.charAt(0))) {
      int sp = line.indexOf(' ');
      if (sp != -1) {
        prog[count++] = { line.substring(0, sp).toInt(), line.substring(sp + 1) };
      }
    }
    start = end + 1;
  }

  for (int i = 0; i < count - 1; i++) {
    for (int j = 0; j < count - i - 1; j++) {
      if (prog[j].num > prog[j + 1].num) {
        BasicLine tmp = prog[j];
        prog[j] = prog[j + 1];
        prog[j + 1] = tmp;
      }
    }
  }

  std::vector<LoopFrame> stack(10);
  int sp = -1;
  String webOutput = "";
  int pc = 0;
  int steps = 0;

  while (pc < count) {
    if (++steps > 8000) {
      webOutput += "\n[ERRO: Limite de instrucoes excedido]";
      break;
    }

    String stmt = prog[pc].text;
    stmt.trim();
    String upper = stmt;
    upper.toUpperCase();

    if (upper.startsWith("REM")) {
      pc++;
    }
    else if (upper.startsWith("IF ")) {
      int thenPos = upper.indexOf(" THEN ");
      if (thenPos != -1) {
        String cond = stmt.substring(3, thenPos);
        String action = stmt.substring(thenPos + 6);
        int eqPos = cond.indexOf('=');
        if (eqPos != -1) {
          String leftS = evalStringExpr(cond.substring(0, eqPos));
          String rightS = evalStringExpr(cond.substring(eqPos + 1));
          if (leftS == rightS) {
            prog[pc].text = action;
            continue;
          }
        }
      }
      pc++;
    }
    else if (upper.startsWith("PRINT")) {
      String arg = stmt.substring(5);
      arg.trim();
      if (arg.indexOf('"') != -1 || arg.indexOf('$') != -1) {
        webOutput += evalStringExpr(arg) + "\n";
      } else if (arg.length() > 0) {
        float res = evalExpr(arg);
        if (res == (int)res) webOutput += String((int)res) + "\n";
        else webOutput += String(res, 2) + "\n";
      } else {
        webOutput += "\n";
      }
      pc++;
    }
    else if (upper.startsWith("LOAD ")) {
      String slot = evalStringExpr(stmt.substring(5));
      prefs.begin("basic_sys", true);
      strVar = prefs.getString(slot.c_str(), "");
      prefs.end();
      pc++;
    }
    else if (upper.startsWith("SAVE ")) {
      int commaPos = stmt.indexOf(',');
      if (commaPos != -1) {
        String slot = evalStringExpr(stmt.substring(5, commaPos));
        String content = evalStringExpr(stmt.substring(commaPos + 1));
        prefs.begin("basic_sys", false);
        prefs.putString(slot.c_str(), content);
        prefs.end();
      }
      pc++;
    }
    else if (upper.startsWith("FOR ")) {
      int eqPos = upper.indexOf('=');
      int toPos = upper.indexOf(" TO ");
      int stepPos = upper.indexOf(" STEP ");

      if (eqPos != -1 && toPos != -1 && sp < 9) {
        String varName = upper.substring(4, eqPos);
        varName.trim();
        int vIdx = varName.charAt(0) - 'A';

        float startVal = evalExpr(stmt.substring(eqPos + 1, toPos));
        float endVal = (stepPos != -1) ? evalExpr(stmt.substring(toPos + 4, stepPos))
                                       : evalExpr(stmt.substring(toPos + 4));
        float stepVal = (stepPos != -1) ? evalExpr(stmt.substring(stepPos + 6)) : 1.0;

        if (vIdx >= 0 && vIdx < 26) {
          vars[vIdx] = startVal;
          sp++;
          stack[sp] = {vIdx, endVal, stepVal, pc};
        }
      }
      pc++;
    }
    else if (upper.startsWith("NEXT")) {
      if (sp >= 0) {
        int vIdx = stack[sp].varIndex;
        vars[vIdx] += stack[sp].stepVal;
        bool keep = (stack[sp].stepVal >= 0) ? (vars[vIdx] <= stack[sp].endVal)
                                             : (vars[vIdx] >= stack[sp].endVal);
        if (keep) pc = stack[sp].startLineIdx + 1;
        else { sp--; pc++; }
      } else {
        webOutput += "\n[ERRO: NEXT sem FOR]";
        break;
      }
    }
    else if (upper.indexOf('=') != -1) {
      int eqPos = stmt.indexOf('=');
      String lhs = stmt.substring(0, eqPos);
      lhs.trim();
      String rhs = stmt.substring(eqPos + 1);

      if (lhs == "A$") varA_str = evalStringExpr(rhs);
      else if (lhs == "M$") varM_str = evalStringExpr(rhs);
      else if (lhs == "S$") strVar = evalStringExpr(rhs);
      else {
        String cleanVar = lhs;
        cleanVar.toUpperCase();
        if (cleanVar.startsWith("LET ")) cleanVar = cleanVar.substring(4);
        cleanVar.trim();
        int vIdx = cleanVar.charAt(0) - 'A';
        if (vIdx >= 0 && vIdx < 26) {
          vars[vIdx] = evalExpr(rhs);
        }
      }
      pc++;
    }
    else {
      webOutput += "\n[ERRO linha " + String(prog[pc].num) + ": " + stmt + "]";
      break;
    }
  }

  return webOutput;
}

void handleRoot() {
  prefs.begin("basic_sys", true);
  String appCode = prefs.getString("app", "");
  prefs.end();

  appCode.trim();
  if (appCode.length() == 0) {
    server.send(200, "text/plain; charset=utf-8", "servidor parado");
    return;
  }

  String result = executeBasicProgram(appCode);
  if (result.indexOf("<html") != -1 || result.indexOf("<body") != -1 || result.indexOf("<h") != -1) {
    server.send(200, "text/html; charset=utf-8", result);
  } else {
    server.send(200, "text/plain; charset=utf-8", result);
  }
}

void handleAdmin() {
  prefs.begin("basic_sys", true);
  String adminCode = prefs.getString("admin", "");
  prefs.end();

  String htmlOut = executeBasicProgram(adminCode);
  server.send(200, "text/html; charset=utf-8", htmlOut);
}

void setup() {
  Serial.begin(115200);

  prefs.begin("basic_sys", false);
  if (prefs.getString("admin", "").length() == 0) {
    prefs.putString("admin", FPSTR(defaultAdminBasic));
  }
  prefs.end();

  WiFi.mode(WIFI_STA);
  WiFi.begin(ssid, password);

  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }

  Serial.println("\nConectado!");
  Serial.print("Acesso Raiz:  http://");
  Serial.println(WiFi.localIP());
  Serial.print("Acesso Admin: http://");
  Serial.print(WiFi.localIP());
  Serial.println(adminRoute);

  server.on("/", handleRoot);
  server.on(adminRoute, handleAdmin);
  server.begin();
}

void loop() {
  server.handleClient();
}
