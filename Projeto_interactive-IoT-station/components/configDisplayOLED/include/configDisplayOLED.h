
#ifndef CONFIG_DISPLAY_OLED_H
#define CONFIG_DISPLAY_OLED_H

//## Inclusão das Bibliotecas.

// Bibliotecas Padrão.

#include <string.h>  // funções para manipulação de strings e blocos de memória.
#include <stdbool.h> // suporte ao tipo de dado booleano padrão em C (bool, true, false).

// Bibliotecas do ESP32.

#include "driver/gpio.h" // driver de controle dos pinos de entrada/saída de propósito geral (GPIO) do ESP-IDF.
#include "esp_log.h"     // acesso às funções do logging (monitor serial).

// Bibliotecas do Componente ESP-IDF-SSD1306.

#include "ssd1306.h"       // funções principais do driver controlador do display OLED SSD1306.
#include "font8x8_basic.h" // mapa de caracteres padrão com fonte de 8x8 pixels.

// Componentes Modulares do Projeto.

#include "configMCU.h" // configurações gerais e definições de pinos do microcontrolador do projeto.

//## Definição de Constantes.

#define CONFIG_RST    -1 // pino de reset do display OLED (-1 indica que não há pino físico conectado/usado).

//## Mapeamento de Hardware (Placa Franzininho WiFi LAB01).

// Pinos Conectados ao Display OLED on-Board.

#define OLED_SDA    8 // GPIO08 -> pino de dados SDA do barramento I2C do display OLED.
#define OLED_SCL    9 // GPIO09 -> pino de clock SCL do barramento I2C do display OLED.

//## Variáveis Globais.

extern SSD1306_t dev;     // estrutura principal que guarda o contexto e configurações do display OLED.
extern char lineChar[20]; // buffer global de caracteres usado para formatar linhas de texto no display.

//## Protótipos das Funções: definição de cada função.

void configDiplayOLED ( void ); // configuração dos display OLED.
void menuInit ( void );         // informações do menu inicial.
// sub-rotina de atualização do display com o status do Wi-Fi, IP, MQTT e estado dos LEDs RGB (Adafruit IO).
void oled_exibir_status_wifi ( bool wifi_ok , bool mqtt_ok , const char *ip_str , 
                               bool r , bool g , bool b );

#endif

//#.
