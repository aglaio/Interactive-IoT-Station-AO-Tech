
//## Inclusão das Bibliotecas.

#include "sensoresStation.h"            // Inclui o cabeçalho com a estrutura 'dados_sensores_t' e os protótipos das funções de leitura.
#include "configMCU.h"                  // Inclui o mapeamento de pinos de hardware do microcontrolador (ex.: pino do DHT11).

#include "esp_log.h"                    // Inclui o sistema de registro de mensagens (logging) para depuração no monitor serial.
#include "esp_adc/adc_oneshot.h"        // Inclui o driver moderno do conversor analógico-digital (ADC) em modo de leitura única (one-shot).
#include "driver/temperature_sensor.h"  // Inclui o driver do sensor de temperatura interno integrado ao silício do ESP32-S2.
#include <dht.h>                        // Inclui a biblioteca de comunicação com sensores digitais da família DHT (DHT11/DHT22).

//## Definição de Constantes e Variáveis Internas.

#define SENSOR_TYPE     DHT_TYPE_DHT11  // Define o modelo específico do sensor ambiental utilizado como DHT11.

static const char *TAG = "Sensores Station"; // Define a etiqueta (tag) de identificação deste módulo nos logs do ESP-IDF.

// Handles encapsulados (privados a este componente)
static temperature_sensor_handle_t sensorTempInterno = NULL; // Handle estático para gerenciar o sensor de temperatura interno do MCU.
static adc_oneshot_unit_handle_t handleADC = NULL;           // Handle estático para gerenciar a unidade ADC1 utilizada pelo LDR.

//## Tasks e Sub-rotinas.

/* Sub-rotina de inicialização dos sensores da IoT Station.
   Notas: Configura a unidade ADC1 (canal 0) para leitura do LDR e habilita o sensor térmico interno do ESP32-S2.
*/
esp_err_t initSensoresStation(void) {
    // 1. Configuração do Periférico ADC1 (Canal 0 -> GPIO01 / LDR)
    adc_oneshot_unit_init_cfg_t selUnitADC1 = {
        .unit_id = ADC_UNIT_1 // Seleciona a unidade física ADC1 do ESP32-S2 (não conflita com o Wi-Fi).
    };
    ESP_ERROR_CHECK(adc_oneshot_new_unit(&selUnitADC1, &handleADC)); // Aloca e inicializa a unidade ADC1 associando-a ao 'handleADC'.

    adc_oneshot_chan_cfg_t configADC1 = {
        .bitwidth = ADC_BITWIDTH_DEFAULT, // Define a resolução nativa máxima (13 bits no ESP32-S2 -> valores de 0 a 8191).
        .atten    = ADC_ATTEN_DB_12       // Configura atenuação de 12 dB para permitir leituras de tensão até ~3.3 V.
    };
    ESP_ERROR_CHECK(adc_oneshot_config_channel(handleADC, ADC_CHANNEL_0, &configADC1)); // Aplica as configurações ao Canal 0 (GPIO01).

    // 2. Configuração do Sensor de Temperatura Interno do MCU
    ESP_LOGI(TAG, "Instalando sensor de temperatura interno (10~50 C)"); // Registra no log a faixa de medição calibrada.
    // Define a faixa esperada de operação entre 10 °C e 50 °C para otimizar a precisão interna do hardware.
    temperature_sensor_config_t configSensorTemp = TEMPERATURE_SENSOR_CONFIG_DEFAULT(10, 50);
    ESP_ERROR_CHECK(temperature_sensor_install(&configSensorTemp, &sensorTempInterno)); // Instala e aloca o driver do sensor térmico.
    ESP_ERROR_CHECK(temperature_sensor_enable(sensorTempInterno));                      // Liga/habilita o sensor para iniciar medições.

    return ESP_OK; // Retorna sucesso após configurar todos os periféricos de aquisição.
}
// end initSensoresStation().

/* Sub-rotina de aquisição e conversão dos dados de todos os sensores.
   Notas: Realiza a leitura do LDR, temperatura interna do chip e DHT11, preenchendo a estrutura passada por ponteiro.
*/
esp_err_t lerSensoresStation(dados_sensores_t *dados) {
    if (dados == NULL) {            // Validação defensiva: verifica se o ponteiro da estrutura destino é válido.
        return ESP_ERR_INVALID_ARG; // Retorna erro de argumento inválido caso o ponteiro seja nulo.
    }

    int adc_raw = 0; // Variável auxiliar para armazenar o valor bruto (0 a 8191) convertido pelo ADC.

    // 1. Leitura do LDR (Luminosidade)
    ESP_ERROR_CHECK(adc_oneshot_read(handleADC, ADC_CHANNEL_0, &adc_raw)); // Executa uma conversão analógica-digital no Canal 0.
    dados->luminosidade = (adc_raw * 100) / 8192;                          // Converte o valor bruto de 13 bits (2^13 = 8192) para percentual (0 a 100%).
    ESP_LOGI(TAG, "LDR -> ADC Raw: %d | Luminosidade: %d%%", adc_raw, dados->luminosidade); // Exibe a leitura bruta e percentual no log.

    // 2. Leitura da Temperatura Interna do ESP32-S2
    ESP_ERROR_CHECK(temperature_sensor_get_celsius(sensorTempInterno, &dados->temp_interna)); // Lê a temperatura do silício em graus Celsius.
    ESP_LOGI(TAG, "MCU -> Temp. Interna: %.2f C", dados->temp_interna);                       // Exibe a temperatura interna no log.

    // 3. Leitura do Sensor DHT11 (Temperatura Ambiente e Umidade)
    // Executa o protocolo single-wire no pino DHT11 para obter umidade relativa (%) e temperatura ambiente (°C).
    esp_err_t res_dht = dht_read_float_data(SENSOR_TYPE, DHT11, &dados->umidade, &dados->temp_ambiente);
    if (res_dht == ESP_OK) { // Se o checksum e a comunicação com o DHT11 forem bem-sucedidos:
        ESP_LOGI(TAG, "DHT11 -> Umidade: %.1f%% | Temp. Ambiente: %.1f C", dados->umidade, dados->temp_ambiente);
    } else {                 // Se houver falha de temporização ou desconexão no DHT11 (não trava o sistema, apenas alerta):
        ESP_LOGW(TAG, "Falha na leitura do sensor DHT11 (%s)", esp_err_to_name(res_dht));
    }

    return res_dht; // Retorna o status da leitura do DHT11 (ESP_OK se tudo ocorreu bem, ou o código de falha do DHT).
}
// end lerSensoresStation().

//#.
