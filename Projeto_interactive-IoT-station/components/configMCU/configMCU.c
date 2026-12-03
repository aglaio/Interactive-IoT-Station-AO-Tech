
//## Inclusão das Bibliotecas.

#include "configMCU.h" // mapeamento de hardware, definições de PWM, filas e protótipos do MCU.
#include "esp_log.h"   // sistema de registro de mensagens (logging) para depuração no monitor serial.

//## Variáveis Globais e Handles do FreeRTOS.

static const char *TAG_MCU = "configMCU"; // etiqueta (tag) de identificação deste módulo nos logs do ESP-IDF.

QueueHandle_t fila_BTN5 = NULL;            // handle da fila que recebe os eventos da interrupção do botão BTN5.
QueueHandle_t fila_EventosBotoes = NULL;   // handle da fila unificada que transporta eventos de todos os botões.
SemaphoreHandle_t semaforo_Buzzer = NULL;  // handle do Mutex usado para sincronizar o acesso concorrente ao buzzer.
TimerHandle_t timer_DesligarBuzzer = NULL; // handle do temporizador por software (FreeRTOS) que desliga o buzzer.

//## Tasks, Callbacks e Sub-rotinas.

/* Callback do Software Timer do FreeRTOS para desligar o buzzer de forma assíncrona
   sem bloquear nenhuma task com vTaskDelay(). */
static void vTimerDesligarBuzzerCallback ( TimerHandle_t xTimer ) {

    (void)xTimer; // suprime o aviso do compilador (unused parameter) já que o ponteiro do timer não é utilizado internamente.

    // verifica se o Mutex existe e tenta obtê-lo (aguardando no máximo 10[ms]) antes de alterar o hardware PWM.
    if ( semaforo_Buzzer != NULL && xSemaphoreTake(semaforo_Buzzer, pdMS_TO_TICKS(10)) == pdTRUE) {
        ledc_set_duty(LEDC_MODE, LEDC_CH_BZR, 0); // zera o ciclo de trabalho (duty cycle = 0%) para silenciar o buzzer.
        ledc_update_duty(LEDC_MODE, LEDC_CH_BZR); // aplica imediatamente o novo valor de duty cycle no canal PWM do buzzer.
        xSemaphoreGive(semaforo_Buzzer);          // libera o Mutex para que outras tasks possam acionar o buzzer futuramente.
    }
}
// end vTimerDesligarBuzzerCallback().

/* Sub-rotina de Serviço de Interrupção (ISR) executada na memória IRAM.
   Nota: acionada na borda de descida (pressionamento) do pino BTN5. */
void IRAM_ATTR gpio_isr_handler ( void *arg ) {

    uint32_t gpio_num = (uint32_t)arg;             // converte o argumento genérico recebido para o número do pino GPIO que gerou a interrupção.
    BaseType_t xHigherPriorityTaskWoken = pdFALSE; // flag de controle do FreeRTOS para indicar se alguma task de maior prioridade foi acordada.

    if (fila_BTN5 != NULL) { // verifica se a fila de eventos do BTN5 já foi devidamente criada.
        // envia o número do pino para a fila de forma segura a partir de uma interrupção (ISR).
        xQueueSendFromISR(fila_BTN5, &gpio_num, &xHigherPriorityTaskWoken);
    }
    if (xHigherPriorityTaskWoken == pdTRUE) { // verifica se o envio para a fila desbloqueou uma task mais prioritária que a atual.
        portYIELD_FROM_ISR();                 // solicita troca imediata de contexto (preempção) ao sair da interrupção.
    }
}
// end gpio_isr_handler().

/* Configuração do canal PWM (LEDC) para o Buzzer.
   Notas: ... */
