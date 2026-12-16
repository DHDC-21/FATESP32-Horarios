#include <WiFi.h>
#include <WebServer.h>
#include <Preferences.h>
#include <vector>

const char* ssid = "Sala de Projetos";
const char* password = "saladeprojetos";
const char* adminRoute = "/gato123";

WebServer server(80);
Preferences prefs;

// 26 variáveis (A-Z) + Parâmetros (P1, P2, P3, R) + Memória Virtual (4096 floats para PEEK/POKE)
std::vector<float> vars(26, 0.0);
float param1 = 0, param2 = 0, param3 = 0, retVal = 0;
String paramStr = "";
std::vector<float> vram(4096, 0.0);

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

struct CustomCmd {
  String name;
  String bodyCode;
};

std::vector<CustomCmd> customCommands;

// Declaração antecipada para permitir comandos DEF chamarem outros comandos DEF
String executeBasicProgram(String rawCode, bool isSubroutine = false);

float getVal(String token) {
  token.trim();
  if (token.length() == 0) return 0;
  String up = token;
  up.toUpperCase();

  if (up == "P1") return param1;
  if (up == "P2") return param2;
  if (up == "P3") return param3;
  if (up == "R")  return retVal;

  // Função PEEK(endereco) para ler a memória virtual
  if (up.startsWith("PEEK(") && up.endsWith(")")) {
    int addr = (int)getVal(token.substring(5, token.length() - 1));
    if (addr >= 0 && addr < 4096) return vram[addr];
    return 0;
  }

  // Função PINREAD(pino) para ler entradas digitais do ESP32
  if (up.startsWith("PINREAD(") && up.endsWith(")")) {
    int pin = (int)getVal(token.substring(8, token.length() - 1));
    pinMode(pin, INPUT);
    return digitalRead(pin);
  }

  char c = up.charAt(0);
  if (c >= 'A' && c <= 'Z' && up.length() == 1) {
    return vars[c - 'A'];
  }
  return token.toFloat();
}

float evalExpr(String expr) {
  expr.trim();
  int opPos = -1;
  char op = 0;
  int parenDepth = 0;

  for (int i = 1; i < expr.length(); i++) {
    char c = expr.charAt(i);
    if (c == '(') parenDepth++;
    else if (c == ')') parenDepth--;
    else if (parenDepth == 0 && (c == '+' || c == '-' || c == '*' || c == '/')) {
      opPos = i;
      op = c;
      break;
    }
  }

  if (opPos == -1) return getVal(expr);

  float left = evalExpr(expr.substring(0, opPos));
  float right = evalExpr(expr.substring(opPos + 1));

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
  if (expr == "L$") return varM_str;
  if (expr == "A$") return varA_str;
  if (expr == "P$") return paramStr;
  if (expr.startsWith("ARG(\"") && expr.endsWith("\")")) {
    String paramName = expr.substring(5, expr.length() - 2);
    return server.hasArg(paramName) ? server.arg(paramName) : "";
  }
  return "";
}
// Registra todos os comandos DEF escritos na biblioteca BASIC ("libs")
void loadCustomCommands(String libCode) {
  customCommands.clear();
  int start = 0;
  bool insideDef = false;
  String currentName = "";
  String currentBody = "";

  while (start < libCode.length()) {
    int end = libCode.indexOf('\n', start);
    if (end == -1) end = libCode.length();
    String line = libCode.substring(start, end);
    line.trim();

    // Remove número de linha se houver
    String stmt = line;
    if (stmt.length() > 0 && isDigit(stmt.charAt(0))) {
      int sp = stmt.indexOf(' ');
      if (sp != -1) stmt = stmt.substring(sp + 1);
    }
    stmt.trim();
    String up = stmt;
    up.toUpperCase();

    if (up.startsWith("DEF ")) {
      insideDef = true;
      currentName = up.substring(4);
      currentName.trim();
      currentBody = "";
    } else if (up == "ENDDEF" && insideDef) {
      insideDef = false;
      customCommands.push_back({currentName, currentBody});
    } else if (insideDef) {
      currentBody += line + "\n";
    }
    start = end + 1;
  }
}

