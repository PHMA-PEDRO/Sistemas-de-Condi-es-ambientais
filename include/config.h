// Configuracoes do registrador. Ajuste aqui, sem mexer no main.cpp.
#pragma once

// ---------------- Sensor ----------------
#define DHTPIN  4        // pino ligado ao DATA
#define DHTTYPE DHT11    // modelo do sensor

// Faixa em que o fabricante garante a precisao (datasheet DHT11).
// Fora dela a leitura e marcada como "fora da faixa" no dashboard.
const float TEMP_MIN_SENSOR = 0.0;
const float TEMP_MAX_SENSOR = 50.0;
const float UMID_MIN_SENSOR = 20.0;
const float UMID_MAX_SENSOR = 90.0;

// Acima disso o sensor provavelmente esta com agua condensada.
const float UMID_CONDENSACAO = 90.0;

// ---------------- Leitura ----------------
const unsigned long INTERVALO_MS    = 5000;  // ler a cada 5 s
const unsigned long REPETIR_FALHA_MS = 2000; // apos falha, tentar de novo em 2 s
const int JANELA_MEDIANA = 5;                // mediana das ultimas 5 leituras
const int FALHAS_PARA_ERRO = 5;              // falhas seguidas ate marcar erro

// ---------------- Registro 24/7 ----------------
// Fuso horario no formato POSIX. Brasilia: UTC-3, sem horario de verao.
#define FUSO_HORARIO "<-03>3"
// Um arquivo CSV por dia, com a media de cada minuto (~35 KB/dia).
// Ao passar deste numero de dias, o arquivo mais antigo e apagado.
const int DIAS_GUARDADOS = 30;
// Se a placa travar por mais que isso, o watchdog a reinicia sozinho.
const int WATCHDOG_SEGUNDOS = 60;

// ---------------- Calibracao ----------------
// Correcao linear:  valor_corrigido = valor_lido * GANHO + OFFSET
// Sem calibracao: GANHO = 1.0 e OFFSET = 0.0
//
// Como calcular com 2 pontos (ex.: umidade com sal):
//   ponto A: referencia RA, sensor leu LA  (ex.: MgCl2 -> RA = 33.0)
//   ponto B: referencia RB, sensor leu LB  (ex.: NaCl  -> RB = 75.3)
//   GANHO  = (RB - RA) / (LB - LA)
//   OFFSET = RA - LA * GANHO
//
// Com 1 ponto so (ex.: so o sal de cozinha): GANHO = 1.0 e
//   OFFSET = referencia - leitura   (ex.: 75.3 - 79.0 = -3.7)
const float TEMP_GANHO  = 1.0;
const float TEMP_OFFSET = 0.0;
const float UMID_GANHO  = 1.0;
const float UMID_OFFSET = 0.0;
