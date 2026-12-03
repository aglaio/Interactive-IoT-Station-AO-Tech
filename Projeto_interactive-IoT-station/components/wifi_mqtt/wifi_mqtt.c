
//## Inclusão das Bibliotecas.

#include <stdio.h>              // Inclui funções padrão de formatação de entrada/saída (ex.: snprintf).
#include <string.h>             // Inclui funções para manipulação de strings e blocos de memória (ex.: memcpy, strncmp).
#include <stdlib.h>             // Inclui funções de conversão de tipos e utilitários padrão (ex.: atoi).
#include "freertos/FreeRTOS.h"  // Inclui as definições fundamentais do sistema operacional de tempo real (FreeRTOS).
#include "freertos/task.h"      // Inclui funções de controle e gerenciamento de tarefas (tasks).
#include "esp_system.h"         // Inclui funções gerais de controle e inicialização do sistema ESP32.
#include "esp_wifi.h"           // Inclui o driver oficial de gerenciamento e conexão da interface Wi-Fi.
#include "esp_event.h"          // Inclui o loop de eventos padrão do ESP-IDF para tratar eventos assíncronos de rede.
#include "esp_log.h"            // Inclui o sistema de registro de mensagens (logging) no monitor serial.
#include "nvs_flash.h"          // Inclui o driver de armazenamento não volátil (NVS), exigido pelo Wi-Fi para calibragem/dados.
#include "mqtt_client.h"        // Inclui a biblioteca cliente do protocolo MQTT do ESP-IDF.
#include "wifi_mqtt.h"          // Inclui o cabeçalho deste módulo com credenciais, tópicos, tipos e protótipos.

//## Variáveis Globais e Estados Internos (Encapsulados no Módulo).

static const char *TAG = "WIFI_MQTT"; // Define a etiqueta (tag) de identificação deste módulo nos logs do ESP-IDF.

static rgb_mqtt_callback_t s_rgb_callback = NULL;    // Ponteiro para função de callback opcional acionada ao receber comandos RGB.
static EventGroupHandle_t s_net_event_group = NULL;  // Handle do EventGroup usado para sinalizar estados de Wi-Fi/MQTT às tasks.
static QueueHandle_t s_fila_rgb = NULL;              // Handle da fila FreeRTOS para envio seguro de comandos RGB à task de atuação.
static esp_mqtt_client_handle_t s_mqtt_client = NULL;// Handle da instância ativa do cliente MQTT conectado ao broker.
static bool s_wifi_connected = false;                // Flag interna que indica se a interface Wi-Fi possui conexão e IP válido.
static bool s_mqtt_connected = false;                // Flag interna que indica se a sessão com o broker MQTT está estabelecida.
static char s_ip_str[16] = "0.0.0.0";                // Buffer que armazena o endereço IPv4 atual da placa em formato texto.

//## Tasks, Handlers de Eventos e Sub-rotinas.

/* Sub-rotina auxiliar para interpretar o payload recebido via MQTT como valor booleano.
   Notas: Aceita strings como "ON", "TRUE", "1" (verdadeiro) ou "OFF", "FALSE", "0" (falso), ignorando maiúsculas/minúsculas.
*/
static bool parse_bool_payload(const char *data, int len) {
    char buf[16] = {0}; // Cria buffer local zerado para garantir terminação nula ('\0'), pois payloads MQTT não são strings C nativas.
    // Calcula o tamanho seguro de cópia para evitar estouro de buffer (buffer overflow).
    int copy_len = (len < (int)sizeof(buf) - 1) ? len : ((int)sizeof(buf) - 1);
    memcpy(buf, data, copy_len); // Copia os bytes brutos do payload recebido para o buffer local.

    if (strcasecmp(buf, "ON") == 0 || strcasecmp(buf, "TRUE") == 0) { // Compara sem distinção de caixa se o comando é ligar.
        return true;
    }
    if (strcasecmp(buf, "OFF") == 0 || strcasecmp(buf, "FALSE") == 0) { // Compara sem distinção de caixa se o comando é desligar.
        return false;
    }
    return (atoi(buf) > 0); // Caso seja numérico ("1" ou "0"), converte para inteiro e retorna true se maior que zero.
}
// end parse_bool_payload().

