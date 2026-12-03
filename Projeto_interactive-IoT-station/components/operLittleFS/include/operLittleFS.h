
#ifndef OPER_LITTLEFS_H
#define OPER_LITTLEFS_H

//## Inclusão das Bibliotecas.

// Bibliotecas do ESP32.

#include "esp_err.h" // inclui os tipos e códigos padrão de retorno de erro do ESP-IDF (ex.: esp_err_t, ESP_OK).

// Bibliotecas do FreeRTOS.

#include "freertos/FreeRTOS.h"     // definições fundamentais do sistema operacional de tempo real (FreeRTOS).
#include "freertos/semphr.h"       // funções para semáforos e mutexes: para sincronização de recursos compartilhados.

//## Definição de Constantes e Caminhos do Sistema de Arquivos.

// Caminho do Arquivo.

#define LITTLEFS_BASE_PATH    "/littlefs"                  // define o ponto de montagem virtual (diretório raiz) do LittleFS no VFS.
#define LITTLEFS_PARTITION    "littlefs"                   // define o rótulo (label) da partição configurada na tabela de partições da Flash.
#define ARQUIVO_MEDICOES      "/littlefs/medVariaveis.txt" // define o caminho completo do arquivo de texto onde os dados serão gravados.

// Tamanho Máximo Permitido (2,56 KB = 2560 bytes) para o Arquivo.

#define TAMANHO_MAX_ARQUIVO    2560 // define o limite máximo do arquivo em bytes (2560 B = 2,56 KB) antes de ser reiniciado.

//## Protótipos das Funções: Funções de Manipulação do LittleFS.

esp_err_t initLittleFS ( void );    // inicializa e monta o sistema de arquivos na memória Flash e prepara a sincronização.
void lerVariaveisLittleFS ( void ); // lê o conteúdo do arquivo medVariaveis.txt e envia para o console via serial (protegido por Mutex).
// escreve as variáveis monitoradas no arquivo medVariaveis.txt.
esp_err_t escreverVariaveisLittleFS ( int lumin , float tempIntern ,
                                      float tempAmb , float umid );

#endif // OPER_LITTLEFS_H

//#.
