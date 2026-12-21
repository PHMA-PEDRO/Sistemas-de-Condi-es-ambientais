#include "registro.h"

#include <LittleFS.h>
#include <time.h>
#include <vector>
#include <algorithm>

#include "config.h"

static const char* PASTA = "/dados";

// Acumulo das leituras do minuto atual
static float somaTemp = 0;
static float somaUmid = 0;
static int qtdLeituras = 0;
static const char* qualidadeMinuto = "ok";
static int minutoAtual = -1;

bool relogioOk() {
  return time(nullptr) > 1700000000;  // antes disso o relogio ainda nao sincronizou
}

static struct tm horaLocal(time_t quando) {
  struct tm t;
  localtime_r(&quando, &t);
  return t;
}

// "/dados/2026-12-21.csv"
static String caminhoDoDia(time_t quando) {
  struct tm t = horaLocal(quando);
  char buf[32];
  strftime(buf, sizeof buf, "/dados/%Y-%m-%d.csv", &t);
  return String(buf);
}

String horaAtual() {
  if (!relogioOk()) return "";
  struct tm t = horaLocal(time(nullptr));
  char buf[16];
  strftime(buf, sizeof buf, "%d/%m %H:%M", &t);
  return String(buf);
}

// Lista os arquivos de dias em ordem (mais antigo primeiro)
static std::vector<String> listarDias() {
  std::vector<String> dias;
  File pasta = LittleFS.open(PASTA);
  if (!pasta) return dias;
  for (File f = pasta.openNextFile(); f; f = pasta.openNextFile()) {
    String nome = f.name();  // "2026-12-21.csv"
    if (nome.endsWith(".csv")) dias.push_back(nome.substring(0, 10));
  }
  std::sort(dias.begin(), dias.end());
  return dias;
}

// Apaga os dias mais antigos se passar do limite ou se faltar espaco
static void apagarAntigos() {
  std::vector<String> dias = listarDias();
  size_t i = 0;
  while (i < dias.size() &&
         (dias.size() - i > (size_t)DIAS_GUARDADOS ||
          LittleFS.totalBytes() - LittleFS.usedBytes() < 50000)) {
    String caminho = String(PASTA) + "/" + dias[i] + ".csv";
    LittleFS.remove(caminho);
    Serial.println("# registro antigo apagado: " + caminho);
    i++;
  }
}

static void gravarMinuto(time_t quando, float temp, float umid, const char* qualidade) {
  String caminho = caminhoDoDia(quando);
  bool novo = !LittleFS.exists(caminho);

  File f = LittleFS.open(caminho, FILE_APPEND);
  if (!f) {
    Serial.println("# erro ao gravar registro");
    return;
  }
  if (novo) f.println("hora,temperatura_C,umidade_pct,qualidade");

  struct tm t = horaLocal(quando);
  char linha[48];
  snprintf(linha, sizeof linha, "%02d:%02d,%.1f,%.1f,%s", t.tm_hour, t.tm_min, temp, umid, qualidade);
  f.println(linha);
  f.close();

  if (novo) apagarAntigos();  // um dia novo comecou: confere o limite
}

void iniciarRegistro() {
  // true = formata na primeira vez (memoria vazia)
  if (!LittleFS.begin(true)) {
    Serial.println("# erro ao montar a memoria de registro");
    return;
  }
  if (!LittleFS.exists(PASTA)) LittleFS.mkdir(PASTA);

  // Relogio pela internet; o ESP32 ressincroniza sozinho de tempos em tempos
  configTzTime(FUSO_HORARIO, "a.st1.ntp.br", "pool.ntp.org");

  Serial.printf("# registro: %u de %u KB usados, %u dias guardados\n",
                (unsigned)(LittleFS.usedBytes() / 1024),
                (unsigned)(LittleFS.totalBytes() / 1024),
                (unsigned)listarDias().size());
}

