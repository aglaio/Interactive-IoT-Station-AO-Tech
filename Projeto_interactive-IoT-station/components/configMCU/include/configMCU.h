
#ifndef CONFIG_MCU_H // diretiva de pré-processador: verifica se o cabeçalho ainda não foi incluído (evita redefinições).
#define CONFIG_MCU_H // define a macro identificadora deste arquivo de cabeçalho (include guard).

//## Inclusão das Bibliotecas.

// Bibliotecas Padrão.

#include <stdint.h>  // inclui tipos inteiros com largura fixa e portátil (ex.: uint8_t, uint32_t).
#include <stdbool.h> // suporte ao tipo de dado booleano padrão em C (bool, true, false).

// Bibliotecas do ESP32.

#include "driver/gpio.h" // driver de controle dos pinos de entrada/saída de propósito geral (GPIO) do ESP-IDF.
#include "driver/ledc.h" // driver do periférico PWM LEDC do ESP-IDF.

// Bibliotecas do FreeRTOS.

#include "freertos/FreeRTOS.h"     // definições fundamentais do sistema operacional de tempo real (FreeRTOS).
#include "freertos/task.h"         // funções para criação e controle de tarefas (tasks).
#include "freertos/queue.h"        // funções para filas (queues): para comunicação segura entre tarefas e interrupções.
#include "freertos/semphr.h"       // funções para semáforos e mutexes: para sincronização de recursos compartilhados.
#include "freertos/timers.h"       // funções para temporizadores por software gerenciados pelo kernel do FreeRTOS.
#include "freertos/event_groups.h" // funções para grupos de eventos (flags de bits): para sincronização de múltiplos estados.

//## Mapeamento de Hardware (Placa Franzininho WiFi LAB01).

// Pinos Conectados aos Botões on-Board (nível lógico baixo quando pressionados).

#define BTN1    7 // GPIO07 -> botão BT1 (navegação: cima).
#define BTN2    6 // GPIO06 -> botão BT2 (ajuste: decremento).
#define BTN3    5 // GPIO05 -> botão BT3 (ajuste: incremento).
#define BTN4    4 // GPIO04 -> botão BT4 (navegação: baixo).
#define BTN5    3 // GPIO03 -> botão BT5 (ESC / retorno - configurado com interrupção).
#define BTN6    2 // GPIO02 -> botão BT6 (ENTER / confirmação - acesso).

// Pinos Conectados ao LED RGB on-Board.

#define LEDB    12 // GPIO12 -> canal azul (LEDB - luminosidade).
#define LEDG    13 // GPIO13 -> canal verde (LEDG - umidade).
#define LEDR    14 // GPIO14 -> canal vermelho (LEDR - temperatura).

// Pinos Conectados aos LEDs Indicadores da Placa Franzininho WiFi.

#define LED1    21 // GPIO21 -> LED laranja.
#define LED2    33 // GPIO33 -> LED verde.

// Pinos Conectados aos Sensores e Atuadores on-Board.

#define LDR      1 // GPIO01 -> sensor fotoresistor LDR (canal ADC1_CH0).
#define BZR     17 // GPIO17 -> buzzer BZR.
#define DHT11   15 // GPIO15 -> sensor de temperatura e umidade DHT11.

//## Definição de Constantes.

// Configurações do Periférico PWM (LEDC).

#define LEDC_TIMER        LEDC_TIMER_0        // seleciona o Timer 0 do periférico LEDC como base de tempo do PWM.
#define LEDC_MODE         LEDC_LOW_SPEED_MODE // configura o controlador PWM para operar em modo de baixa velocidade (padrão ESP32-S2).
#define LEDC_DUTY_RES     LEDC_TIMER_10_BIT   // define a resolução do ciclo de trabalho (duty cycle) em 10 bits (0 a 1023).
#define LEDC_MAX_DUTY     1023                // valor máximo de duty cycle correspondente à resolução de 10 bits (2^10 - 1).
#define LEDC_FREQUENCY    5000                // define a frequência base do sinal PWM em 5[kHz].
#define LEDC_CH_BZR       LEDC_CHANNEL_3      // associa o canal 3 do periférico LEDC para controlar o buzzer.

// Estrutura de Evento de Botão (enviada via fila de eventos de entrada).

typedef enum {        // define uma enumeração tipada para padronizar os eventos gerados pelos botões.
    EVT_BTN_NONE = 0, // nenhum evento registrado (estado neutro/inicial).
    EVT_BTN1_UP,      // evento gerado pelo BTN1 (navegar para cima).
    EVT_BTN2_DEC,     // evento gerado pelo BTN2 (decrementar).
    EVT_BTN3_INC,     // evento gerado pelo BTN3 (incrementar).
    EVT_BTN4_DOWN,    // evento gerado pelo BTN4 (navegar para baixo).
    EVT_BTN5_ESC,     // evento gerado pelo BTN5 (voltar / cancelar).
    EVT_BTN6_ENTER    // evento gerado pelo BTN6 (confirmar / entrar).
}
evento_botao_t;       // nome do tipo enumerado criado.

//## Variáveis Globais.

// Fila Global para Eventos da ISR do BTN5 e Fila Unificada de Comandos de Botões.

extern QueueHandle_t fila_BTN5;          // recebe os eventos vindos da interrupção (ISR) do BTN5.
extern QueueHandle_t fila_EventosBotoes; // transporta os eventos de todos os botões para a interface.

// Semáforos.

extern SemaphoreHandle_t semaforo_Buzzer; // usado para sincronizar e proteger o acesso ao buzzer.

// Timers de Hardware/RTOS.

extern TimerHandle_t timer_DesligarBuzzer; // handle do timer por software que desliga o buzzer automaticamente.

//## Protótipos das Funções: definição de cada função.

void configMCU ( void );                              // inicializa os GPIOs, interrupções, filas e periféricos do MCU.
void configPWM_LEDs ( void );                         // configura os canais PWM para controle de intensidade dos LEDs/atuadores.
void acionarBuzzerNaoBloqueante(uint32_t duracao_ms); // liga o buzzer e agenda seu desligamento via timer sem travar a task.
void tocarBuzzer ( uint32_t duracao_ms );             // aciona o buzzer de forma síncrona/bloqueante pelo tempo especificado.
void gpio_isr_handler ( void *arg );                  // rotina de tratamento de interrupção (ISR) disparada pelos pinos GPIO configurados.

#endif // encerra o bloco condicional da diretiva #ifndef CONFIG_MCU_H.

//#.
