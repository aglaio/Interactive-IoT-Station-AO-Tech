
#ifndef SENSORES_STATION_H
#define SENSORES_STATION_H

//## Inclusão das Bibliotecas.

// Bibliotecas do ESP32.

#include "esp_err.h" // inclui os tipos e códigos padrão de retorno de erro do ESP-IDF (ex.: esp_err_t, ESP_OK).

//## Estruturas de Dados.

// Estrutura para agrupar as leituras dos sensores da IoT Station.
typedef struct {         // define um novo tipo estruturado para consolidar todas as medições ambientais em um único pacote.
    int luminosidade;    // armazena o nível de luminosidade relativa convertido em percentual (0 a 100%).
    float temp_interna;  // armazena a temperatura interna do silício/chip do microcontrolador (°C).
    float temp_ambiente; // armazena a temperatura externa medida pelo sensor DHT11 (°C).
    float umidade;       // armazena a umidade relativa do ar medida pelo sensor DHT11 (%).
} dados_sensores_t;      // nome do tipo estruturado definido (convenção '_t' para tipos).

//## Protótipos das Funções de Aquisição de Dados.

esp_err_t initSensoresStation ( void );                   // configura os periféricos analógicos e sensores na inicialização.
esp_err_t lerSensoresStation ( dados_sensores_t *dados ); // atualiza a estrutura passada por referência com os valores atuais.

#endif // end SENSORES_STATION_H.

//#.
