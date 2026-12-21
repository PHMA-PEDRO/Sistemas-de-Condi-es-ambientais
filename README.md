# Sistemas de Condições Ambientais

Registrador de temperatura e umidade com ESP32 e sensor DHT11, com dashboard web acessível pela rede local.

## Funcionalidades

- Leitura a cada 5 s com filtro de mediana, descarte de valores impossíveis e nova tentativa em caso de falha
- Calibração linear configurável (ganho e offset) para temperatura e umidade
- Dashboard web com valores atuais, mínimo/máximo e gráfico dos últimos 10 minutos
- Avisos de qualidade: fora da faixa do sensor, condensação e falha do sensor
- Reconexão automática do Wi-Fi e reinício após 10 min sem rede
- Atualização do firmware pelo Wi-Fi (OTA), protegida por senha

## Hardware

| Componente | Ligação no ESP32 |
|---|---|
| DHT11 (módulo de 3 pinos) VCC | 3V3 |
| DHT11 DATA | GPIO 4 |
| DHT11 GND | GND |

Alimente o ESP32 por uma fonte de carregador (5 V, 1 A ou mais). Pela porta USB do PC o Wi-Fi pode ficar instável.

## Configuração

1. Instale o VS Code com a extensão PlatformIO.
2. Copie `include/secrets.example.h` para `include/secrets.h` e preencha a rede Wi-Fi (2.4 GHz) e a senha do OTA.
3. Copie `secrets.example.ini` para `secrets.ini` com a mesma senha do OTA.
4. Ajuste pinos, limites e calibração em `include/config.h`, se necessário.

## Gravação

```sh
pio run -e esp32dev -t upload   # pelo cabo USB
pio run -e ota -t upload        # pelo Wi-Fi
```

## Uso

Abra `http://ambiente.local` (ou o IP mostrado no Monitor Serial) em um aparelho na mesma rede.

## Calibração

Veja as instruções em `include/config.h`. Métodos sugeridos sem câmara climática:

- **Temperatura:** ponto de gelo (0 °C, sensor em saco plástico fechado) e comparação com termômetro de referência no ambiente.
- **Umidade:** soluções salinas saturadas em recipiente fechado: NaCl ≈ 75,3 % e MgCl₂ ≈ 33 % a 25 °C (Greenspan, NIST 1977).
