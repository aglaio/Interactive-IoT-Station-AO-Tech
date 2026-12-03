
// ***************************************************************************** 00. Seção de Documentação.
/* Projeto "myProjectESP32s2 EmSysGreenhouse_main.c" (Arquitetura FreeRTOS Avançada).
 Programa desenvolvido para o microcontrolador (MCU) ESP32-S2 (Placa Franzininho WiFi LAB01).
 Programa: Sistema de Monitoramento e Ajustes do Parâmetros de uma Estação Meteorológica IoT via MQTT (Adafruit IO).
 Arquitetura: Multi-tasking FreeRTOS com passagem de parâmetros, Filas (Queues),
              Semáforos (Mutex e Binário), Event Groups e Software Timers.
 Autor: Aglailson Olivindo (Refatorado para Arquitetura FreeRTOS).
 Data: 02 de dezembro de 2026.
*/

//## Bibliotecas Padrão e FreeRTOS.

#include <stdio.h>                 // Inclui funções padrão de entrada/saída e formatação de strings (snprintf).
#include <string.h>                // Inclui funções para manipulação de strings e blocos de memória (strlen, memcpy).
#include <stdbool.h>               // Inclui o suporte ao tipo de dado booleano padrão em C (bool, true, false).
#include "freertos/FreeRTOS.h"     // Inclui o núcleo fundamental do sistema operacional de tempo real (FreeRTOS).
#include "freertos/task.h"         // Inclui funções de criação, temporização e controle de tarefas (tasks).
#include "freertos/queue.h"        // Inclui o suporte a filas (queues) para comunicação thread-safe entre tasks.
#include "freertos/semphr.h"       // Inclui semáforos binários e Mutexes para exclusão mútua e sinalização.
#include "freertos/event_groups.h" // Inclui grupos de eventos (flags de bits) para sincronização de estados globais.
#include "freertos/timers.h"       // Inclui temporizadores por software gerenciados pelo kernel do FreeRTOS.
#include "esp_log.h"               // Inclui o sistema de logging colorido no terminal serial do ESP-IDF.

//## Componentes Modulares do Projeto.

#include "configMCU.h"             // Inclui o mapeamento de GPIOs, PWM do buzzer, filas e ISR dos botões.
#include "configDisplayOLED.h"     // Inclui a configuração I2C e telas base do display OLED SSD1306.
#include "operLittleFS.h"          // Inclui as funções de montagem, escrita e leitura no sistema de arquivos Flash.
#include "sensoresStation.h"       // Inclui a inicialização e leitura dos sensores LDR, DHT11 e térmico interno.
#include "wifi_mqtt.h"             // Inclui o gerenciamento de conexão Wi-Fi Station e cliente MQTT Adafruit IO.

//## Etiquetas (Tags) de Identificação para os Logs de Cada Módulo/Task.

static const char *TAG_MAIN   = "MainRTOS";      // Tag usada na rotina principal de inicialização (app_main).
static const char *TAG_BT     = "TaskBotoes";    // Tag usada pela task de varredura e debounce dos botões.
static const char *TAG_SENS   = "TaskSensores";  // Tag usada pela task de aquisição periódica dos sensores.
static const char *TAG_MQTT   = "TaskMQTT";      // Tag usada pela task de comunicação MQTT e atuação RGB.
static const char *TAG_UI     = "TaskIHM_OLED";  // Tag usada pela task de interface gráfica e navegação no OLED.
static const char *TAG_FS     = "TaskLittleFS";  // Tag usada pela task de persistência de dados na Flash.
static const char *TAG_ALARM  = "AlarmeStation"; // Tag usada nos alertas de violação dos limites operacionais.

// ********************************************************************** 01. Constantes e Limites Operacionais.

// Limites da Temperatura Ambiente (°C).

#define TEMP_AMB_MIN          10.0f // Limite mínimo fixo aceitável para temperatura ambiente.
#define TEMP_AMB_MAX_INICIAL  40.0f // Valor inicial padrão do limite máximo ajustável de temperatura.
#define TEMP_AMB_LIM_INF      10.0f // Piso permitido durante o ajuste manual do limite máximo de temperatura.
#define TEMP_AMB_LIM_SUP      50.0f // Teto permitido durante o ajuste manual do limite máximo de temperatura.

// Limites da Umidade Relativa do Ar (%).

#define UMIDADE_MIN           10.0f  // Limite mínimo fixo aceitável para umidade relativa.
#define UMIDADE_MAX_INICIAL   90.0f  // Valor inicial padrão do limite máximo ajustável de umidade.
#define UMIDADE_LIM_INF       10.0f  // Piso permitido durante o ajuste manual do limite máximo de umidade.
#define UMIDADE_LIM_SUP       100.0f // Teto permitido durante o ajuste manual do limite máximo de umidade.

// Limites da Luminosidade (%).

#define LUMIN_MIN             5     // Limite mínimo fixo aceitável para luminosidade.
#define LUMIN_MAX_INICIAL     95    // Valor inicial padrão do limite máximo ajustável de luminosidade.
#define LUMIN_LIM_INF         5     // Piso permitido durante o ajuste manual do limite máximo de luminosidade.
#define LUMIN_LIM_SUP         100   // Teto permitido durante o ajuste manual do limite máximo de luminosidade.

#define TEMP_INT_MAX          30.0f // Limite de referência para temperatura interna do silício do MCU (°C).

// Intervalos de tempo das tasks e temporizadores (em milissegundos).

#define INTERVALO_LEITURA_MS      2000   // Período de aquisição dos sensores (a cada 2 segundos).
#define INTERVALO_PUBLICACAO_MS   12000  // Período de publicação no Adafruit IO (12 s -> respeita limite gratuito de 30 msg/min).
#define INTERVALO_REFRESH_OLED_MS 1000   // Período de atualização automática das telas dinâmicas via Software Timer (1 s).
#define INTERVALO_VARREDURA_BT_MS 30     // Período de varredura determinística dos botões físicos com debounce (30 ms).

// Bits do EventGroup de Eventos do Sistema.

#define SYS_EVT_ATUALIZAR_OLED_BIT  BIT0 // Bit 0: sinaliza que o timer de 1 s expirou e a tela dinâmica deve ser redesenhada.
#define SYS_EVT_ALARME_ATIVO_BIT    BIT1 // Bit 1: sinaliza globalmente que alguma variável está fora da faixa permitida.

// Configuração do menu principal.

#define TOTAL_ITENS 5                    // Quantidade total de opções navegáveis no menu principal.
static const char *itens_menu[TOTAL_ITENS] = {
    "Monitor Geral ", // Opção 0: tela geral com todas as leituras, limites e status de rede.
    "Ajuste Ilumi. ", // Opção 1: tela de ajuste do limite máximo de luminosidade.
    "Ajuste Temp.  ", // Opção 2: tela de ajuste do limite máximo de temperatura ambiente.
    "Ajuste Umid.  ", // Opção 3: tela de ajuste do limite máximo de umidade relativa.
    "Status Wi-Fi  "  // Opção 4: tela com status Wi-Fi, endereço IP, MQTT e estado dos LEDs RGB.
};