/* Handler de eventos do cliente MQTT.
   Notas: Gerencia conexão, desconexão e recebimento de mensagens nos tópicos assinados (LEDs R, G e B).
*/
static void mqtt_event_handler(void *handler_args, esp_event_base_t base, int32_t event_id, void *event_data) {
    esp_mqtt_event_handle_t event = event_data; // Converte os dados genéricos do evento para a estrutura específica do MQTT.

    switch ((esp_mqtt_event_id_t)event_id) { // Avalia o tipo de evento ocorrido na sessão MQTT.
        case MQTT_EVENT_CONNECTED:           // Evento disparado quando a autenticação com o broker Adafruit IO é concluída:
            s_mqtt_connected = true;         // Atualiza a flag interna indicando broker online.
            if (s_net_event_group != NULL) { // Sinaliza o bit de conexão MQTT no EventGroup global para desbloquear tasks dependentes.
                xEventGroupSetBits(s_net_event_group, NET_MQTT_CONNECTED_BIT);
            }
            ESP_LOGI(TAG, "Conectado ao broker Adafruit IO.");
            // Realiza a inscrição (subscribe) com QoS 0 nos três feeds de controle dos canais RGB.
            esp_mqtt_client_subscribe(s_mqtt_client, TOPIC_LED_RED, 0);
            esp_mqtt_client_subscribe(s_mqtt_client, TOPIC_LED_GREEN, 0);
            esp_mqtt_client_subscribe(s_mqtt_client, TOPIC_LED_BLUE, 0);
            break;

        case MQTT_EVENT_DISCONNECTED:        // Evento disparado quando a conexão com o broker é perdida:
            s_mqtt_connected = false;        // Atualiza a flag interna indicando broker offline.
            if (s_net_event_group != NULL) { // Limpa o bit de conexão MQTT no EventGroup global.
                xEventGroupClearBits(s_net_event_group, NET_MQTT_CONNECTED_BIT);
            }
            ESP_LOGW(TAG, "Desconectado do broker MQTT.");
            break;

        case MQTT_EVENT_DATA: {              // Evento disparado quando uma nova mensagem chega em um tópico assinado:
            bool state = parse_bool_payload(event->data, event->data_len); // Converte o dado recebido para estado booleano (ON/OFF).
            char canal = 0;                  // Inicializa o identificador do canal RGB (0 = tópico não reconhecido).

            // Identifica qual canal de cor corresponde ao tópico recebido (comparando pelo tamanho exato 'topic_len').
            if (strncmp(event->topic, TOPIC_LED_RED, event->topic_len) == 0) {
                canal = 'R';
            } else if (strncmp(event->topic, TOPIC_LED_GREEN, event->topic_len) == 0) {
                canal = 'G';
            } else if (strncmp(event->topic, TOPIC_LED_BLUE, event->topic_len) == 0) {
                canal = 'B';
            }

            if (canal != 0) { // Se o tópico pertencer a um dos canais RGB válidos:
                if (s_fila_rgb != NULL) { // Envia a estrutura de comando para a fila FreeRTOS sem bloquear o handler.
                    comando_rgb_t cmd = { .channel = canal, .state = state };
                    xQueueSend(s_fila_rgb, &cmd, 0);
                }
                if (s_rgb_callback != NULL) { // Se houver função de callback registrada, executa-a diretamente.
                    s_rgb_callback(canal, state);
                }
            }
            break;
        }

        default: // Ignora outros eventos intermediários (como MQTT_EVENT_SUBSCRIBED, MQTT_EVENT_PUBLISHED, etc.).
            break;
    }
}
// end mqtt_event_handler().

/* Sub-rotina interna para configurar e iniciar o cliente MQTT.
   Notas: Chamada automaticamente assim que o ESP32-S2 obtém um endereço IP válido na rede Wi-Fi.
*/
static void mqtt_app_start(void) {
    if (s_mqtt_client != NULL) {
        return; // Evita reinicializar ou duplicar instâncias caso o Wi-Fi sofra queda e reconexão.
    }

    // Configura URI do servidor e credenciais de autenticação da conta Adafruit IO.
    esp_mqtt_client_config_t mqtt_cfg = {
        .broker.address.uri = AIO_BROKER_URI,
        .credentials.username = AIO_USERNAME,
        .credentials.authentication.password = AIO_KEY,
    };

    s_mqtt_client = esp_mqtt_client_init(&mqtt_cfg); // Aloca e inicializa o cliente MQTT com os parâmetros definidos.
    esp_mqtt_client_register_event(s_mqtt_client, ESP_EVENT_ANY_ID, mqtt_event_handler, NULL); // Vincula o handler a todos os eventos MQTT.
    esp_mqtt_client_start(s_mqtt_client); // Inicia a task interna do cliente MQTT e tenta conectar ao broker.
}
// end mqtt_app_start().