void verificarMinuto() {
  if (!relogioOk()) return;  // sem hora certa nao da para registrar

  time_t agora = time(nullptr);
  int minuto = horaLocal(agora).tm_min;

  if (minutoAtual == -1) {  // primeira vez com relogio ok: descarta o que veio antes
    minutoAtual = minuto;
    somaTemp = 0;
    somaUmid = 0;
    qtdLeituras = 0;
    qualidadeMinuto = "ok";
    return;
  }
  if (minuto == minutoAtual) return;

  // O minuto virou: grava a media do minuto que terminou
  minutoAtual = minuto;
  if (qtdLeituras > 0) {
    gravarMinuto(agora, somaTemp / qtdLeituras, somaUmid / qtdLeituras, qualidadeMinuto);
  }
  somaTemp = 0;
  somaUmid = 0;
  qtdLeituras = 0;
  qualidadeMinuto = "ok";
}

void acumularLeitura(float temperatura, float umidade, const char* qualidade) {
  somaTemp += temperatura;
  somaUmid += umidade;
  qtdLeituras++;
  // Se alguma leitura do minuto nao foi "ok", o minuto inteiro fica marcado
  if (strcmp(qualidade, "ok") != 0) qualidadeMinuto = qualidade;
}

// Limite para enviar o historico: um navegador lento ou travado nao pode
// prender o ESP32 (pararia as leituras e acionaria o watchdog).
static const unsigned long LIMITE_ENVIO_MS = 15000;

static bool envioPodeContinuar(WebServer& servidor, unsigned long inicio) {
  return servidor.client().connected() && millis() - inicio < LIMITE_ENVIO_MS;
}

// Envia um dia como linhas "AAAA-MM-DD HH:MM,temp,umid,qualidade".
// Retorna false se o envio foi interrompido.
static bool enviarDia(WebServer& servidor, time_t quando, unsigned long inicio) {
  File f = LittleFS.open(caminhoDoDia(quando), FILE_READ);
  if (!f) return true;

  struct tm t = horaLocal(quando);
  char data[12];
  strftime(data, sizeof data, "%Y-%m-%d ", &t);

  f.readStringUntil('\n');  // pula o cabecalho
  String bloco;
  while (f.available()) {
    String linha = f.readStringUntil('\n');
    linha.trim();
    if (linha.length() == 0) continue;
    bloco += data + linha + "\n";
    if (bloco.length() > 1024) {  // envia em blocos para economizar memoria
      if (!envioPodeContinuar(servidor, inicio)) {
        f.close();
        return false;
      }
      servidor.sendContent(bloco);
      bloco = "";
    }
  }
  f.close();
  if (bloco.length() > 0) {
    if (!envioPodeContinuar(servidor, inicio)) return false;
    servidor.sendContent(bloco);
  }
  return true;
}

void rotaHistorico(WebServer& servidor) {
  unsigned long inicio = millis();
  servidor.setContentLength(CONTENT_LENGTH_UNKNOWN);
  servidor.send(200, "text/csv", "");
  if (relogioOk()) {
    time_t agora = time(nullptr);
    bool ok = enviarDia(servidor, agora - 86400, inicio) &&  // ontem
              enviarDia(servidor, agora, inicio);            // hoje
    if (!ok) {
      Serial.println("# envio do historico interrompido (cliente lento)");
      servidor.client().stop();
      return;
    }
  }
  servidor.sendContent("");  // fim da resposta
}

void rotaArquivos(WebServer& servidor) {
  String json = "[";
  std::vector<String> dias = listarDias();
  for (size_t i = 0; i < dias.size(); i++) {
    if (i > 0) json += ",";
    json += "\"" + dias[i] + "\"";
  }
  json += "]";
  servidor.send(200, "application/json", json);
}

void rotaCsv(WebServer& servidor) {
  String dia = servidor.arg("d");

  // Aceita so o formato AAAA-MM-DD (impede acessar outros arquivos)
  bool valido = dia.length() == 10;
  for (size_t i = 0; valido && i < dia.length(); i++) {
    char c = dia[i];
    valido = (i == 4 || i == 7) ? c == '-' : isDigit(c);
  }
  if (!valido) {
    servidor.send(400, "text/plain", "dia invalido");
    return;
  }

  File f = LittleFS.open(String(PASTA) + "/" + dia + ".csv", FILE_READ);
  if (!f) {
    servidor.send(404, "text/plain", "dia sem registro");
    return;
  }
  servidor.sendHeader("Content-Disposition", "attachment; filename=quarto_" + dia + ".csv");
  servidor.streamFile(f, "text/csv");
  f.close();
}