// Bitmap 8x8 de uma seta preenchida apontando para a direita (►) para indicar o item selecionado no menu.
static const uint8_t seta_direita[8] = {
    0x00, 0x7E, 0x7E, 0x3C, 0x3C, 0x18, 0x18, 0x00
};

// ********************************************************************** 02. Estruturas de Dados e Parâmetros das Tasks.

// Pacote completo de telemetria trafegado nas Filas FreeRTOS entre produtores e consumidores.
typedef struct {
    dados_sensores_t sensores; // Leituras atuais (luminosidade, temp. interna, temp. ambiente e umidade).
    bool alarme_ativo;         // Indica se houve violação de algum limite no momento desta amostra.
    int lim_max_lumi;          // Snapshot do limite máximo de luminosidade vigente na leitura.
    float lim_max_temp;        // Snapshot do limite máximo de temperatura vigente na leitura.
    float lim_max_umid;        // Snapshot do limite máximo de umidade vigente na leitura.
} pacote_telemetria_t;

// Estrutura compartilhada protegida por Mutex contendo os limites ajustáveis e estado dos LEDs RGB.
typedef struct {
    int   limMaxLumi;               // Limite máximo atual de luminosidade (%).
    float limMaxTemp;               // Limite máximo atual de temperatura (°C).
    float limMaxUmid;               // Limite máximo atual de umidade (%).
    bool  estado_led_r;             // Estado lógico atual do canal Vermelho do LED RGB.
    bool  estado_led_g;             // Estado lógico atual do canal Verde do LED RGB.
    bool  estado_led_b;             // Estado lógico atual do canal Azul do LED RGB.
    SemaphoreHandle_t mutex_config; // Mutex que garante acesso atômico e livre de condições de corrida a esta estrutura.
} estado_compartilhado_t;

// Parâmetros passados para a Task de Aquisição de Sensores (via pvParameters).
typedef struct {
    QueueHandle_t fila_telemetria_mqtt;     // Fila FIFO para envio de amostras à task de publicação MQTT.
    QueueHandle_t fila_telemetria_display;  // Fila mailbox (tamanho 1) sobrescrita sempre com a leitura mais recente para o OLED.
    EventGroupHandle_t sys_event_group;     // EventGroup para sinalizar estado de alarme ativo no sistema.
    estado_compartilhado_t *estado_cfg;     // Ponteiro para a estrutura compartilhada de limites protegida por Mutex.
    uint32_t periodo_leitura_ms;            // Período determinístico de execução da task (em ms).
} param_task_sensores_t;

// Parâmetros passados para a Task de Publicação MQTT e Atuação RGB (via pvParameters).
typedef struct {
    QueueHandle_t fila_telemetria_mqtt;     // Fila de onde consome as leituras produzidas pela Task de Sensores.
    QueueHandle_t fila_comandos_rgb;        // Fila de onde consome comandos RGB recebidos da nuvem (Adafruit IO).
    EventGroupHandle_t net_event_group;     // EventGroup monitorado para confirmar se Wi-Fi e MQTT estão conectados.
    estado_compartilhado_t *estado_cfg;     // Ponteiro para atualizar o estado dos LEDs RGB sob proteção de Mutex.
    uint32_t periodo_publicacao_ms;         // Intervalo mínimo entre publicações periódicas no broker (em ms).
} param_task_mqtt_t;

// Parâmetros passados para a Task de Varredura de Botões (via pvParameters).
typedef struct {
    QueueHandle_t fila_isr_btn5;            // Fila que recebe eventos assíncronos da interrupção (ISR) do BTN5 (ESC).
    QueueHandle_t fila_eventos_botoes;      // Fila unificada de saída onde todos os eventos de botões são publicados.
    uint32_t periodo_scan_ms;               // Intervalo de varredura periódica (polling) dos botões físicos (em ms).
} param_task_botoes_t;

// Parâmetros passados para a Task de Armazenamento LittleFS (via pvParameters).
typedef struct {
    SemaphoreHandle_t sem_solicitar_gravacao; // Semáforo Binário sinalizado pela IHM quando o usuário pressiona BTN6 (Gravar).
    SemaphoreHandle_t sem_gravacao_concluida; // Semáforo Binário devolvido à IHM ao término da escrita na memória Flash.
    QueueHandle_t fila_telemetria_display;    // Fila mailbox consultada via xQueuePeek para obter os dados sem removê-los.
    esp_err_t *ultimo_status_fs;              // Ponteiro para armazenar o código de retorno (ESP_OK/erro) da gravação.
} param_task_littlefs_t;

// Parâmetros passados para a Task de Interface Homem-Máquina (IHM / OLED) (via pvParameters).
typedef struct {
    SSD1306_t *oled_dev;                      // Ponteiro para a estrutura de controle do display OLED SSD1306.
    SemaphoreHandle_t mutex_oled;             // Mutex que protege o acesso exclusivo ao barramento I2C do display.
    QueueHandle_t fila_eventos_botoes;        // Fila de entrada com os comandos já filtrados (debounce) dos botões.
    QueueHandle_t fila_telemetria_display;    // Fila mailbox lida via xQueuePeek para exibir medições atuais.
    EventGroupHandle_t sys_event_group;       // EventGroup que notifica o disparo periódico do timer de refresh de tela.
    SemaphoreHandle_t sem_solicitar_gravacao; // Semáforo Binário usado para acionar a task de gravação no LittleFS.
    SemaphoreHandle_t sem_gravacao_concluida; // Semáforo Binário aguardado para exibir confirmação de gravação no OLED.
    esp_err_t *ultimo_status_fs;              // Ponteiro para verificar se a gravação no LittleFS ocorreu com sucesso.
    estado_compartilhado_t *estado_cfg;     // Ponteiro para ler e alterar os limites operacionais sob proteção de Mutex.
} param_task_ihm_t;

// ********************************************************************** 03. Instâncias Globais de Hardware e Sincronização.

SSD1306_t dev;      // Instância global da estrutura de controle do display OLED (referenciada via extern em configDisplayOLED.h).
char lineChar[20];  // Buffer global auxiliar de 20 caracteres para formatação de linhas do display OLED.

// Instância global inicializada com os valores padrão de limites e estados desligados dos LEDs RGB.
static estado_compartilhado_t g_estado_sistema = {
    .limMaxLumi   = LUMIN_MAX_INICIAL,
    .limMaxTemp   = TEMP_AMB_MAX_INICIAL,
    .limMaxUmid   = UMIDADE_MAX_INICIAL,
    .estado_led_r = false,
    .estado_led_g = false,
    .estado_led_b = false,
    .mutex_config = NULL
};

