
# 🌐 Interactive IoT Station — Estação de Monitoramento IoT Interativa: AO Tech

![Hardware](https://img.shields.io/badge/Hardware-Franzininho%20WiFi%20LAB01%20(ESP32--S2)-blue)
![Framework](https://img.shields.io/badge/Framework-ESP--IDF%20v5.x-red)
![OS](https://img.shields.io/badge/RTOS-FreeRTOS-green)
![Cloud](https://img.shields.io/badge/MQTT%20Broker-Adafruit%20IO-purple)
![Storage](https://img.shields.io/badge/Filesystem-LittleFS%20(Flash)-orange)
![License](https://img.shields.io/badge/License-Apache%202.0-lightgrey)

Estação IoT interativa desenvolvida em **C (ESP-IDF / FreeRTOS)** para a placa **Franzininho Wi-Fi LAB01 (ESP32-S2)**. O sistema integra aquisição multiparâmetro de sensores ambientais, telemetria e comando bidirecional via protocolo **MQTT (Adafruit IO)**, sistema de alarme sonoro e visual baseado em limiares configuráveis via teclado físico, interface gráfica em **display OLED I2C** e armazenamento persistente de logs em memória Flash (**LittleFS**) com exportação serial.

---

## 📑 Sumário
- [Visão Geral e Funcionalidades](#-visão-geral-e-funcionalidades)
- [Arquitetura de Hardware e Pinagem](#-arquitetura-de-hardware-e-pinagem)
- [Diagrama de Blocos do Sistema](#-diagrama-de-blocos-do-sistema)
- [Integração com Adafruit IO (Feeds MQTT)](#-integração-com-adafruit-io-feeds-mqtt)
- [Arquitetura Modular de Software](#-arquitetura-modular-de-software)
- [Instalação, Configuração e Compilação](#-instalação-configuração-e-compilação)
- [Manual de Operação e Interface OLED](#-manual-de-operação-e-interface-oled)
- [Relatório Técnico e Justificativas de Projeto](#-relatório-técnico-e-justificativas-de-projeto)
- [Vídeo de Demonstração](#v%C3%ADdeo-de-demonstra%C3%A7%C3%A3o)

---

## 🚀 Visão Geral e Funcionalidades

* **Monitoramento Ambiental e Telemetria Periódica:**
  * **Luminosidade:** leitura analógica via fotoresistor **LDR** (`GPIO01` / `ADC1_CH0`, 13 bits escalonados para `0–100%`).
  * **Temperatura e Umidade:** leitura digital via sensor **DHT11** (`GPIO15`), além do monitoramento térmico interno do silício do **ESP32-S2**.
  * Publicação periódica e não-bloqueante dos dados coletados no broker **Adafruit IO** para visualização histórica em dashboards e gráficos.
* **Controle Remoto Bidirecional de Atuadores (MQTT Subscribe):**
  * Assinatura de feeds de comando na plataforma **Adafruit IO** para acionamento remoto dos canais **Vermelho (`LEDR`)**, **Verde (`LEDG`)** e **Azul (`LEDB`)** do LED RGB on-board.
* **Sistema de Alarme Autônomo com Histerese de Limites:**
  * Ajuste direto pelo teclado físico dos **limites máximos permitidos** para **Temperatura**, **Luminosidade** e **Umidade** (com valores mínimos predefinidos no firmware).
  * Disparo automático do **Buzzer** e exibição de alerta no **Display OLED** sempre que qualquer variável medida ultrapassar a faixa operacional estabelecida, permanecendo ativo até que a grandeza retorne à normalidade ou que o usuário reajuste os limites pelo teclado.
* **Datalogger Persistente (LittleFS) e Console Serial:**
  * Gravação das amostras medidas em arquivo de texto na partição **LittleFS** da memória Flash SPI, com suporte a leitura e descarga completa dos registros via **Monitor Serial (UART/USB)**.
* **Conectividade Wi-Fi Resiliente:**
  * Operação em modo **Wi-Fi Station (STA)** com conexão automática no boot, monitoramento de eventos de rede (`WIFI_EVENT` / `IP_EVENT`) e rotina automática de reconexão em caso de queda de sinal.

---

## 🔌 Arquitetura de Hardware e Pinagem

Mapeamento de hardware utilizado na placa **Franzininho Wi-Fi LAB01 (ESP32-S2)**:

| Subsistema / Componente | GPIO ESP32-S2 | Periférico / Barramento | Função no Sistema |
| :--- | :---: | :--- | :--- |
| **Display OLED SSD1306 (SDA)** | `GPIO08` | I2C Master | dados da interface gráfica (128×64 px) |
| **Display OLED SSD1306 (SCL)** | `GPIO09` | I2C Master | clock do barramento I2C |
| **Sensor LDR** | `GPIO01` | `ADC1_CH0` (Oneshot 13-bit) | medição da intensidade luminosa (`0–100%`) |
| **Sensor DHT11** | `GPIO15` | GPIO Digital (1-Wire) | medição de temperatura ambiente e umidade |
| **Sensor Térmico Interno** | Interno | `temperature_sensor` | temperatura interna do chip ESP32-S2 |
| **LED RGB — Azul (`LEDB`)** | `GPIO12` | `LEDC_CHANNEL_0` (PWM) | controle remoto via MQTT / indicador |
| **LED RGB — Verde (`LEDG`)** | `GPIO13` | `LEDC_CHANNEL_1` (PWM) | controle remoto via MQTT / indicador |
| **LED RGB — Vermelho (`LEDR`)** | `GPIO14` | `LEDC_CHANNEL_2` (PWM) | controle remoto via MQTT / indicador |
| **Buzzer Passivo (`BZR`)** | `GPIO17` | `LEDC_CHANNEL_3` (4 kHz) | alarme sonoro contínuo/intermitente e feedback |
| **LEDs de Status (`LED1` / `LED2`)** | `GPIO21` / `GPIO33` | GPIO Output | indicação visual de estado de navegação |
| **Teclado (`BTN1`..`BTN4`, `BTN6`)** | `GPIO07`..`04`, `02` | GPIO Input (Pull-up) | navegação de menus, ajuste de limites e log |
| **Tecla ESC / Voltar (`BTN5`)** | `GPIO03` | GPIO Input + **ISR (`NEGEDGE`)** | retorno imediato entre telas via fila FreeRTOS |

---

## 🧩 Diagrama de Blocos do Sistema

![image_URL](https://github.com/aglaio/Interactive-IoT-Station-AO-Tech/blob/main/Diagrama%20de%20Blocos.jpeg)

---

## ☁️ Integração com Adafruit IO (Feeds MQTT)

O sistema comunica-se com o broker `mqtt://io.adafruit.com:1883` utilizando autenticação via `AIO_USERNAME` e `AIO_KEY`. Os seguintes **Feeds** são utilizados na plataforma:

| Feed Adafruit IO | Direção | Tipo de Dado | Descrição |
| :--- | :---: | :---: | :--- |
| `<user>/feeds/temperatura` | **Publish** (ESP $\rightarrow$ Cloud) | `float` (`°C`) | temperatura ambiente medida pelo DHT11 |
| `<user>/feeds/umidade` | **Publish** (ESP $\rightarrow$ Cloud) | `float` (`%`) | umidade relativa do ar medida pelo DHT11 |
| `<user>/feeds/luminosidade` | **Publish** (ESP $\rightarrow$ Cloud) | `int` (`%`) | intensidade luminosa medida pelo LDR |
| `<user>/feeds/alarme` | **Publish** (ESP $\rightarrow$ Cloud) | `int` / `string` | estado do alarme (`0` = Normal / `1` = Alarme Ativo) |
| `<user>/feeds/led-vermelho` | **Subscribe** (Cloud $\rightarrow$ ESP) | `0`–`100` / `ON-OFF` | controle remoto do canal Vermelho (`LEDR`) |
| `<user>/feeds/led-verde` | **Subscribe** (Cloud $\rightarrow$ ESP) | `0`–`100` / `ON-OFF` | controle remoto do canal Verde (`LEDG`) |
| `<user>/feeds/led-azul` | **Subscribe** (Cloud $\rightarrow$ ESP) | `0`–`100` / `ON-OFF` | controle remoto do canal Azul (`LEDB`) |

---

## 📁 Arquitetura Modular de Software

O código foi dividido em componentes independentes do **ESP-IDF**, isolando drivers de periféricos, interface gráfica, sistema de arquivos e conectividade:

```text
interactive-IoT-station/
├── CMakeLists.txt                   # Configuração global CMake e EXTRA_COMPONENT_DIRS
├── partitions.csv                   # Tabela de partições da Flash (app + nvs + littlefs)
├── sdkconfig.defaults               # Parâmetros padrão do SoC ESP32-S2
├── LICENSE                          # Licença Apache 2.0
├── README.md                        # Documentação completa do projeto
├── components/
│   ├── configMCU/                   # Abstração de hardware: GPIOs, PWM (LEDC), Buzzer e ISR
│   │   ├── CMakeLists.txt
│   │   ├── include/configMCU.h
│   │   └── configMCU.c
│   ├── configDisplayOLED/           # Controle do barramento I2C e telas do OLED SSD1306
│   │   ├── CMakeLists.txt
│   │   ├── include/configDisplayOLED.h
│   │   └── configDisplayOLED.c
│   ├── sensoresEstufa/              # Aquisição de dados: ADC1 (LDR), Temp. Interna e DHT11
│   │   ├── CMakeLists.txt
│   │   ├── include/sensoresEstufa.h
│   │   └── sensoresEstufa.c
│   └── operLittleFS/                # Montagem da Flash e leitura/escrita do arquivo de log
│       ├── CMakeLists.txt
│       ├── idf_component.yml
│       ├── include/operLittleFS.h
│       └── operLittleFS.c
└── main/
    ├── CMakeLists.txt
    └── main.c                       # Coordenação FreeRTOS, Wi-Fi/MQTT, alarmes e menus
```

---

## ⚙️ Instalação, Configuração e Compilação

### 1. Pré-requisitos
* **VS Code** com a extensão oficial **Espressif IDF (`v5.0+`)** configurada.
* Placa **Franzininho Wi-Fi LAB01 (ESP32-S2)**.
* Bibliotecas externas referenciadas no `CMakeLists.txt`: `esp-idf-ssd1306` e `esp-idf-lib` (`dht`).
* Conta ativa na plataforma **[Adafruit IO](https://io.adafruit.com)** com os feeds criados.

### 2. Configuração das Credenciais Wi-Fi e MQTT
Antes de compilar, configure o SSID, a senha da rede Wi-Fi, o `AIO_USERNAME` e a `AIO_KEY` nas definições de conexão do projeto (ou via `menuconfig`, conforme configurado no componente de rede).

### 3. Compilação e Gravação
```bash
# 1. Clone o repositório
git clone [https://github.com/seu-usuario/interactive-IoT-station.git](https://github.com/seu-usuario/interactive-IoT-station.git)
cd interactive-IoT-station

# 2. Defina o microcontrolador alvo (ESP32-S2)
idf.py set-target esp32s2

# 3. Compile o firmware (o Component Manager baixará joltwallet/littlefs automaticamente)
idf.py build

# 4. Grave na placa e inicie o Monitor Serial
idf.py -p COMx flash monitor
```

---

## 🎮 Manual de Operação e Interface OLED

1. **Monitoramento em Tempo Real e Status de Rede:**
   * O display OLED apresenta continuamente os valores medidos de **Temperatura**, **Umidade** e **Luminosidade**, o **status da conexão Wi-Fi/MQTT** e a sinalização visual quando há **alarme ativo**.
2. **Configuração dos Limites Máximos de Alarme via Teclado:**
   * Acesse o menu principal pelo teclado físico, selecione a grandeza desejada (**Temperatura**, **Luminosidade** ou **Umidade**) e utilize as teclas de incremento/decremento para definir o **limite máximo permitido** (os limites mínimos permanecem fixos por segurança operacional).
   * Caso o alarme esteja disparado porque uma leitura excedeu o teto anterior, elevar o limite máximo acima do valor atual silencia imediatamente o buzzer e normaliza o estado do sistema.
3. **Acesso ao Arquivo de Log via Comunicação Serial:**
   * As leituras dos sensores são gravadas no arquivo de log na partição **LittleFS**. O usuário pode acionar a gravação/leitura pelo teclado ou solicitar a exibição completa do histórico diretamente no **Monitor Serial** (`115200 bps`).

---

## 📄 Relatório Técnico e Justificativas de Projeto

### 1. Arquitetura Concorrente com FreeRTOS no ESP32-S2
O desenvolvimento sobre o **ESP-IDF** permite explorar recursos determinísticos de tempo real do **FreeRTOS**:
* **Desacoplamento de Tarefas e Temporização Não-Bloqueante:** enquanto a aquisição dos sensores e a publicação MQTT ocorrem em intervalos periódicos controlados por *ticks* (`xTaskGetTickCount()`), a varredura do teclado, a atualização do OLED e o tratamento de mensagens recebidas do broker MQTT operam sem bloqueios (`vTaskDelay`), evitando perda de comandos remotos ou atraso na resposta ao usuário.
* **Interrupções de Hardware (`IRAM_ATTR`) e Filas:** o botão de retorno (`BTN5` — `GPIO03`) utiliza interrupção por borda de descida executada diretamente na RAM interna (**IRAM**), enviando eventos para uma fila FreeRTOS (`xQueueSendFromISR`). Isso garante que o usuário consiga sair de qualquer sub-menu instantaneamente, mesmo durante operações de I/O na Flash ou rede.

### 2. Justificativas das Escolhas Técnicas
* **Protocolo MQTT com Broker Adafruit IO:** o MQTT foi adotado por seu baixíssimo *overhead* de cabeçalho (mínimo de 2 bytes) e modelo *Publish/Subscribe* assíncrono, ideal para microcontroladores conectados via Wi-Fi. A plataforma **Adafruit IO** elimina a necessidade de manter servidores locais ou bancos de dados externos, oferecendo dashboards gráficos nativos e widgets de controle bidirecional para o LED RGB.
* **Sistema de Arquivos LittleFS na Memória Flash:** optou-se pelo **LittleFS** em detrimento do SPIFFS devido à sua resiliência contra perda súbita de energia (*power-loss resilience*), nivelamento de desgaste (*wear leveling*) nos blocos da Flash SPI e controle rigoroso de tamanho de arquivo, impedindo o esgotamento da partição durante longos períodos de operação autônoma.
* **Controle de Atuadores por Hardware PWM (LEDC):** o **Buzzer passivo** (`GPIO17`) é acionado pelo periférico **LEDC** dedicado do ESP32-S2. Isso assegura a geração de uma frequência sonora estável (`4 kHz`) sem sobrecarga da CPU.
* **Modularização em Componentes ESP-IDF:** a separação estrita entre `configMCU`, `configDisplayOLED`, `sensoresEstufa`, `operLittleFS` e `wifi_mqtt` garante que cada módulo possua interface pública bem definida em seu respectivo arquivo `.h`, facilitando testes unitários, manutenção e reutilização direta em outros projetos baseados na família ESP32.

---

## Vídeo de Demonstração
Assista à demonstração do projeto em execução:  
[Vídeo Demonstrativo](https://www.youtube.com/watch?v=md2yC1G9TvU)