/* Handler de eventos das camadas Wi-Fi e IP (TCP/IP).
   Notas: Controla a conexão inicial, reconexão automática em caso de queda e obtenção de IP via DHCP.
*/
static void wifi_event_handler(void *arg, esp_event_base_t event_base, int32_t event_id, void *event_data) {
    if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_STA_START) {
        esp_wifi_connect(); // Inicia a tentativa de associação ao ponto de acesso (AP) assim que o driver Station arranca.
    } else if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_STA_DISCONNECTED) {
        s_wifi_connected = false; // Marca o Wi-Fi como desconectado.
        s_mqtt_connected = false; // Assume que o MQTT também caiu por falta de transporte de rede.
        if (s_net_event_group != NULL) { // Limpa ambas as flags de rede no EventGroup.
            xEventGroupClearBits(s_net_event_group, NET_WIFI_CONNECTED_BIT | NET_MQTT_CONNECTED_BIT);
        }
        snprintf(s_ip_str, sizeof(s_ip_str), "0.0.0.0"); // Reseta a string do endereço IP exibida na interface.
        ESP_LOGW(TAG, "Wi-Fi desconectado. Reconectando...");
        esp_wifi_connect(); // Tenta reconectar automaticamente ao roteador.
    } else if (event_base == IP_EVENT && event_id == IP_EVENT_STA_GOT_IP) {
        ip_event_got_ip_t *event = (ip_event_got_ip_t *)event_data; // Extrai os dados do endereço IP recebido via DHCP.
        s_wifi_connected = true; // Marca o Wi-Fi como conectado e pronto para tráfego IP.
        if (s_net_event_group != NULL) { // Sinaliza o bit de conexão Wi-Fi no EventGroup.
            xEventGroupSetBits(s_net_event_group, NET_WIFI_CONNECTED_BIT);
        }
        snprintf(s_ip_str, sizeof(s_ip_str), IPSTR, IP2STR(&event->ip_info.ip)); // Converte o IP binário para string legível (ex: "192.168.1.10").
        ESP_LOGI(TAG, "Wi-Fi conectado! IP: %s", s_ip_str);
        mqtt_app_start(); // Inicia o cliente MQTT agora que há conectividade com a internet.
    }
}
// end wifi_event_handler().

/* Sub-rotina pública de inicialização da pilha de rede Wi-Fi (modo Station) e vinculação do MQTT. */
void wifi_mqtt_init(rgb_mqtt_callback_t cb, EventGroupHandle_t net_event_group, QueueHandle_t fila_rgb) {
    s_rgb_callback = cb;               // Armazena o ponteiro de callback fornecido pela aplicação.
    s_net_event_group = net_event_group; // Armazena o handle do EventGroup de sincronização de rede.
    s_fila_rgb = fila_rgb;             // Armazena o handle da fila de comandos RGB.

    // Inicializa a partição NVS (Non-Volatile Storage) necessária para o funcionamento do rádio Wi-Fi.
    esp_err_t ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase()); // Apaga e reestrutura a NVS caso esteja cheia ou incompatível.
        ret = nvs_flash_init();
    }
    ESP_ERROR_CHECK(ret);

    ESP_ERROR_CHECK(esp_netif_init());                // Inicializa a camada de abstração de interface de rede (TCP/IP).
    ESP_ERROR_CHECK(esp_event_loop_create_default()); // Cria o loop padrão de eventos do sistema para despachar eventos Wi-Fi/IP.
    esp_netif_create_default_wifi_sta();              // Cria a interface de rede padrão no modo cliente (Station).

    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT(); // Carrega os parâmetros padrão de inicialização do driver Wi-Fi.
    ESP_ERROR_CHECK(esp_wifi_init(&cfg));                // Inicializa o subsistema Wi-Fi com as configurações padrão.

    // Registra os handlers para capturar todos os eventos de Wi-Fi e o evento de obtenção de IP.
    ESP_ERROR_CHECK(esp_event_handler_instance_register(WIFI_EVENT, ESP_EVENT_ANY_ID, &wifi_event_handler, NULL, NULL));
    ESP_ERROR_CHECK(esp_event_handler_instance_register(IP_EVENT, IP_EVENT_STA_GOT_IP, &wifi_event_handler, NULL, NULL));

    // Define as credenciais da rede alvo e o modo mínimo de segurança exigido (WPA2-PSK).
    wifi_config_t wifi_config = {
        .sta = {
            .ssid = WIFI_SSID,
            .password = WIFI_PASS,
            .threshold.authmode = WIFI_AUTH_WPA2_PSK,
        },
    };

    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));               // Configura o rádio para operar apenas como cliente (Station).
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &wifi_config)); // Aplica o SSID e senha na interface Station.
    ESP_ERROR_CHECK(esp_wifi_start());                               // Inicia o driver Wi-Fi (dispara WIFI_EVENT_STA_START).
}
// end wifi_mqtt_init().