static esp_err_t g_status_gravacao_fs = ESP_OK;     // Armazena o resultado da última operação de gravação no LittleFS.
static EventGroupHandle_t g_sys_event_group = NULL; // Handle global do EventGroup de eventos internos do sistema.

// ********************************************************************** 04. Funções Auxiliares e Callbacks.

/* Callback do Software Timer periódico (1000 ms) que sinaliza a Task de IHM via EventGroup
   para atualizar as telas dinâmicas sem necessidade de polling ativo. */
static void vTimerRefreshOledCallback(TimerHandle_t xTimer) {
    (void)xTimer; // Evita warning de parâmetro não utilizado.
    if (g_sys_event_group != NULL) {
        // Seta o bit de atualização do display, acordando a Task de IHM caso esteja aguardando.
        xEventGroupSetBits(g_sys_event_group, SYS_EVT_ATUALIZAR_OLED_BIT);
    }
}

/* Verifica se alguma variável monitorada nos Gauges saiu dos limites estabelecidos. */
static bool verificar_limites_gauges(const dados_sensores_t *dados, int max_lum, float max_temp, float max_umid) {
    // Avalia individualmente se temperatura, umidade ou luminosidade estão abaixo do mínimo ou acima do máximo ajustado.
    bool fora_temp = (dados->temp_ambiente < TEMP_AMB_MIN) || (dados->temp_ambiente > max_temp);
    bool fora_umid = (dados->umidade < UMIDADE_MIN)        || (dados->umidade > max_umid);
    bool fora_lum  = (dados->luminosidade < LUMIN_MIN)     || (dados->luminosidade > max_lum);

    if (fora_temp || fora_umid || fora_lum) { // Se qualquer uma das três grandezas violar a faixa segura:
        ESP_LOGW(TAG_ALARM,
                 "ALERTA! Fora dos limites -> TempAmb:%.1fC [%.0f..%.1f] | Umid:%.1f%% [%.0f..%.1f] | Lum:%d%% [%d..%d]",
                 dados->temp_ambiente, TEMP_AMB_MIN, max_temp,
                 dados->umidade, UMIDADE_MIN, max_umid,
                 dados->luminosidade, LUMIN_MIN, max_lum);
        return true; // Retorna verdadeiro indicando condição de alarme ativo.
    }
    return false; // Retorna falso indicando operação normal dentro dos limites.
}

// ********************************************************************** 05. Funções de Renderização do Display OLED.

/* Coleta de forma segura o IP e estado dos LEDs RGB e chama a tela de status Wi-Fi/MQTT. */
static void render_status_wifi(estado_compartilhado_t *cfg) {
    char ip_atual[16];
    bool r = false, g = false, b = false;

    wifi_get_ip_str(ip_atual, sizeof(ip_atual)); // Obtém o IP atual formatado como string.

    // Lê os estados dos LEDs RGB sob proteção de Mutex para evitar leitura inconsistente.
    if (xSemaphoreTake(cfg->mutex_config, pdMS_TO_TICKS(50)) == pdTRUE) {
        r = cfg->estado_led_r;
        g = cfg->estado_led_g;
        b = cfg->estado_led_b;
        xSemaphoreGive(cfg->mutex_config);
    }

    // Atualiza o display OLED com o resumo de conectividade e estado dos LEDs.
    oled_exibir_status_wifi(
        wifi_is_connected(),
        mqtt_is_connected(),
        ip_atual,
        r, g, b
    );
}

/* Desenha a tela principal de monitoramento em tempo real com todas as variáveis, limites e status de rede. */
static void render_display_monitoramento(SSD1306_t *oled, const pacote_telemetria_t *pct) {
    ssd1306_clear_screen(oled, false); // Limpa o buffer de tela.
    ssd1306_contrast(oled, 0xFF);      // Define contraste máximo.

    // Linha 0: Exibe alerta invertido se houver violação de limite, ou cabeçalho padrão.
    if (pct->alarme_ativo) {
        ssd1306_display_text(oled, 0, "! FORA LIMITE ! ", 16, true);
    } else {
        ssd1306_display_text(oled, 0, "-MONITORAMENTO- ", 16, true);
    }

    // Linha 2: Luminosidade atual vs. limite máximo configurado.
    snprintf(lineChar, sizeof(lineChar), "Lum:%02d%% Max:%02d%%", pct->sensores.luminosidade, pct->lim_max_lumi);
    ssd1306_display_text(oled, 2, lineChar, strlen(lineChar), false);

    // Linha 3: Temperatura interna do chip ESP32-S2 e sua referência de 30 °C.
    snprintf(lineChar, sizeof(lineChar), "T.Int:%.1fC(30C)", pct->sensores.temp_interna);
    ssd1306_display_text(oled, 3, lineChar, strlen(lineChar), false);

    // Linha 4: Temperatura ambiente atual vs. limite máximo configurado.
    snprintf(lineChar, sizeof(lineChar), "T.Amb:%.1f/%.0fC", pct->sensores.temp_ambiente, pct->lim_max_temp);
    ssd1306_display_text(oled, 4, lineChar, strlen(lineChar), false);

    // Linha 5: Umidade relativa atual vs. limite máximo configurado.
    snprintf(lineChar, sizeof(lineChar), "Umid :%.0f/%.0f%%", pct->sensores.umidade, pct->lim_max_umid);
    ssd1306_display_text(oled, 5, lineChar, strlen(lineChar), false);

    // Linha 6: Resumo compacto do estado das conexões Wi-Fi e MQTT.
    snprintf(lineChar, sizeof(lineChar), "WiFi:%s MQ:%s",
             wifi_is_connected() ? "CON" : "OFF",
             mqtt_is_connected() ? "OK" : "--");
    ssd1306_display_text(oled, 6, lineChar, strlen(lineChar), false);

    // Linha 7: Rodapé com atalhos dos botões ESC (voltar) e GRV (gravar no LittleFS).
    ssd1306_display_text(oled, 7, "BT5(ESC)BT6(GRV)", 16, true);
}

/* Desenha o menu principal navegável com destaque invertido e ícone de seta no item selecionado. */
static void render_menu_selecao(SSD1306_t *oled, int item_selecionado) {
    gpio_set_level(LED1, 1); // Acende LED1 (laranja) indicando modo de navegação no menu.
    gpio_set_level(LED2, 0); // Apaga LED2 (verde).

    ssd1306_clear_screen(oled, false);
    ssd1306_contrast(oled, 0xFF);

    ssd1306_display_text(oled, 0, " MENU PRINCIPAL ", 16, false); // Cabeçalho do menu.
    ssd1306_display_text(oled, 7, "BT5(ESC)BT6(ENT)", 16, false); // Instruções de navegação no rodapé.

    // Percorre os 5 itens do menu desenhando cada opção nas linhas 2 a 6.
    for (int i = 0; i < TOTAL_ITENS; i++) {
        bool destaque = (i == item_selecionado); // Verifica se este é o item atualmente focado pelo cursor.

        snprintf(lineChar, sizeof(lineChar), "  %s", itens_menu[i]);
        ssd1306_display_text(oled, i + 2, lineChar, strlen(lineChar), destaque); // Desenha o texto (invertido se selecionado).

        // Prepara o bitmap 8x8 da seta indicadora; inverte os bits caso o item esteja em destaque.
        uint8_t img_seta[8];
        memcpy(img_seta, seta_direita, 8);
        if (destaque) {
            for (int b = 0; b < 8; b++) {
                img_seta[b] = ~img_seta[b];
            }
        }
        ssd1306_display_image(oled, i + 2, 0, img_seta, 8); // Desenha o ícone gráfico da seta na coluna 0 da linha.
    }
}

