#include <Arduino.h>
#include <WiFi.h>
#include <ESPAsyncWebServer.h>
#include <ArduinoOTA.h>
#include <DHT.h>
#include <esp_task_wdt.h>
#include <mutex>

#include "secrets.h"   // WIFI_SSID e WIFI_SENHA
#include "config.h"    // pinos, limites, filtro e calibracao
#include "registro.h"  // relogio e arquivos CSV diarios
#include "pagina.h"    // HTML do dashboard

const int TAM_HIST = 120;  // 120 leituras x 5 s = 10 min

DHT dht(DHTPIN, DHTTYPE);

// Servidor assincrono: atende varias conexoes ao mesmo tempo em uma tarefa
// propria, sem bloquear o loop. (O WebServer comum atendia uma por vez e
// travava 5 s em cada conexao ociosa aberta pelo navegador.)
AsyncWebServer servidor(80);  // porta 80 = padrao HTTP

// JSON de /dados, montado no loop e lido pela tarefa do servidor.
// A trava impede ler o texto enquanto ele esta sendo trocado.
std::mutex travaDados;
String jsonDados = "{\"ok\":false}";

unsigned long ultimaLeitura = 0;
unsigned long proximaLeituraMs = INTERVALO_MS;

// Ultima leitura valida (ja filtrada e calibrada)
float tempAtual = NAN;
float umidAtual = NAN;

// Qualidade da leitura atual, mostrada no dashboard:
// "ok", "fora_faixa", "condensacao", "erro_sensor" ou "sem_dados"
const char* qualidade = "sem_dados";
int falhasSeguidas = 0;

// Janela das ultimas leituras para o filtro de mediana
float janelaTemp[JANELA_MEDIANA];
float janelaUmid[JANELA_MEDIANA];
int janelaQtd = 0;
int janelaPos = 0;

// Historico circular: quando enche, sobrescreve a leitura mais antiga
unsigned long histTempo[TAM_HIST];
float histTemp[TAM_HIST];
float histUmid[TAM_HIST];
int histInicio = 0;
int histQtd = 0;

void guardarNoHistorico(unsigned long s, float t, float u) {
  int pos = (histInicio + histQtd) % TAM_HIST;
  histTempo[pos] = s;
  histTemp[pos] = t;
  histUmid[pos] = u;
  if (histQtd < TAM_HIST) histQtd++;
  else histInicio = (histInicio + 1) % TAM_HIST;
}

// Mediana: ordena uma copia e pega o valor do meio.
// Ignora leituras isoladas absurdas, ao contrario da media.
float mediana(const float* valores, int n) {
  float copia[JANELA_MEDIANA];
  for (int i = 0; i < n; i++) copia[i] = valores[i];
  for (int i = 1; i < n; i++) {  // insertion sort: n e pequeno
    float v = copia[i];
    int j = i - 1;
    while (j >= 0 && copia[j] > v) { copia[j + 1] = copia[j]; j--; }
    copia[j + 1] = v;
  }
  return copia[n / 2];
}