/* Retorna o estado atual da conexão Wi-Fi (true se conectado com IP válido). */
bool wifi_is_connected(void) {
    return s_wifi_connected;
}
// end wifi_is_connected().

/* Retorna o estado atual da sessão com o broker MQTT (true se conectado). */
bool mqtt_is_connected(void) {
    return s_mqtt_connected;
}
// end mqtt_is_connected().

/* Copia de forma segura o endereço IPv4 atual para o buffer informado pelo chamador. */
void wifi_get_ip_str(char *buf, size_t max_len) {
    snprintf(buf, max_len, "%s", s_ip_str);
}
// end wifi_get_ip_str().

/* Sub-rotina pública que formata e publica todas as variáveis de telemetria e alarmes nos feeds da Adafruit IO. */
esp_err_t mqtt_publicar_telemetria(float temp_amb, float umidade, int luminosidade,
                                   float temp_int, bool alarme_ativo) {
    if (!s_mqtt_connected || s_mqtt_client == NULL) { // Impede tentativas de publicação caso o broker esteja offline.
        return ESP_FAIL;
    }

    char payload[16]; // Buffer auxiliar para converter valores numéricos em strings antes do envio MQTT.

    // 1. Publica a temperatura ambiente (°C) com 1 casa decimal.
    snprintf(payload, sizeof(payload), "%.1f", temp_amb);
    esp_mqtt_client_publish(s_mqtt_client, TOPIC_TEMP_AMB, payload, 0, 0, 0);

    // 2. Publica a umidade relativa do ar (%) com 1 casa decimal.
    snprintf(payload, sizeof(payload), "%.1f", umidade);
    esp_mqtt_client_publish(s_mqtt_client, TOPIC_UMIDADE, payload, 0, 0, 0);

    // 3. Publica o percentual de luminosidade (inteiro de 0 a 100).
    snprintf(payload, sizeof(payload), "%d", luminosidade);
    esp_mqtt_client_publish(s_mqtt_client, TOPIC_LUMINOSIDADE, payload, 0, 0, 0);

    // 4. Publica indicador binário ("1" ou "0") alertando se a temperatura interna do chip ultrapassou 30.0 °C.
    const char *estado_temp_int = (temp_int > 30.0f) ? "1" : "0";
    esp_mqtt_client_publish(s_mqtt_client, TOPIC_IND_TEMP_INT, estado_temp_int, 0, 0, 0);

    // 5. Publica indicador binário ("1" ou "0") refletindo o estado atual do alarme sonoro (buzzer).
    const char *estado_buzzer = alarme_ativo ? "1" : "0";
    esp_mqtt_client_publish(s_mqtt_client, TOPIC_IND_BUZZER, estado_buzzer, 0, 0, 0);

    // Registra no monitor serial um resumo completo de todos os pacotes enviados ao broker.
    ESP_LOGI(TAG, "MQTT Pub -> TAmb:%.1fC | Umid:%.1f%% | Lum:%d%% | IndTInt:%s (%.1fC) | IndBzr:%s",
             temp_amb, umidade, luminosidade, estado_temp_int, temp_int, estado_buzzer);

    return ESP_OK; // Retorna sucesso após enfileirar todas as publicações no cliente MQTT.
}
// end mqtt_publicar_telemetria().

//#.
