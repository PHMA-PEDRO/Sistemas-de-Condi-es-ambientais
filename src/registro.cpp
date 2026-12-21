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

// Estado do envio do historico: o servidor pede pedacos e a funcao abaixo
// vai lendo os arquivos (ontem, depois hoje) conforme o navegador consome.
struct EnvioHistorico {
  time_t dias[2];
  int proximoDia = 0;
  File arquivo;
  char prefixo[12] = "";  // "AAAA-MM-DD "
  String pendente;        // parte da linha que ainda nao coube no buffer
};

// Prepara a proxima linha "AAAA-MM-DD HH:MM,temp,umid,qualidade" em e.pendente.
// Retorna false quando nao ha mais nada.
static bool proximaLinha(EnvioHistorico& e) {
  while (true) {
    if (!e.arquivo) {
      if (e.proximoDia >= 2) return false;
      time_t dia = e.dias[e.proximoDia++];
      e.arquivo = LittleFS.open(caminhoDoDia(dia), FILE_READ);
      if (!e.arquivo) continue;
      struct tm t = horaLocal(dia);
      strftime(e.prefixo, sizeof e.prefixo, "%Y-%m-%d ", &t);
      e.arquivo.readStringUntil('\n');  // pula o cabecalho
      continue;
    }
    if (!e.arquivo.available()) {
      e.arquivo.close();
      continue;
    }
    String linha = e.arquivo.readStringUntil('\n');
    linha.trim();
    if (linha.length() == 0) continue;
    e.pendente = String(e.prefixo) + linha + "\n";
    return true;
  }
}

void rotaHistorico(AsyncWebServerRequest* req) {
  auto envio = std::make_shared<EnvioHistorico>();
  time_t agora = time(nullptr);
  envio->dias[0] = agora - 86400;  // ontem
  envio->dias[1] = agora;          // hoje
  if (!relogioOk()) envio->proximoDia = 2;  // sem relogio: resposta vazia

  AsyncWebServerResponse* resp = req->beginChunkedResponse("text/csv",
    [envio](uint8_t* buffer, size_t maxLen, size_t) -> size_t {
      size_t escritos = 0;
      while (escritos < maxLen) {
        if (envio->pendente.length() == 0 && !proximaLinha(*envio)) break;
        size_t n = std::min(maxLen - escritos, (size_t)envio->pendente.length());
        memcpy(buffer + escritos, envio->pendente.c_str(), n);
        envio->pendente.remove(0, n);
        escritos += n;
      }
      return escritos;  // 0 = fim da resposta
    });
  req->send(resp);
}

void rotaArquivos(AsyncWebServerRequest* req) {
  String json = "[";
  std::vector<String> dias = listarDias();
  for (size_t i = 0; i < dias.size(); i++) {
    if (i > 0) json += ",";
    json += "\"" + dias[i] + "\"";
  }
  json += "]";
  req->send(200, "application/json", json);
}

void rotaCsv(AsyncWebServerRequest* req) {
  String dia = req->hasParam("d") ? req->getParam("d")->value() : "";

  // Aceita so o formato AAAA-MM-DD (impede acessar outros arquivos)
  bool valido = dia.length() == 10;
  for (size_t i = 0; valido && i < dia.length(); i++) {
    char c = dia[i];
    valido = (i == 4 || i == 7) ? c == '-' : isDigit(c);
  }
  if (!valido) {
    req->send(400, "text/plain", "dia invalido");
    return;
  }

  String caminho = String(PASTA) + "/" + dia + ".csv";
  if (!LittleFS.exists(caminho)) {
    req->send(404, "text/plain", "dia sem registro");
    return;
  }
  AsyncWebServerResponse* resp = req->beginResponse(LittleFS, caminho, "text/csv");
  resp->addHeader("Content-Disposition", "attachment; filename=quarto_" + dia + ".csv");
  req->send(resp);
}
