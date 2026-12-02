# Firmware do Alimentador 3000

Firmware ESP32 (ESP-IDF 5.5.4) que lê os sensores (HC-SR04 e DHT11), envia telemetria para a API e aciona o motor (ponte H) nos horários agendados e nos pedidos do app.

## Configuração

A URL da API e o token do dispositivo não ficam no código. Configure-os no `sdkconfig` local, que não é versionado:

```sh
idf.py menuconfig   # menu "Alimentador 3000"
```

| Opção | O que é |
|---|---|
| `URL base da API` | Ex.: `http://192.168.0.10:8000`, sem barra no final |
| `Token do dispositivo` | Token gerado pela API ao cadastrar o dispositivo |
| `Fuso horário` | Formato POSIX TZ. Padrão `<-03>3` (Brasília) |
| `Altura útil do reservatório (mm)` | Do sensor até o fundo vazio. Padrão 140 (14 cm) |
| `Intervalo entre leituras de telemetria (s)` | Padrão 300 (5 min) |

## Agendamentos

A lógica de quando alimentar fica em `components/schedule/` (spec 007), sem dependência de hardware:

- só dispara depois que o relógio sincronizou com o NTP;
- dispara do horário marcado até 2 minutos depois, nunca antes;
- cada agendamento dispara no máximo uma vez por dia, mesmo se a placa reiniciar (o estado fica na NVS);
- aceita até 20 agendamentos e ignora itens malformados.

### Testes

Rodam no computador, sem a placa:

```sh
docker run --rm -v "$PWD":/src:ro espressif/idf:v5.5.4 bash /src/test/host/run.sh
```

### Wi-Fi

- **Uso normal:** na primeira vez, o dispositivo entra em modo de configuração e recebe a rede pelo app ESP-Touch (SmartConfig). Para apagar a rede salva, segure o botão BOOT por 3 s com a placa ligada.
- **Testes locais:** copie `main/wifi_dev.h.example` para `main/wifi_dev.h` e preencha. Esse arquivo é ignorado pelo git.

## Ligações

| Peça | GPIO |
|---|---|
| HC-SR04 Trig / Echo | 4 / 22 |
| DHT11 | 32 |
| Ponte H IN1 / IN2 (motor DC) | 26 / 27 |
| LED (aceso enquanto despeja) | 25 |
| Botão BOOT (apaga o Wi‑Fi salvo, segurando 3 s) | 0 |

A URL da API pode ser `http://` ou `https://`; o firmware usa o pacote de certificados do ESP-IDF para HTTPS.

## Partição da flash

O firmware usa a tabela **"Single factory app (large), no OTA"** (app de 1500 KB), definida em `sdkconfig.defaults` (spec 008). Quem já tinha um `sdkconfig` local precisa mudar no `idf.py menuconfig`: *Partition Table → Partition Table → Single factory app (large), no OTA*. A NVS fica no mesmo endereço, então o Wi‑Fi salvo e o estado dos disparos continuam na placa depois do `idf.py flash`.

## Build

```sh
idf.py build flash monitor
```

Sem o ESP-IDF instalado, use Docker:

```sh
docker run --rm -v "$PWD":/project -w /project espressif/idf:v5.5.4 idf.py build
```