void configPWM_LEDs ( void ) {

    // Estrutura de configuração da base de tempo (Timer) do periférico LEDC.
    ledc_timer_config_t ledc_timer = {
        .speed_mode      = LEDC_MODE,      // define o modo de operação (baixa velocidade).
        .duty_resolution = LEDC_DUTY_RES,  // define a resolução do ciclo de trabalho (10 bits -> 0 a 1023).
        .timer_num       = LEDC_TIMER,     // seleciona o número do timer interno (Timer 0).
        .freq_hz         = LEDC_FREQUENCY, // configura a frequência da onda PWM em 5 kHz (tom audível no buzzer).
        .clk_cfg         = LEDC_AUTO_CLK   // seleciona automaticamente a fonte de clock mais adequada pelo driver.
    };
    ESP_ERROR_CHECK(ledc_timer_config(&ledc_timer)); // Aplica a configuração do timer e verifica se ocorreu algum erro crítico.

    // Estrutura de configuração do canal PWM vinculado ao pino físico do buzzer.
    ledc_channel_config_t ledc_channel = {
        .speed_mode = LEDC_MODE,         // define o mesmo modo de velocidade do timer associado.
        .channel    = LEDC_CH_BZR,       // seleciona o canal PWM dedicado ao buzzer (canal 3).
        .timer_sel  = LEDC_TIMER,        // vincula este canal ao Timer 0 configurado acima.
        .intr_type  = LEDC_INTR_DISABLE, // desabilita interrupções de fade/conclusão do canal PWM.
        .gpio_num   = BZR,               // associa a saída PWM ao pino físico GPIO17 (BZR).
        .duty       = 0,                 // inicia o sinal com duty cycle 0 (buzzer desligado).
        .hpoint     = 0                  // define o ponto de início do pulso PWM no ciclo como 0.
    };
    ESP_ERROR_CHECK(ledc_channel_config(&ledc_channel)); // aplica a configuração do canal PWM e valida o retorno.
}
// end configPWM_LEDs().

/* Configuração e inicialização dos pinos, filas, semáforo e timer do Buzzer.
   Notas: ... */
void configMCU ( void ) {

    //# Configuração dos Pinos de Saída para os LEDs.

    gpio_config_t configLEDs = {
        // cria uma máscara de bits selecionando todos os pinos dos LEDs discretos e RGB simultaneamente.
        .pin_bit_mask = (1ULL << LED1) | (1ULL << LED2) | (1ULL << LEDR) | (1ULL << LEDG) | (1ULL << LEDB),
        .mode         = GPIO_MODE_OUTPUT,      // configura os pinos selecionados como saída digital.
        .pull_up_en   = GPIO_PULLUP_DISABLE,   // desabilita resistor interno de pull-up.
        .pull_down_en = GPIO_PULLDOWN_DISABLE, // desabilita resistor interno de pull-down.
        .intr_type    = GPIO_INTR_DISABLE      // desabilita interrupções nos pinos de saída.
    };
    ESP_ERROR_CHECK(gpio_config(&configLEDs)); // aplica as configurações nos GPIOs dos LEDs.

    // Garante que todos os LEDs iniciem apagados (nível lógico baixo = 0).
    gpio_set_level(LED1, 0); // desliga o LED1 (laranja).
    gpio_set_level(LED2, 0); // desliga o LED2 (verde).
    gpio_set_level(LEDR, 0); // desliga o canal vermelho do LED RGB.
    gpio_set_level(LEDG, 0); // desliga o canal verde do LED RGB.
    gpio_set_level(LEDB, 0); // desliga o canal azul do LED RGB.

    //# Configuração do PWM para o Buzzer.

    configPWM_LEDs(); // chama a sub-rotina que inicializa o timer e o canal PWM do buzzer.

    //# Configuração dos Botões lidos pela Task de Entrada (BTN1, BTN2, BTN3, BTN4, BTN6).

    gpio_config_t configBTNs = {
        // cria máscara de bits para os botões que serão lidos por varredura (polling) na task de entrada.
        .pin_bit_mask = (1ULL << BTN1) | (1ULL << BTN2) | (1ULL << BTN3) | (1ULL << BTN4) | (1ULL << BTN6),
        .mode         = GPIO_MODE_INPUT,       // configura os pinos como entrada digital.
        .pull_up_en   = GPIO_PULLUP_ENABLE,    // habilita pull-up interno (pino em nível alto '1' quando solto e '0' quando pressionado).
        .pull_down_en = GPIO_PULLDOWN_DISABLE, // desabilita resistor de pull-down.
        .intr_type    = GPIO_INTR_DISABLE      // desabilita interrupção por hardware para estes botões.
    };
    ESP_ERROR_CHECK(gpio_config(&configBTNs)); // aplica as configurações nos GPIOs dos botões de varredura.

    //# Configuração do Botão BTN5 (Interrupção Externa na borda de descida).

    gpio_config_t configBTN_INT = {
        .pin_bit_mask = (1ULL << BTN5),        // seleciona apenas o pino do botão BTN5 (ESC / Retornar).
        .mode         = GPIO_MODE_INPUT,       // configura o pino como entrada digital.
        .pull_up_en   = GPIO_PULLUP_ENABLE,    // habilita pull-up interno para manter nível alto em repouso.
        .pull_down_en = GPIO_PULLDOWN_DISABLE, // desabilita resistor de pull-down.
        .intr_type    = GPIO_INTR_NEGEDGE      // configura interrupção na borda de descida (transição de 1 para 0 ao pressionar).
    };
    ESP_ERROR_CHECK(gpio_config(&configBTN_INT)); // aplica a configuração de interrupção no pino BTN5.

    //# Criação dos objetos FreeRTOS do MCU (filas, mutex do buzzer e software timer).

    fila_BTN5 = xQueueCreate(5, sizeof(uint32_t));                 // cria fila com capacidade para 5 eventos de interrupção do BTN5.
    fila_EventosBotoes = xQueueCreate(10, sizeof(evento_botao_t)); // cria fila com capacidade para 10 comandos unificados de botões.
    semaforo_Buzzer = xSemaphoreCreateMutex();                     // cria um mutex para evitar conflito de acesso ao buzzer entre tasks e timer.

    timer_DesligarBuzzer = xTimerCreate(                         // cria o temporizador por software responsável por desligar o buzzer:
        "TimerBuzzer",                                           // nome identificador do timer para depuração.
        pdMS_TO_TICKS(300),                                      // período inicial padrão convertido para ticks (300 ms).
        pdFALSE,                                                 // modo One-shot (executa apenas uma vez a cada disparo, sem auto-reload).
        NULL,                                                    // ID do timer (não utilizado).
        vTimerDesligarBuzzerCallback                             // função de callback executada automaticamente quando o tempo expirar.
    );

    // verifica se todos os recursos dinâmicos do FreeRTOS foram alocados corretamente na memória heap.
    if (fila_BTN5 == NULL || fila_EventosBotoes == NULL || semaforo_Buzzer == NULL || timer_DesligarBuzzer == NULL) {
        ESP_LOGE(TAG_MCU, "Falha ao criar objetos FreeRTOS em configMCU!"); // registra erro grave no log se faltar memória.
    }

    //# Instala o serviço padrão de interrupção de GPIO e vincula o handler ao BTN5.
    ESP_ERROR_CHECK(gpio_install_isr_service(0)); // inicializa o driver de serviço de interrupções por pino individual do ESP-IDF.
    ESP_ERROR_CHECK(gpio_isr_handler_add(BTN5, gpio_isr_handler, (void *)BTN5)); // associa a ISR 'gpio_isr_handler' ao pino BTN5.
}
// end configMCU().