/* Desenha a tela interativa de ajuste do limite máximo de luminosidade. */
static void render_ajuste_lumi(SSD1306_t *oled, int lum_atual, int limite_max) {
    bool fora = (lum_atual < LUMIN_MIN) || (lum_atual > limite_max); // Avalia status imediato frente ao limite.

    ssd1306_clear_screen(oled, false);
    ssd1306_display_text(oled, 0, "-LIMITE ILUMIN.-", 16, true);

    snprintf(lineChar, sizeof(lineChar), "Medida LDR: %03d%%", lum_atual);
    ssd1306_display_text(oled, 2, lineChar, strlen(lineChar), false);

    snprintf(lineChar, sizeof(lineChar), "Lim. Max : %03d %%", limite_max);
    ssd1306_display_text(oled, 4, lineChar, strlen(lineChar), true); // Destaca o parâmetro editável.

    snprintf(lineChar, sizeof(lineChar), "Status: %s", fora ? "FORA LIM" : "OK      ");
    ssd1306_display_text(oled, 6, lineChar, strlen(lineChar), false);

    ssd1306_display_text(oled, 7, "BT2-|BT3+|BT5ESC", 16, true);
}

/* Desenha a tela interativa de ajuste do limite máximo de temperatura ambiente. */
static void render_ajuste_temp(SSD1306_t *oled, float temp_atual, float limite_max) {
    bool fora = (temp_atual < TEMP_AMB_MIN) || (temp_atual > limite_max);

    ssd1306_clear_screen(oled, false);
    ssd1306_display_text(oled, 0, "-LIMITE TEMP.  -", 16, true);

    snprintf(lineChar, sizeof(lineChar), "Medida DHT:%.1fC", temp_atual);
    ssd1306_display_text(oled, 2, lineChar, strlen(lineChar), false);

    snprintf(lineChar, sizeof(lineChar), "Lim. Max :%.1f C", limite_max);
    ssd1306_display_text(oled, 4, lineChar, strlen(lineChar), true); // Destaca o parâmetro editável.

    snprintf(lineChar, sizeof(lineChar), "Status: %s", fora ? "FORA LIM" : "OK      ");
    ssd1306_display_text(oled, 6, lineChar, strlen(lineChar), false);

    ssd1306_display_text(oled, 7, "BT2(-)BT3(+)ESC5", 16, true);
}

/* Desenha a tela interativa de ajuste do limite máximo de umidade relativa. */
static void render_ajuste_umid(SSD1306_t *oled, float umid_atual, float limite_max) {
    bool fora = (umid_atual < UMIDADE_MIN) || (umid_atual > limite_max);

    ssd1306_clear_screen(oled, false);
    ssd1306_display_text(oled, 0, "-LIMITE UMIDADE-", 16, true);

    snprintf(lineChar, sizeof(lineChar), "Medida DHT:%.1f%%", umid_atual);
    ssd1306_display_text(oled, 2, lineChar, strlen(lineChar), false);

    snprintf(lineChar, sizeof(lineChar), "Lim. Max :%.0f %%", limite_max);
    ssd1306_display_text(oled, 4, lineChar, strlen(lineChar), true); // Destaca o parâmetro editável.

    snprintf(lineChar, sizeof(lineChar), "Status: %s", fora ? "FORA LIM" : "OK      ");
    ssd1306_display_text(oled, 6, lineChar, strlen(lineChar), false);

    ssd1306_display_text(oled, 7, "BT2(-)BT3(+)ESC5", 16, true);
}

// ********************************************************************** 06. Tasks do FreeRTOS (com passagem de parâmetros).

/* Aquisição periódica dos sensores (LDR, DHT11 e Temp. Interna), verificação de limites com Mutex, acionamento do 
Buzzer não-bloqueante e publicação dos pacotes nas Filas do Display e do MQTT. */
static void vTaskAquisicaoSensores(void *pvParameters) {
    param_task_sensores_t *params = (param_task_sensores_t *)pvParameters; // Converte o ponteiro genérico para a estrutura de parâmetros.
    TickType_t xLastWakeTime = xTaskGetTickCount();                        // Captura o tick inicial para temporização periódica precisa.
    pacote_telemetria_t pacote = {0};                                      // Estrutura local que empacota cada ciclo de leitura.

    ESP_LOGI(TAG_SENS, "Task de Sensores iniciada (Periodo: %lu ms)", (unsigned long)params->periodo_leitura_ms);

    while (true) {
        // 1. Leitura física dos sensores (ADC/LDR, Temp. Interna e DHT11)
        lerSensoresStation(&pacote.sensores);

        // 2. Obtém cópia segura dos limites atuais protegidos por Mutex
        if (xSemaphoreTake(params->estado_cfg->mutex_config, pdMS_TO_TICKS(50)) == pdTRUE) {
            pacote.lim_max_lumi = params->estado_cfg->limMaxLumi;
            pacote.lim_max_temp = params->estado_cfg->limMaxTemp;
            pacote.lim_max_umid = params->estado_cfg->limMaxUmid;
            xSemaphoreGive(params->estado_cfg->mutex_config);
        }

        // 3. Avalia se alguma variável ultrapassou os limites definidos nos Gauges
        pacote.alarme_ativo = verificar_limites_gauges(
            &pacote.sensores,
            pacote.lim_max_lumi,
            pacote.lim_max_temp,
            pacote.lim_max_umid
        );

        // 4. Atualiza EventGroup e aciona Buzzer de forma não-bloqueante via Timer FreeRTOS
        if (pacote.alarme_ativo) {
            xEventGroupSetBits(params->sys_event_group, SYS_EVT_ALARME_ATIVO_BIT);
            acionarBuzzerNaoBloqueante(300); // Emite bipe de alerta de 300 ms sem pausar a task.
        } else {
            xEventGroupClearBits(params->sys_event_group, SYS_EVT_ALARME_ATIVO_BIT);
        }

        // 5. Atualiza Mailbox do Display (xQueueOverwrite garante que a fila de tamanho 1 sempre tenha o dado mais novo)
        xQueueOverwrite(params->fila_telemetria_display, &pacote);

        // 6. Envia amostra para a fila da Task MQTT (se estiver cheia, descarta o item mais antigo e insere o atual)
        if (xQueueSend(params->fila_telemetria_mqtt, &pacote, 0) != pdTRUE) {
            pacote_telemetria_t descartado;
            xQueueReceive(params->fila_telemetria_mqtt, &descartado, 0);
            xQueueSend(params->fila_telemetria_mqtt, &pacote, 0);
        }

        // Aguarda exatamente até o próximo ciclo periódico (evita drift temporal acumulado).
        vTaskDelayUntil(&xLastWakeTime, pdMS_TO_TICKS(params->periodo_leitura_ms));
    }
}

