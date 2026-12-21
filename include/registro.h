// Registro permanente: relogio pela internet (NTP) e arquivos CSV diarios
// gravados na memoria flash do ESP32 (LittleFS). Sobrevive a quedas de energia.
#pragma once

#include <Arduino.h>
#include <ESPAsyncWebServer.h>

void iniciarRegistro();
bool relogioOk();
String horaAtual();  // ex.: "21/12 19:50", ou "" se o relogio nao sincronizou

// Chamadas a cada leitura do sensor: acumula e, quando o minuto vira,
// grava a media do minuto no arquivo do dia.
void verificarMinuto();
void acumularLeitura(float temperatura, float umidade, const char* qualidade);

// Rotas web (servidor assincrono)
void rotaHistorico(AsyncWebServerRequest* req);  // GET /historico  -> ontem + hoje (CSV)
void rotaArquivos(AsyncWebServerRequest* req);   // GET /arquivos   -> lista de dias (JSON)
void rotaCsv(AsyncWebServerRequest* req);        // GET /csv?d=AAAA-MM-DD -> baixa um dia
