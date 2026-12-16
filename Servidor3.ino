// servidor com interpretador BASIC

#include <WiFi.h>
#include <WebServer.h>

const char* ssid = "Sala de Projetos";
const char* password = "saladeprojetos";

WebServer server(80);

// Variáveis globais de A a Z
float vars[26];

struct LoopFrame {
  int varIndex;
  float endVal;
  float stepVal;
  int startLine;
};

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

String runBasic(String code) {
  for (int i = 0; i < 26; i++) vars[i] = 0;

  const int MAX_LINES = 100;
  String lines[MAX_LINES];
  int lineCount = 0;

  int start = 0;
  while (start < code.length() && lineCount < MAX_LINES) {
    int end = code.indexOf('\n', start);
    if (end == -1) end = code.length();
    String line = code.substring(start, end);
    line.trim();
    if (line.length() > 0) {
      lines[lineCount++] = line;
    }
    start = end + 1;
  }

  LoopFrame stack[10];
  int sp = -1;
  String output = "";
  int pc = 0;
  int steps = 0;
  const int MAX_STEPS = 5000;

  while (pc < lineCount) {
    if (++steps > MAX_STEPS) {
      output += "\n[ERRO: Limite de instrucoes atingido]";
      break;
    }

    String line = lines[pc];
    String upperLine = line;
    upperLine.toUpperCase();

    if (upperLine.startsWith("PRINT")) {
      String arg = line.substring(5);
      arg.trim();
      if (arg.startsWith("\"") && arg.endsWith("\"") && arg.length() >= 2) {
        output += arg.substring(1, arg.length() - 1) + "\n";
      } else {
        float res = evalExpr(arg);
        if (res == (int)res) output += String((int)res) + "\n";
        else output += String(res, 2) + "\n";
      }
      pc++;
    }
    else if (upperLine.startsWith("FOR ")) {
      int eqPos = upperLine.indexOf('=');
      int toPos = upperLine.indexOf(" TO ");
      int stepPos = upperLine.indexOf(" STEP ");

      if (eqPos != -1 && toPos != -1 && sp < 9) {
        String varName = upperLine.substring(4, eqPos);
        varName.trim();
        int vIdx = varName.charAt(0) - 'A';

        float startVal = evalExpr(line.substring(eqPos + 1, toPos));
        float endVal = (stepPos != -1) ? evalExpr(line.substring(toPos + 4, stepPos))
                                       : evalExpr(line.substring(toPos + 4));
        float stepVal = (stepPos != -1) ? evalExpr(line.substring(stepPos + 6)) : 1.0;

        if (vIdx >= 0 && vIdx < 26) {
          vars[vIdx] = startVal;
          sp++;
          stack[sp] = {vIdx, endVal, stepVal, pc};
        }
      }
      pc++;
    }
    else if (upperLine.startsWith("NEXT")) {
      if (sp >= 0) {
        int vIdx = stack[sp].varIndex;
        vars[vIdx] += stack[sp].stepVal;

        bool keepLooping = (stack[sp].stepVal >= 0) ? (vars[vIdx] <= stack[sp].endVal)
                                                   : (vars[vIdx] >= stack[sp].endVal);
        if (keepLooping) {
          pc = stack[sp].startLine + 1;
        } else {
          sp--;
          pc++;
        }
      } else {
        output += "\n[ERRO: NEXT sem FOR correspondente]";
        break;
      }
    }
    else if (upperLine.indexOf('=') != -1) {
      String clean = line;
      if (upperLine.startsWith("LET ")) clean = line.substring(4);
      int eqPos = clean.indexOf('=');
      String varName = clean.substring(0, eqPos);
      varName.trim();
      varName.toUpperCase();
      int vIdx = varName.charAt(0) - 'A';
      if (vIdx >= 0 && vIdx < 26) {
        vars[vIdx] = evalExpr(clean.substring(eqPos + 1));
      }
      pc++;
    }
    else {
      output += "\n[ERRO na linha " + String(pc + 1) + ": " + line + "]";
      break;
    }
  }

  return output;
}