/* Gerencia a comunicação MQTT com a Adafruit IO:
  - consome comandos RGB da fila_comandos_rgb em tempo real e atua nos GPIOs;
  - publica telemetria na Adafruit IO respeitando o intervalo de rate-limit apenas quando o EventGroup indicar Wi-Fi e MQTT conectados.
*/
static void vTaskComunicacaoMQTT(void *pvParameters) {
    param_task_mqtt_t *params = (param_task_mqtt_t *)pvParameters; // Recupera os parâmetros passados na criação da task.
    TickType_t ultimo_envio = 0;                                   // Marca temporal (em ticks) da última publicação bem-sucedida.
    comando_rgb_t cmd_rgb;                                         // Buffer para receber comandos de controle dos LEDs RGB.
    pacote_telemetria_t pacote_pub;                                // Buffer para armazenar a amostra a ser publicada.

    ESP_LOGI(TAG_MQTT, "Task MQTT iniciada (Intervalo pub: %lu ms)", (unsigned long)params->periodo_publicacao_ms);

    while (true) {
        // 1. Processa imediatamente qualquer comando de LED RGB recebido via fila MQTT (aguarda até 100 ms)
        while (xQueueReceive(params->fila_comandos_rgb, &cmd_rgb, pdMS_TO_TICKS(100)) == pdTRUE) {
            if (xSemaphoreTake(params->estado_cfg->mutex_config, pdMS_TO_TICKS(50)) == pdTRUE) {
                switch (cmd_rgb.channel) { // Atualiza o estado compartilhado e aciona o pino físico correspondente.
                    case 'R':
                        params->estado_cfg->estado_led_r = cmd_rgb.state;
                        gpio_set_level(LEDR, cmd_rgb.state ? 1 : 0);
                        break;
                    case 'G':
                        params->estado_cfg->estado_led_g = cmd_rgb.state;
                        gpio_set_level(LEDG, cmd_rgb.state ? 1 : 0);
                        break;
                    case 'B':
                        params->estado_cfg->estado_led_b = cmd_rgb.state;
                        gpio_set_level(LEDB, cmd_rgb.state ? 1 : 0);
                        break;
                    default:
                        break;
                }
                xSemaphoreGive(params->estado_cfg->mutex_config);
            }
            ESP_LOGI(TAG_MQTT, "Atuacao LED RGB [%c] -> %s", cmd_rgb.channel, cmd_rgb.state ? "ON" : "OFF");
        }

        // 2. Verifica pelo EventGroup se tanto o Wi-Fi quanto o Broker MQTT estão conectados
        EventBits_t bits_rede = xEventGroupGetBits(params->net_event_group);
        bool rede_pronta = ((bits_rede & (NET_WIFI_CONNECTED_BIT | NET_MQTT_CONNECTED_BIT)) ==
                            (NET_WIFI_CONNECTED_BIT | NET_MQTT_CONNECTED_BIT));

        TickType_t agora = xTaskGetTickCount();
        // Publica apenas se a rede estiver online e o intervalo configurado (12 s) já tiver decorrido.
        if (rede_pronta && ((agora - ultimo_envio) >= pdMS_TO_TICKS(params->periodo_publicacao_ms))) {
            // Drena a fila FIFO até obter o pacote mais recente disponível para publicação
            bool tem_dado = false;
            while (xQueueReceive(params->fila_telemetria_mqtt, &pacote_pub, 0) == pdTRUE) {
                tem_dado = true;
            }

            if (tem_dado) { // Envia os dados aos feeds da Adafruit IO e atualiza o timestamp em caso de sucesso.
                if (mqtt_publicar_telemetria(
                        pacote_pub.sensores.temp_ambiente,
                        pacote_pub.sensores.umidade,
                        pacote_pub.sensores.luminosidade,
                        pacote_pub.sensores.temp_interna,
                        pacote_pub.alarme_ativo) == ESP_OK) {
                    ultimo_envio = agora;
                }
            }
        }
    }
}

/* Varredura determinística de botões físicos e tratamento da ISR do BTN5,
  aplicando debounce e enviando eventos unificados para a fila_eventos_botoes.
*/
static void vTaskVarreduraBotoes(void *pvParameters) {
    param_task_botoes_t *params = (param_task_botoes_t *)pvParameters; // Recupera os parâmetros da task de botões.
    uint32_t io_num = 0;

    // Estados anteriores dos botões (true = solto/nível alto, false = pressionado/nível baixo) para detecção de borda
    bool prev_btn1 = true, prev_btn2 = true, prev_btn3 = true, prev_btn4 = true, prev_btn6 = true;

    ESP_LOGI(TAG_BT, "Task de Botoes iniciada (Scan: %lu ms)", (unsigned long)params->periodo_scan_ms);

    while (true) {
        // 1. Verifica evento assíncrono vindo da ISR do BTN5 (ESC)
        if (xQueueReceive(params->fila_isr_btn5, &io_num, 0) == pdTRUE) {
            vTaskDelay(pdMS_TO_TICKS(40)); // Aguarda 40 ms para filtrar ruído mecânico de contato (debounce).
            if (gpio_get_level(BTN5) == 0) { // Confirma se o botão permanece pressionado após o debounce.
                evento_botao_t evt = EVT_BTN5_ESC;
                xQueueSend(params->fila_eventos_botoes, &evt, 0); // Envia evento ESC para a task de IHM.
                while (gpio_get_level(BTN5) == 0) { // Aguarda o usuário soltar o botão para não disparar múltiplos comandos.
                    vTaskDelay(pdMS_TO_TICKS(10));
                }
                xQueueReset(params->fila_isr_btn5); // Limpa eventuais repiques residuais acumulados na fila da ISR.
            }
        }

        // 2. Leitura com detecção de borda de descida (transição de solto 'true' para pressionado 'false') dos demais botões
        bool cur_btn1 = (gpio_get_level(BTN1) != 0);
        bool cur_btn2 = (gpio_get_level(BTN2) != 0);
        bool cur_btn3 = (gpio_get_level(BTN3) != 0);
        bool cur_btn4 = (gpio_get_level(BTN4) != 0);
        bool cur_btn6 = (gpio_get_level(BTN6) != 0);

        evento_botao_t evt_detectado = EVT_BTN_NONE;

        if (prev_btn1 && !cur_btn1) {
            evt_detectado = EVT_BTN1_UP;    // Borda de descida no BTN1 (Cima).
        } else if (prev_btn2 && !cur_btn2) {
            evt_detectado = EVT_BTN2_DEC;   // Borda de descida no BTN2 (Decrementar).
        } else if (prev_btn3 && !cur_btn3) {
            evt_detectado = EVT_BTN3_INC;   // Borda de descida no BTN3 (Incrementar).
        } else if (prev_btn4 && !cur_btn4) {
            evt_detectado = EVT_BTN4_DOWN;  // Borda de descida no BTN4 (Baixo).
        } else if (prev_btn6 && !cur_btn6) {
            evt_detectado = EVT_BTN6_ENTER; // Borda de descida no BTN6 (Enter/Confirmar).
        }

        // Atualiza os estados anteriores para o próximo ciclo de varredura.
        prev_btn1 = cur_btn1;
        prev_btn2 = cur_btn2;
        prev_btn3 = cur_btn3;
        prev_btn4 = cur_btn4;
        prev_btn6 = cur_btn6;

        if (evt_detectado != EVT_BTN_NONE) { // Se algum botão foi pressionado neste ciclo, publica o evento na fila unificada.
            xQueueSend(params->fila_eventos_botoes, &evt_detectado, 0);
        }

        vTaskDelay(pdMS_TO_TICKS(params->periodo_scan_ms)); // Aguarda o intervalo de varredura (30 ms).
    }
}