void lerSensor() {
  float umidLida = dht.readHumidity();
  float tempLida = dht.readTemperature();

  // 1. Falha de comunicacao: tenta de novo mais cedo
  if (isnan(umidLida) || isnan(tempLida)) {
    falhasSeguidas++;
    Serial.print("# erro de leitura (");
    Serial.print(falhasSeguidas);
    Serial.println(" seguidas)");
    if (falhasSeguidas >= FALHAS_PARA_ERRO) qualidade = "erro_sensor";
    proximaLeituraMs = REPETIR_FALHA_MS;
    return;
  }
  falhasSeguidas = 0;
  proximaLeituraMs = INTERVALO_MS;

  // 2. Valores fisicamente impossiveis = lixo de comunicacao, descarta
  if (tempLida < -40 || tempLida > 80 || umidLida < 0 || umidLida > 100) {
    Serial.println("# leitura impossivel descartada");
    return;
  }

  // 3. Calibracao linear (config.h)
  float tempCal = tempLida * TEMP_GANHO + TEMP_OFFSET;
  float umidCal = umidLida * UMID_GANHO + UMID_OFFSET;
  umidCal = constrain(umidCal, 0.0, 100.0);

  // 4. Filtro de mediana sobre as ultimas leituras
  janelaTemp[janelaPos] = tempCal;
  janelaUmid[janelaPos] = umidCal;
  janelaPos = (janelaPos + 1) % JANELA_MEDIANA;
  if (janelaQtd < JANELA_MEDIANA) janelaQtd++;

  float temperatura = mediana(janelaTemp, janelaQtd);
  float umidade = mediana(janelaUmid, janelaQtd);

  // 5. Qualidade: confere a faixa do sensor com o valor lido (antes da calibracao)
  if (umidLida >= UMID_CONDENSACAO) {
    qualidade = "condensacao";
  } else if (tempLida < TEMP_MIN_SENSOR || tempLida > TEMP_MAX_SENSOR ||
             umidLida < UMID_MIN_SENSOR || umidLida > UMID_MAX_SENSOR) {
    qualidade = "fora_faixa";
  } else {
    qualidade = "ok";
  }

  tempAtual = temperatura;
  umidAtual = umidade;
  unsigned long s = millis() / 1000;
  guardarNoHistorico(s, temperatura, umidade);
  acumularLeitura(temperatura, umidade, qualidade);

  // CSV: tempo, valor final, valor bruto do sensor, qualidade
  Serial.print(s);
  Serial.print(",");
  Serial.print(temperatura, 1);
  Serial.print(",");
  Serial.print(umidade, 1);
  Serial.print(",");
  Serial.print(tempLida, 1);
  Serial.print(",");
  Serial.print(umidLida, 1);
  Serial.print(",");
  Serial.print(qualidade);
  Serial.print("  # wifi ");
  Serial.print(WiFi.status() == WL_CONNECTED ? "ok " : "FORA ");
  Serial.print(WiFi.RSSI());
  Serial.println(" dBm");
}

// Monta o JSON de GET /dados: leitura atual + historico de 10 min
// Formato: {"ok":true,"q":"ok","t":30.4,"u":59.0,"s":120,"hist":[[s,t,u],...]}
void atualizarJsonDados() {
  String json = "{\"ok\":";
  json += isnan(tempAtual) ? "false" : "true";
  json += ",\"q\":\"" + String(qualidade) + "\"";
  json += ",\"hora\":\"" + horaAtual() + "\"";
  json += ",\"t\":" + String(isnan(tempAtual) ? 0 : tempAtual, 1);
  json += ",\"u\":" + String(isnan(umidAtual) ? 0 : umidAtual, 1);
  json += ",\"s\":" + String(millis() / 1000);
  json += ",\"hist\":[";
  for (int i = 0; i < histQtd; i++) {
    int pos = (histInicio + i) % TAM_HIST;
    if (i > 0) json += ",";
    json += "[" + String(histTempo[pos]) + "," + String(histTemp[pos], 1) + "," + String(histUmid[pos], 1) + "]";
  }
  json += "]}";

  std::lock_guard<std::mutex> trava(travaDados);
  jsonDados = json;
}

// Mostra o motivo quando o roteador derruba/recusa a conexao.
// Motivos comuns: 2/15/204 = handshake/senha, 201 = rede nao achada, 202 = autenticacao falhou
void aoDesconectar(WiFiEvent_t evento, WiFiEventInfo_t info) {
  Serial.print("\n# Wi-Fi desconectou, motivo ");
  Serial.println(info.wifi_sta_disconnected.reason);
}

void conectarWiFi() {
  Serial.print("# conectando ao Wi-Fi ");
  Serial.print(WIFI_SSID);
  WiFi.onEvent(aoDesconectar, ARDUINO_EVENT_WIFI_STA_DISCONNECTED);
  WiFi.mode(WIFI_STA);
  WiFi.disconnect(true);  // limpa configuracao antiga gravada na flash
  delay(100);
  WiFi.setSleep(false);         // radio sempre ativo: conexao mais estavel
  WiFi.setAutoReconnect(false); // reconexao controlada por verificarWiFi()
  // Potencia do radio no maximo (padrao). Se a placa estiver alimentada pela
  // USB do PC e nao autenticar, reduza: WiFi.setTxPower(WIFI_POWER_15dBm);

  // Tenta ate 5 vezes, 8 s cada
  for (int tentativa = 1; tentativa <= 5 && WiFi.status() != WL_CONNECTED; tentativa++) {
    Serial.print("\n# tentativa ");
    Serial.print(tentativa);
    WiFi.begin(WIFI_SSID, WIFI_SENHA);
    unsigned long inicio = millis();
    while (WiFi.status() != WL_CONNECTED && millis() - inicio < 8000) {
      delay(500);
      Serial.print(".");
    }
  }
  Serial.println();

  if (WiFi.status() == WL_CONNECTED) {
    Serial.print("# conectado! abra no navegador: http://");
    Serial.println(WiFi.localIP());
  } else {
    // Codigos: 1 = rede nao encontrada, 4 = falha (senha errada?), 6 = desconectado
    Serial.print("# falha no Wi-Fi (status ");
    Serial.print(WiFi.status());
    Serial.println("): confira nome/senha e se a rede e 2.4 GHz");

    Serial.println("# redes que o ESP32 enxerga:");
    int n = WiFi.scanNetworks();
    for (int i = 0; i < n; i++) {
      Serial.print("#   ");
      Serial.print(WiFi.SSID(i));
      Serial.print("  sinal ");
      Serial.print(WiFi.RSSI(i));
      Serial.println(" dBm");
    }
  }
}