/* Aciona o buzzer de forma NÃO-BLOQUEANTE usando Mutex + Software Timer do FreeRTOS.
   Notas: ... */
void acionarBuzzerNaoBloqueante ( uint32_t duracao_ms ) {

    if (semaforo_Buzzer == NULL || timer_DesligarBuzzer == NULL) { // valida se o Mutex e o Timer foram inicializados antes de tentar utilizá-los.
        return; // aborta a execução com segurança caso os objetos não existam.
    }

    // Tenta obter o Mutex do buzzer aguardando até 20 ms para garantir exclusividade de acesso.
    if (xSemaphoreTake(semaforo_Buzzer, pdMS_TO_TICKS(20)) == pdTRUE) {
        ledc_set_duty(LEDC_MODE, LEDC_CH_BZR, LEDC_MAX_DUTY / 2); // ajusta o duty cycle para 50% (511 de 1023) gerando onda quadrada audível.
        ledc_update_duty(LEDC_MODE, LEDC_CH_BZR);                 // atualiza o hardware PWM para iniciar o som imediatamente.

        xTimerChangePeriod(timer_DesligarBuzzer, pdMS_TO_TICKS(duracao_ms), 0); // atualiza a duração do timer conforme o parâmetro recebido.
        xTimerStart(timer_DesligarBuzzer, 0);                                   // inicia (ou reinicia) a contagem regressiva para desligar o som.

        xSemaphoreGive(semaforo_Buzzer); // libera o Mutex imediatamente sem esperar o som terminar (operação não-bloqueante).
    }
}
// end acionarBuzzerNaoBloqueante().

/* Mantém compatibilidade chamando a versão não-bloqueante via Timer FreeRTOS.
   Notas: ... */
void tocarBuzzer ( uint32_t duracao_ms ) {
    acionarBuzzerNaoBloqueante(duracao_ms); // redireciona a chamada para a função assíncrona baseada em timer.
}
// end tocarBuzzer().

//#.