/* Gerencia a gravação não-bloqueante de logs no sistema de arquivos LittleFS.
  Notas: bloqueia eficientemente aguardando o Semáforo Binário disparado pela IHM,
  lê a telemetria via xQueuePeek e devolve o status via Semáforo de Conclusão.
*/
static void vTaskArmazenamentoLittleFS(void *pvParameters) {
    param_task_littlefs_t *params = (param_task_littlefs_t *)pvParameters; // Recupera os parâmetros da task de armazenamento.
    pacote_telemetria_t pacote_fs = {0};

    ESP_LOGI(TAG_FS, "Task LittleFS aguardando solicitacoes via Semaforo Binario...");

    while (true) {
        // Suspende a task sem consumir CPU (portMAX_DELAY) até que a IHM dispare o semáforo de gravação.
        if (xSemaphoreTake(params->sem_solicitar_gravacao, portMAX_DELAY) == pdTRUE) {
            // Espia (peek) a amostra mais recente da mailbox sem consumi-la, preservando o dado para o display.
            if (xQueuePeek(params->fila_telemetria_display, &pacote_fs, pdMS_TO_TICKS(100)) == pdTRUE) {
                esp_err_t res = escreverVariaveisLittleFS(
                    pacote_fs.sensores.luminosidade,
                    pacote_fs.sensores.temp_interna,
                    pacote_fs.sensores.temp_ambiente,
                    pacote_fs.sensores.umidade
                );
                if (res == ESP_OK) {
                    lerVariaveisLittleFS(); // Envia todo o conteúdo atualizado do arquivo para o monitor serial.
                }
                *(params->ultimo_status_fs) = res; // Registra o status final da operação.
            } else {
                *(params->ultimo_status_fs) = ESP_ERR_TIMEOUT; // Falha caso ainda não exista nenhuma leitura na mailbox.
            }

            // Sinaliza para a Task de IHM que a escrita em Flash terminou para atualizar a tela de feedback.
            xSemaphoreGive(params->sem_gravacao_concluida);
        }
    }
}