// Se o Wi-Fi cair: tenta de novo a cada 60 s (sem insistir demais, para o
// roteador nao bloquear a placa) e reinicia o ESP32 apos 10 min sem rede.
const unsigned long ESPERA_RECONEXAO_MS = 60000;
const unsigned long LIMITE_SEM_REDE_MS  = 600000;
unsigned long ultimaTentativa = 0;
unsigned long semRedeDesde = 0;

void verificarWiFi() {
  if (WiFi.status() == WL_CONNECTED) {
    semRedeDesde = 0;
    return;
  }
  if (semRedeDesde == 0) semRedeDesde = millis();

  if (millis() - semRedeDesde > LIMITE_SEM_REDE_MS) {
    Serial.println("# 10 min sem Wi-Fi, reiniciando o ESP32...");
    ESP.restart();
  }
  if (millis() - ultimaTentativa > ESPERA_RECONEXAO_MS) {
    ultimaTentativa = millis();
    Serial.println("# Wi-Fi fora, tentando reconectar...");
    WiFi.disconnect();
    WiFi.begin(WIFI_SSID, WIFI_SENHA);
  }
}

void setup() {
  Serial.begin(115200);
  dht.begin();
  conectarWiFi();

  // OTA: permite gravar codigo novo pelo Wi-Fi, protegido por senha.
  // Tambem publica o nome "ambiente.local" na rede (mDNS).
  ArduinoOTA.setHostname("ambiente");
  ArduinoOTA.setPassword(OTA_SENHA);
  ArduinoOTA.onStart([]() { Serial.println("# OTA: recebendo codigo novo..."); });
  ArduinoOTA.onProgress([](unsigned int, unsigned int) { esp_task_wdt_reset(); });  // gravacao longa nao dispara o watchdog
  ArduinoOTA.onEnd([]() { Serial.println("# OTA: concluido, reiniciando"); });
  ArduinoOTA.onError([](ota_error_t erro) {
    Serial.print("# OTA: erro ");
    Serial.println(erro);
  });
  ArduinoOTA.begin();
  Serial.println("# ou abra: http://ambiente.local");

  iniciarRegistro();

  atualizarJsonDados();

  servidor.on("/", HTTP_GET, [](AsyncWebServerRequest* req) {
    req->send(200, "text/html", PAGINA_HTML);
  });
  servidor.on("/dados", HTTP_GET, [](AsyncWebServerRequest* req) {
    std::lock_guard<std::mutex> trava(travaDados);
    req->send(200, "application/json", jsonDados);
  });
  servidor.on("/historico", HTTP_GET, rotaHistorico);
  servidor.on("/arquivos", HTTP_GET, rotaArquivos);
  servidor.on("/csv", HTTP_GET, rotaCsv);
  servidor.begin();

  // Watchdog: se o loop travar por WATCHDOG_SEGUNDOS, o ESP32 reinicia sozinho
  esp_task_wdt_init(WATCHDOG_SEGUNDOS, true);
  esp_task_wdt_add(NULL);

  delay(2000); // sensor precisa ~2 s para estabilizar
  Serial.println("tempo_s,temperatura_C,umidade_pct,temp_bruta,umid_bruta,qualidade");
}

void loop() {
  esp_task_wdt_reset();     // avisa o watchdog que o loop esta vivo
  ArduinoOTA.handle();      // atende pedidos de gravacao pelo Wi-Fi
  // (as paginas sao atendidas pelo servidor assincrono, fora do loop)

  if (millis() - ultimaLeitura < proximaLeituraMs) return;
  ultimaLeitura = millis();
  verificarMinuto();  // se o minuto virou, grava a media no arquivo do dia
  lerSensor();
  atualizarJsonDados();

  verificarWiFi();
}