// Página HTML armazenada na Flash (PROGMEM)
const char indexHTML[] PROGMEM = R"rawliteral(
<!DOCTYPE html>
<html lang="pt-BR">
<head>
  <meta charset="UTF-8">
  <meta name="viewport" content="width=device-width, initial-scale=1.0">
  <title>ESP32 BASIC IDE</title>
  <style>
    body { font-family: 'Courier New', monospace; background: #1e1e1e; color: #d4d4d4; max-width: 750px; margin: 20px auto; padding: 15px; }
    h2 { color: #4ec9b0; margin-bottom: 10px; }
    .toolbar { margin-bottom: 10px; display: flex; gap: 8px; flex-wrap: wrap; }
    button { background: #333; color: #eee; border: 1px solid #555; padding: 8px 14px; font-size: 14px; cursor: pointer; border-radius: 4px; }
    button:hover { background: #444; }
    .btn-run { background: #0e639c; border-color: #1177bb; font-weight: bold; }
    .btn-run:hover { background: #1177bb; }
    .btn-clear { background: #6e2b2b; border-color: #8f3a3a; }
    .btn-clear:hover { background: #8f3a3a; }
    textarea { width: 100%; height: 220px; background: #252526; color: #ce9178; border: 1px solid #3c3c3c; padding: 12px; font-size: 16px; box-sizing: border-box; border-radius: 4px; resize: vertical; }
    pre { background: #0c0c0c; color: #00ff66; padding: 15px; border: 1px solid #3c3c3c; min-height: 120px; white-space: pre-wrap; font-size: 15px; border-radius: 4px; }
    .hint { font-size: 12px; color: #888; margin-top: 4px; }
  </style>
</head>
<body>
  <h2>ESP32 BASIC Web IDE</h2>
  
  <div class="toolbar">
    <button class="btn-run" onclick="executar()">&#9654; Executar</button>
    <button onclick="carregarExemplo(1)">Ex 1: Contagem</button>
    <button onclick="carregarExemplo(2)">Ex 2: Tabuada</button>
    <button onclick="carregarExemplo(3)">Ex 3: Loop Duplo</button>
    <button class="btn-clear" onclick="limpar()">Limpar Tudo</button>
  </div>

  <textarea id="editor" spellcheck="false">PRINT "Ola, ESP32!"
FOR I = 1 TO 5
  PRINT I * 10
NEXT I
PRINT "Concluido!"</textarea>
  <div class="hint">Dica: Pressione Ctrl + Enter para executar rapidamente.</div>

  <h3>Saida do Console:</h3>
  <pre id="console">Pronto.</pre>

  <script>
    const exemplos = {
      1: 'PRINT "Contagem regressiva:"\nFOR I = 10 TO 1 STEP -1\n  PRINT I\nNEXT I\nPRINT "Fogo!"',
      2: 'PRINT "Tabuada do 8:"\nT = 8\nFOR N = 1 TO 10\n  PRINT N * T\nNEXT N',
      3: 'PRINT "Loops aninhados:"\nFOR A = 1 TO 3\n  FOR B = 1 TO 2\n    PRINT A * 100\n    PRINT B\n  NEXT B\nNEXT A'
    };

    function carregarExemplo(num) {
      document.getElementById('editor').value = exemplos[num];
      document.getElementById('console').textContent = 'Exemplo carregado. Clique em Executar.';
    }

    function limpar() {
      document.getElementById('editor').value = '';
      document.getElementById('console').textContent = '';
    }

    async function executar() {
      const code = document.getElementById('editor').value;
      const consoleEl = document.getElementById('console');
      consoleEl.textContent = 'Executando no ESP32...';

      try {
        const formData = new URLSearchParams();
        formData.append('code', code);

        const response = await fetch('/run', {
          method: 'POST',
          body: formData
        });

        const result = await response.text();
        consoleEl.textContent = result || '(Programa finalizado sem saida)';
      } catch (err) {
        consoleEl.textContent = '[Erro de conexao com o ESP32]';
      }
    }

    document.getElementById('editor').addEventListener('keydown', function(e) {
      if (e.ctrlKey && e.key === 'Enter') {
        executar();
      }
    });
  </script>
</body>
</html>
)rawliteral";

void handleRoot() {
  server.send(200, "text/html", indexHTML);
}

void handleRun() {
  String code = server.hasArg("code") ? server.arg("code") : "";
  String output = runBasic(code);
  server.send(200, "text/plain", output);
}

void setup() {
  Serial.begin(115200);
  WiFi.mode(WIFI_STA);
  WiFi.begin(ssid, password);

  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }

  Serial.print("\nAcesse no navegador: http://");
  Serial.println(WiFi.localIP());

  server.on("/", HTTP_GET, handleRoot);
  server.on("/run", HTTP_POST, handleRun);
  server.begin();
}

void loop() {
  server.handleClient();
}
