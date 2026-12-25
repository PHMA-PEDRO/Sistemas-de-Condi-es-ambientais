# Estação de temperatura e umidade com ESP32

Projeto pessoal que monitora o meu quarto 24 horas por dia. Um ESP32 lê o sensor DHT11, guarda o histórico na própria placa e mostra tudo em um painel web, acessível pelo celular ou computador na rede de casa.

![Painel com temperatura, umidade e os gráficos dos últimos 10 minutos e das últimas 24 horas](docs/painel.png)

*Painel em uso, com a placa ligada há mais de 31 horas e as últimas 24 horas registradas.*

## O que ele faz

- **Mede a cada 5 segundos**, com filtro de mediana e descarte de valores impossíveis
- **Mostra no painel** os valores atuais, o mínimo e o máximo, e os gráficos de 10 minutos e de 24 horas
- **Guarda até 30 dias** de histórico, com um arquivo CSV por dia e a média de cada minuto
- **Avisa sobre a qualidade da medição:** fora da faixa do sensor, condensação ou falha
- **Se recupera sozinho:** reconecta o Wi-Fi e reinicia se a placa travar ou ficar 10 minutos sem rede
- **Atualiza o programa pelo Wi-Fi** (OTA), com senha
- **Aceita calibração** de temperatura e umidade (ganho e offset)

## Tecnologias

C++ · ESP32 · PlatformIO · ESPAsyncWebServer · LittleFS · NTP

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