/* Interface Homem-Máquina (IHM) e Máquina de Estados das Telas no Display OLED.
 Notas: protege o acesso ao OLED com Mutex, consome eventos da fila de botões e
 reage aos bits do EventGroup disparados pelo Software Timer de refresh.
*/
static void vTaskInterfaceOLED(void *pvParameters) {

    param_task_ihm_t *params = (param_task_ihm_t *)pvParameters; // Recupera os parâmetros da task de interface.

    int sistON = 0;                    // Estado da máquina de telas -> 0: Tela Inicial, 1: Menu, 2: Subtela Ação, 3: Gravação FS.
    int item_selecionado = 0;          // Índice do item selecionado no menu principal (0 a 4).
    evento_botao_t evt = EVT_BTN_NONE; // Variável que recebe os comandos da fila de botões.
    pacote_telemetria_t pacote_tela = {0};

    ESP_LOGI(TAG_UI, "Task IHM OLED iniciada.");

    while (true) {
        // 1. Aguarda até 100 ms por um evento de botão na fila (evita busy-waiting)
        bool recebeu_botao = (xQueueReceive(params->fila_eventos_botoes, &evt, pdMS_TO_TICKS(100)) == pdTRUE);

        // 2. Verifica e limpa atomicamente se o Software Timer disparou o bit de atualização periódica da tela
        EventBits_t sys_bits = xEventGroupClearBits(params->sys_event_group, SYS_EVT_ATUALIZAR_OLED_BIT);
        bool timer_refresh = ((sys_bits & SYS_EVT_ATUALIZAR_OLED_BIT) != 0);

        if (!recebeu_botao && !timer_refresh) {
            continue; // Se não houve clique nem disparo do timer, volta a aguardar sem redesenhar o OLED.
        }

        // Copia a leitura mais recente disponível na fila mailbox sem removê-la
        xQueuePeek(params->fila_telemetria_display, &pacote_tela, 0);

        // Obtém os limites máximos atuais protegidos por Mutex
        int max_lum = LUMIN_MAX_INICIAL;
        float max_temp = TEMP_AMB_MAX_INICIAL;
        float max_umid = UMIDADE_MAX_INICIAL;

        if (xSemaphoreTake(params->estado_cfg->mutex_config, pdMS_TO_TICKS(50)) == pdTRUE) {
            max_lum  = params->estado_cfg->limMaxLumi;
            max_temp = params->estado_cfg->limMaxTemp;
            max_umid = params->estado_cfg->limMaxUmid;
            xSemaphoreGive(params->estado_cfg->mutex_config);
        }

        // 3. Processamento de Eventos de Botão (Transições da Máquina de Estados)
        if (recebeu_botao) {
            if (evt == EVT_BTN5_ESC) { // Botão ESC retorna um nível na hierarquia de telas.
                ESP_LOGI(TAG_UI, "Evento BTN5 (ESC) | Estado atual: %d", sistON);
                if (sistON == 3) {
                    sistON = 2; // Sai da confirmação de gravação e volta para a tela de monitoramento.
                } else if (sistON == 2) {
                    sistON = 1; // Sai da subtela ativa e volta para o menu principal.
                } else if (sistON == 1) {
                    sistON = 0; // Sai do menu principal e volta para a tela inicial de boas-vindas.
                }
            } else if (sistON == 0 && evt == EVT_BTN6_ENTER) {
                sistON = 1; // Entra no menu principal a partir da tela inicial.
            } else if (sistON == 1) { // Navegação dentro do Menu Principal:
                if (evt == EVT_BTN1_UP) {
                    item_selecionado = (item_selecionado - 1 + TOTAL_ITENS) % TOTAL_ITENS; // Move cursor para cima (circular).
                } else if (evt == EVT_BTN4_DOWN) {
                    item_selecionado = (item_selecionado + 1) % TOTAL_ITENS;               // Move cursor para baixo (circular).
                } else if (evt == EVT_BTN6_ENTER) {
                    sistON = 2; // Entra na subtela correspondente ao item selecionado.
                }
            } else if (sistON == 2) { // Ações dentro das Subtelas:
                if (item_selecionado == 0 && evt == EVT_BTN6_ENTER) {
                    // Na tela de Monitoramento Geral, BTN6 dispara a gravação das variáveis no LittleFS
                    sistON = 3;
                    if (xSemaphoreTake(params->mutex_oled, pdMS_TO_TICKS(200)) == pdTRUE) {
                        ssd1306_clear_screen(params->oled_dev, false);
                        ssd1306_contrast(params->oled_dev, 0xFF);
                        ssd1306_display_text(params->oled_dev, 0, "-ARM. DE DADOS -", 16, true);
                        ssd1306_display_text(params->oled_dev, 2, "Gravando dados  ", 16, false);
                        ssd1306_display_text(params->oled_dev, 3, "em LittleFS...  ", 16, false);
                        xSemaphoreGive(params->mutex_oled);
                    }

                    // Dispara a Task LittleFS via Semáforo Binário
                    xSemaphoreGive(params->sem_solicitar_gravacao);

                    // Aguarda até 2 segundos pela confirmação de término da escrita na Flash
                    bool ok_sem = (xSemaphoreTake(params->sem_gravacao_concluida, pdMS_TO_TICKS(2000)) == pdTRUE);

                    if (xSemaphoreTake(params->mutex_oled, pdMS_TO_TICKS(200)) == pdTRUE) {
                        if (ok_sem && (*(params->ultimo_status_fs) == ESP_OK)) {
                            ssd1306_display_text(params->oled_dev, 5, "Dados Salvos e  ", 16, false);
                            ssd1306_display_text(params->oled_dev, 6, "Enviados Serial!", 16, false);
                        } else {
                            ssd1306_display_text(params->oled_dev, 5, "Erro ao gravar  ", 16, false);
                            ssd1306_display_text(params->oled_dev, 6, "no LittleFS!    ", 16, false);
                        }
                        ssd1306_display_text(params->oled_dev, 7, "BT5(ESC) Voltar ", 16, true);
                        xSemaphoreGive(params->mutex_oled);
                    }
                    continue; // Mantém a tela estática de resultado até que o usuário pressione ESC.
                } else if (item_selecionado >= 1 && item_selecionado <= 3 &&
                           (evt == EVT_BTN2_DEC || evt == EVT_BTN3_INC)) {
                    // Nas telas de ajuste (1=Lumi, 2=Temp, 3=Umid), BTN2 decrementa e BTN3 incrementa os limites sob Mutex
                    int delta = (evt == EVT_BTN3_INC) ? 1 : -1;
                    if (xSemaphoreTake(params->estado_cfg->mutex_config, pdMS_TO_TICKS(50)) == pdTRUE) {
                        if (item_selecionado == 1) {
                            int novo = params->estado_cfg->limMaxLumi + (delta * 5); // Passo de 5% para luminosidade.
                            if (novo >= LUMIN_LIM_INF && novo <= LUMIN_LIM_SUP) {
                                params->estado_cfg->limMaxLumi = novo;
                            }
                            max_lum = params->estado_cfg->limMaxLumi;
                        } else if (item_selecionado == 2) {
                            float novo = params->estado_cfg->limMaxTemp + (delta * 1.0f); // Passo de 1.0 °C para temperatura.
                            if (novo >= TEMP_AMB_LIM_INF && novo <= TEMP_AMB_LIM_SUP) {
                                params->estado_cfg->limMaxTemp = novo;
                            }
                            max_temp = params->estado_cfg->limMaxTemp;
                        } else if (item_selecionado == 3) {
                            float novo = params->estado_cfg->limMaxUmid + (delta * 5.0f); // Passo de 5% para umidade.
                            if (novo >= UMIDADE_LIM_INF && novo <= UMIDADE_LIM_SUP) {
                                params->estado_cfg->limMaxUmid = novo;
                            }
                            max_umid = params->estado_cfg->limMaxUmid;
                        }
                        xSemaphoreGive(params->estado_cfg->mutex_config);
                    }
                }
            }
        }

        // 4. Renderização no OLED protegida por Mutex (evita colisão no barramento I2C)
        if (sistON == 3) {
            continue; // Não sobrescreve a tela estática de confirmação de gravação durante o refresh do timer.
        }

        if (xSemaphoreTake(params->mutex_oled, pdMS_TO_TICKS(150)) == pdTRUE) {
            if (sistON == 0 && recebeu_botao) {
                menuInit(); // Redesenha a tela inicial quando o usuário retorna ao estado 0.
            } else if (sistON == 1 && recebeu_botao) {
                render_menu_selecao(params->oled_dev, item_selecionado); // Atualiza o cursor no menu principal.
            } else if (sistON == 2) {
                // Recalcula o status de alarme em tempo real caso o usuário tenha acabado de alterar algum limite
                pacote_tela.lim_max_lumi = max_lum;
                pacote_tela.lim_max_temp = max_temp;
                pacote_tela.lim_max_umid = max_umid;
                pacote_tela.alarme_ativo = verificar_limites_gauges(
                    &pacote_tela.sensores, max_lum, max_temp, max_umid
                );

                // Renderiza a subtela ativa (atualizada tanto por clique quanto pelo timer de 1 s)
                switch (item_selecionado) {
                    case 0:
                        render_display_monitoramento(params->oled_dev, &pacote_tela);
                        break;
                    case 1:
                        render_ajuste_lumi(params->oled_dev, pacote_tela.sensores.luminosidade, max_lum);
                        break;
                    case 2:
                        render_ajuste_temp(params->oled_dev, pacote_tela.sensores.temp_ambiente, max_temp);
                        break;
                    case 3:
                        render_ajuste_umid(params->oled_dev, pacote_tela.sensores.umidade, max_umid);
                        break;
                    case 4:
                        render_status_wifi(params->estado_cfg);
                        break;
                    default:
                        break;
                }
            }
            xSemaphoreGive(params->mutex_oled);
        }
    }
}

// *********************************************************************** 07. Rotina Pricipal (app_main).