String executeBasicProgram(String rawCode, bool isSubroutine) {
  if (!isSubroutine) {
    for (int i = 0; i < 26; i++) vars[i] = 0;
    strVar = "";
    varA_str = "";
    varM_str = "";
  }

  std::vector<BasicLine> prog;
  int start = 0;
  while (start < rawCode.length()) {
    int end = rawCode.indexOf('\n', start);
    if (end == -1) end = rawCode.length();
    String line = rawCode.substring(start, end);
    line.trim();
    if (line.length() > 0 && isDigit(line.charAt(0))) {
      int sp = line.indexOf(' ');
      if (sp != -1) {
        prog.push_back({ line.substring(0, sp).toInt(), line.substring(sp + 1) });
      }
    }
    start = end + 1;
  }

  for (int i = 0; i < (int)prog.size() - 1; i++) {
    for (int j = 0; j < (int)prog.size() - i - 1; j++) {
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

  while (pc < (int)prog.size()) {
    if (++steps > 8000) {
      webOutput += "\n[ERRO: Limite de instrucoes]";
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
          String lRaw = cond.substring(0, eqPos); lRaw.trim();
          String rRaw = cond.substring(eqPos + 1); rRaw.trim();
          bool match = false;
          if (lRaw.indexOf('"') != -1 || lRaw.indexOf('$') != -1) {
            match = (evalStringExpr(lRaw) == evalStringExpr(rRaw));
          } else {
            match = (evalExpr(lRaw) == evalExpr(rRaw));
          }
          if (match) {
            prog[pc].text = action;
            continue;
          }
        }
      }
      pc++;
    }
    else if (upper.startsWith("GOTO ")) {
      int target = (int)evalExpr(stmt.substring(5));
      for (int i = 0; i < (int)prog.size(); i++) {
        if (prog[i].num == target) { pc = i; break; }
      }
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
    // POKE endereco, valor -> grava na memória virtual (permite criar arrays/estruturas em BASIC)
    else if (upper.startsWith("POKE ")) {
      int comma = stmt.indexOf(',');
      if (comma != -1) {
        int addr = (int)evalExpr(stmt.substring(5, comma));
        float val = evalExpr(stmt.substring(comma + 1));
        if (addr >= 0 && addr < 4096) vram[addr] = val;
      }
      pc++;
    }
    // PINWRITE pino, estado -> controla hardware do ESP32
    else if (upper.startsWith("PINWRITE ")) {
      int comma = stmt.indexOf(',');
      if (comma != -1) {
        int pin = (int)evalExpr(stmt.substring(9, comma));
        int val = (int)evalExpr(stmt.substring(comma + 1));
        pinMode(pin, OUTPUT);
        digitalWrite(pin, val ? HIGH : LOW);
      }
      pc++;
    }
    else if (upper.startsWith("DELAY ")) {
      delay((int)evalExpr(stmt.substring(6)));
      pc++;
    }
    else if (upper.startsWith("LOAD ")) {
      String slot = evalStringExpr(stmt.substring(5));
      prefs.begin("basic_sys", true);
      if (slot == "libs") varM_str = prefs.getString("libs", "");
      else strVar = prefs.getString(slot.c_str(), "");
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
        if (slot == "libs") loadCustomCommands(content);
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
      String lhs = stmt.substring(0, eqPos); lhs.trim();
      String rhs = stmt.substring(eqPos + 1);
      String lhsUp = lhs; lhsUp.toUpperCase();

      if (lhsUp == "A$") varA_str = evalStringExpr(rhs);
      else if (lhsUp == "L$") varM_str = evalStringExpr(rhs);
      else if (lhsUp == "S$") strVar = evalStringExpr(rhs);
      else if (lhsUp == "P$") paramStr = evalStringExpr(rhs);
      else if (lhsUp == "P1") param1 = evalExpr(rhs);
      else if (lhsUp == "P2") param2 = evalExpr(rhs);
      else if (lhsUp == "P3") param3 = evalExpr(rhs);
      else if (lhsUp == "R")  retVal = evalExpr(rhs);
      else {
        if (lhsUp.startsWith("LET ")) lhsUp = lhsUp.substring(4);
        lhsUp.trim();
        int vIdx = lhsUp.charAt(0) - 'A';
        if (vIdx >= 0 && vIdx < 26) vars[vIdx] = evalExpr(rhs);
      }
      pc++;
    }
    else {
      // Verifica se a palavra corresponde a algum comando novo criado pelo usuário via DEF
      int spPos = stmt.indexOf(' ');
      String cmdWord = (spPos == -1) ? upper : upper.substring(0, spPos);
      String argsStr = (spPos == -1) ? "" : stmt.substring(spPos + 1);
      argsStr.trim();

      bool foundCustom = false;
      for (size_t i = 0; i < customCommands.size(); i++) {
        if (customCommands[i].name == cmdWord) {
          foundCustom = true;
          // Extrai até 3 parâmetros separados por vírgula (P1, P2, P3) ou texto (P$)
          param1 = 0; param2 = 0; param3 = 0; paramStr = "";
          if (argsStr.length() > 0) {
            if (argsStr.startsWith("\"")) {
              paramStr = evalStringExpr(argsStr);
            } else {
              int c1 = argsStr.indexOf(',');
              if (c1 == -1) {
                param1 = evalExpr(argsStr);
              } else {
                param1 = evalExpr(argsStr.substring(0, c1));
                String rest = argsStr.substring(c1 + 1);
                int c2 = rest.indexOf(',');
                if (c2 == -1) {
                  param2 = evalExpr(rest);
                } else {
                  param2 = evalExpr(rest.substring(0, c2));
                  param3 = evalExpr(rest.substring(c2 + 1));
                }
              }
            }
          }
          webOutput += executeBasicProgram(customCommands[i].bodyCode, true);
          break;
        }
      }

      if (!foundCustom) {
        webOutput += "\n[ERRO linha " + String(prog[pc].num) + ": Comando desconhecido '" + cmdWord + "']";
        break;
      }
      pc++;
    }
  }
  return webOutput;
}
const char defaultAdminBasic[] PROGMEM = R"rawliteral(
10 A$ = ARG("acao")
20 IF A$ = "GRAVAR" THEN SAVE "app", ARG("codigo")
30 IF A$ = "GRAVAR" THEN SAVE "libs", ARG("libs")
40 LOAD "app"
50 LOAD "libs"
60 PRINT "<!DOCTYPE html><html><head><meta charset='UTF-8'><title>ESP32 BASIC Extensivel</title>"
70 PRINT "<style>body{font-family:monospace;background:#1e1e1e;color:#eee;max-width:800px;margin:20px auto;padding:15px;}"
80 PRINT "textarea{width:100%;height:190px;background:#252526;color:#4ec9b0;border:1px solid #444;padding:10px;font-size:14px;margin-bottom:10px;}"
90 PRINT "button{padding:10px 20px;font-size:15px;cursor:pointer;font-weight:bold;background:#0e639c;color:#fff;border:none;}"
100 PRINT "h3{color:#ce9178;margin-bottom:5px;}</style></head><body>"
110 PRINT "<h2>ESP32 BASIC Meta-Linguagem</h2>"
120 PRINT "<form method='POST'>"
130 PRINT "<h3>1. Novos Comandos em BASIC (Use DEF NOME ... ENDDEF):</h3>"
140 PRINT "<textarea name='libs'>" + L$ + "</textarea>"
150 PRINT "<h3>2. Programa Principal (Acesso Raiz /):</h3>"
160 PRINT "<textarea name='codigo'>" + S$ + "</textarea><br>"
170 PRINT "<button type='submit' name='acao' value='GRAVAR'>GRAVAR TUDO NA EEPROM</button>"
180 PRINT "</form><br><a href='/' style='color:#00ff66;'>Executar Acesso Raiz (/)</a></body></html>"
)rawliteral";

void handleRoot() {
  prefs.begin("basic_sys", true);
  String appCode = prefs.getString("app", "");
  prefs.end();

  appCode.trim();
  if (appCode.length() == 0) {
    server.send(200, "text/plain; charset=utf-8", "servidor parado");
    return;
  }

  String result = executeBasicProgram(appCode, false);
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

  String htmlOut = executeBasicProgram(adminCode, false);
  server.send(200, "text/html; charset=utf-8", htmlOut);
}

void setup() {
  Serial.begin(115200);

  prefs.begin("basic_sys", false);
  // Atualiza o painel admin para a versão com 2 editores (libs + app)
  prefs.putString("admin", FPSTR(defaultAdminBasic));
  String savedLibs = prefs.getString("libs", "");
  prefs.end();

  // Carrega os comandos personalizados já salvos na EEPROM
  loadCustomCommands(savedLibs);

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
