
#ifndef WIFI_MQTT_H
#define WIFI_MQTT_H

//## Inclusão das Bibliotecas.

// Bibliotecas Padrão.

#include <stdbool.h> // suporte ao tipo de dado booleano padrão em C (bool, true, false).
#include <stddef.h>  // definições padrão de tipos e tamanhos (como size_t e NULL).

// Bibliotecas do ESP32.

#include "esp_err.h" // inclui os tipos e códigos padrão de retorno de erro do ESP-IDF (ex.: esp_err_t, ESP_OK).

// Bibliotecas do FreeRTOS.

#include "freertos/FreeRTOS.h"     // definições fundamentais do sistema operacional de tempo real (FreeRTOS).
#include "freertos/queue.h"        // funções para filas (queues): para comunicação segura entre tarefas e interrupções.
#include "freertos/event_groups.h" // funções para grupos de eventos (flags de bits): para sincronização de múltiplos estados.

//## Credenciais de Acesso à Rede Wi-Fi.

#define WIFI_SSID    "xxxx" // define o nome (SSID) da rede Wi-Fi à qual o ESP32-S2 irá se conectar.
#define WIFI_PASS    "xxxx"         // define a senha de autenticação da rede Wi-Fi.

//## Configurações do Broker MQTT (Adafruit IO).

#define AIO_BROKER_URI    "mqtt://io.adafruit.com:1883"      // endereço URI e porta padrão (1883 sem TLS) do broker Adafruit IO.
#define AIO_USERNAME      "xxxx"                  // nome do usuário da conta na plataforma Adafruit IO.
#define AIO_KEY           "xxxx" // chave secreta de autenticação (AIO Key) usada como senha no MQTT.

//## Definição dos Tópicos / Feeds MQTT (padrão Adafruit IO: <usuario>/feeds/<nome-do-feed>).

// Tópicos de assinatura (subscribe - comandos recebidos da nuvem para atuar nos LEDs RGB).
#define TOPIC_LED_RED      AIO_USERNAME "/feeds/led-red"   // tópico MQTT para controle remoto do LEDR.
#define TOPIC_LED_GREEN    AIO_USERNAME "/feeds/led-green" // tópico MQTT para controle remoto do LEDG.
#define TOPIC_LED_BLUE     AIO_USERNAME "/feeds/led-blue"  // tópico MQTT para controle remoto do LEDB.

// Tópicos de Publicação (Publish - telemetria dos sensores enviada para a nuvem).
#define TOPIC_TEMP_AMB        AIO_USERNAME "/feeds/temp-ambiente" // tópico MQTT para envio da temperatura ambiente (°C).
#define TOPIC_UMIDADE         AIO_USERNAME "/feeds/umidade"       // tópico MQTT para envio da umidade relativa do ar (%).
#define TOPIC_LUMINOSIDADE    AIO_USERNAME "/feeds/luminosidade"  // tópico MQTT para envio do nível de luminosidade (%).

// Tópicos de Publicação de Status/Alarmes do Sistema.
#define TOPIC_IND_TEMP_INT    AIO_USERNAME "/feeds/temp-interna" // tópico MQTT para envio da temperatura interna do chip ESP32-S2.
#define TOPIC_IND_BUZZER      AIO_USERNAME "/feeds/buzzer"       // tópico MQTT para sinalizar o estado do alarme sonoro (buzzer).

//## Flags de Sincronização do EventGroup de Rede.

#define NET_WIFI_CONNECTED_BIT    BIT0 // bit 0: sinaliza que a conexão Wi-Fi foi estabelecida e um endereço IP foi obtido.
#define NET_MQTT_CONNECTED_BIT    BIT1 // bit 1: sinaliza que o cliente conectou-se com sucesso ao broker MQTT da Adafruit IO.

//## Estruturas e Tipos de Dados.

// Estrutura de comando RGB recebida via MQTT e enviada por fila para a Task de atuação.
typedef struct {  // define o pacote de dados que representa uma ordem de acionamento de LED vinda da nuvem.
    char channel; // identifica qual canal de cor deve ser alterado ('R', 'G' ou 'B').
    bool state;   // define o estado lógico desejado para o canal (true = ligado / ON, false = desligado / OFF).
} comando_rgb_t;  // nome do tipo estruturado definido.

// Ponteiro de função para callback opcional acionado quando um comando RGB chega do broker.
typedef void (*rgb_mqtt_callback_t)( char channel , bool state ); // define a assinatura de uma função de retorno (callback) para eventos RGB.

//## Protótipos das Funções de Rede e MQTT.

void wifi_mqtt_init( rgb_mqtt_callback_t cb , EventGroupHandle_t net_event_group ,
                     QueueHandle_t fila_rgb ); // inicializa a pilha TCP/IP, Wi-Fi e o cliente MQTT.

bool wifi_is_connected ( void ); // consulta o estado atual da conexão sem fio (Wi-Fi).
bool mqtt_is_connected ( void ); // consulta o estado atual da sessão com o broker MQTT.

void wifi_get_ip_str ( char *buf , size_t max_len ); // obtém o endereço IPv4 atribuído à interface Station em formato texto.
esp_err_t mqtt_publicar_telemetria ( float temp_amb , float umidade , int luminosidade ,
                                     float temp_int , bool alarme_ativo ); // envia os dados lidos dos sensores e status de alarme para os feeds MQTT.

#endif // WIFI_MQTT_H

//#.