void app_main(void) {

    ESP_LOGI(TAG_MAIN, "=== INICIANDO STATION IOT (FREERTOS + ADAFRUIT IO) ===");

    // 1. Inicialização de Periféricos, Sensores, OLED e LittleFS
    configMCU();           // Configura GPIOs dos LEDs, botões, interrupção do BTN5, PWM e timer do buzzer.
    initSensoresStation(); // Inicializa ADC1 (LDR) e sensor de temperatura interno do ESP32-S2.
    configDiplayOLED();    // Inicializa barramento I2C e controlador OLED SSD1306 (128x64).
    initLittleFS();        // Monta partição LittleFS na memória Flash e cria seu Mutex interno.
    menuInit();            // Exibe a tela inicial de boas-vindas no display OLED.

    // 2. Criação dos Objetos de Sincronização e Comunicação do FreeRTOS
    g_estado_sistema.mutex_config = xSemaphoreCreateMutex(); // Mutex para proteção dos limites e estados RGB.
    SemaphoreHandle_t mutex_oled  = xSemaphoreCreateMutex(); // Mutex para proteção do barramento I2C do OLED.

    SemaphoreHandle_t sem_solicitar_fs = xSemaphoreCreateBinary(); // Semáforo para disparar gravação na Flash.
    SemaphoreHandle_t sem_concluido_fs = xSemaphoreCreateBinary(); // Semáforo para confirmar conclusão da gravação.

    QueueHandle_t fila_telemetria_mqtt    = xQueueCreate(5, sizeof(pacote_telemetria_t)); // Fila FIFO para buffer de envio MQTT.
    QueueHandle_t fila_telemetria_display = xQueueCreate(1, sizeof(pacote_telemetria_t)); // Mailbox de 1 posição para a tela.
    QueueHandle_t fila_comandos_rgb       = xQueueCreate(8, sizeof(comando_rgb_t));       // Fila para comandos RGB vindos do broker.

    EventGroupHandle_t net_event_group = xEventGroupCreate(); // EventGroup para sincronizar conexão Wi-Fi e MQTT.
    g_sys_event_group                  = xEventGroupCreate(); // EventGroup para eventos internos (refresh OLED e alarme).

    // Cria Software Timer periódico (auto-reload = pdTRUE) de 1000 ms para atualização das telas dinâmicas
    TimerHandle_t timer_refresh_oled = xTimerCreate(
        "TimerOledRefresh",
        pdMS_TO_TICKS(INTERVALO_REFRESH_OLED_MS),
        pdTRUE,
        NULL,
        vTimerRefreshOledCallback
    );

    // Validação crítica: verifica se todos os objetos do kernel FreeRTOS foram alocados na heap
    if (g_estado_sistema.mutex_config == NULL || mutex_oled == NULL ||
        sem_solicitar_fs == NULL || sem_concluido_fs == NULL ||
        fila_telemetria_mqtt == NULL || fila_telemetria_display == NULL ||
        fila_comandos_rgb == NULL || net_event_group == NULL ||
        g_sys_event_group == NULL || timer_refresh_oled == NULL) {
        ESP_LOGE(TAG_MAIN, "Erro critico ao alocar recursos do FreeRTOS!");
        return;
    }

    // 3. Inicializa Wi-Fi e MQTT passando EventGroup e Fila de Comandos RGB
    wifi_mqtt_init(NULL, net_event_group, fila_comandos_rgb);

    // 4. Estruturas de Parâmetros Estáticas (permanecem válidas na memória durante toda a execução)
    static param_task_sensores_t params_sensores;
    params_sensores.fila_telemetria_mqtt    = fila_telemetria_mqtt;
    params_sensores.fila_telemetria_display = fila_telemetria_display;
    params_sensores.sys_event_group         = g_sys_event_group;
    params_sensores.estado_cfg              = &g_estado_sistema;
    params_sensores.periodo_leitura_ms      = INTERVALO_LEITURA_MS;

    static param_task_mqtt_t params_mqtt;
    params_mqtt.fila_telemetria_mqtt  = fila_telemetria_mqtt;
    params_mqtt.fila_comandos_rgb     = fila_comandos_rgb;
    params_mqtt.net_event_group       = net_event_group;
    params_mqtt.estado_cfg            = &g_estado_sistema;
    params_mqtt.periodo_publicacao_ms = INTERVALO_PUBLICACAO_MS;

    static param_task_botoes_t params_botoes;
    params_botoes.fila_isr_btn5       = fila_BTN5;
    params_botoes.fila_eventos_botoes = fila_EventosBotoes;
    params_botoes.periodo_scan_ms     = INTERVALO_VARREDURA_BT_MS;

    static param_task_littlefs_t params_littlefs;
    params_littlefs.sem_solicitar_gravacao  = sem_solicitar_fs;
    params_littlefs.sem_gravacao_concluida  = sem_concluido_fs;
    params_littlefs.fila_telemetria_display = fila_telemetria_display;
    params_littlefs.ultimo_status_fs        = &g_status_gravacao_fs;

    static param_task_ihm_t params_ihm;
    params_ihm.oled_dev                = &dev;
    params_ihm.mutex_oled              = mutex_oled;
    params_ihm.fila_eventos_botoes     = fila_EventosBotoes;
    params_ihm.fila_telemetria_display = fila_telemetria_display;
    params_ihm.sys_event_group         = g_sys_event_group;
    params_ihm.sem_solicitar_gravacao  = sem_solicitar_fs;
    params_ihm.sem_gravacao_concluida  = sem_concluido_fs;
    params_ihm.ultimo_status_fs        = &g_status_gravacao_fs;
    params_ihm.estado_cfg              = &g_estado_sistema;

    // 5. Criação das Tasks FreeRTOS com prioridades escalonadas (maior número = maior prioridade) e passagem de parâmetros
    xTaskCreate(vTaskVarreduraBotoes,      "TaskBotoes",   2560, &params_botoes,   5, NULL); // Prioridade 5: resposta imediata aos botões.
    xTaskCreate(vTaskAquisicaoSensores,    "TaskSensores", 3072, &params_sensores, 4, NULL); // Prioridade 4: leitura periódica determinística.
    xTaskCreate(vTaskComunicacaoMQTT,      "TaskMQTT",     4096, &params_mqtt,     4, NULL); // Prioridade 4: telemetria e comandos remotos.
    xTaskCreate(vTaskInterfaceOLED,        "TaskIHM_OLED", 4096, &params_ihm,      3, NULL); // Prioridade 3: atualização visual da IHM.
    xTaskCreate(vTaskArmazenamentoLittleFS,"TaskLittleFS", 4096, &params_littlefs, 2, NULL); // Prioridade 2: gravação em Flash sob demanda.

    // 6. Inicia o Software Timer periódico para atualização automática do OLED
    xTimerStart(timer_refresh_oled, 0);

    ESP_LOGI(TAG_MAIN, "Todas as tasks, filas, semaforos, event groups e timers ativos!");
}

//#.
