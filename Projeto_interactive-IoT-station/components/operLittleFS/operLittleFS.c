
//## Inclusão das Bibliotecas.

#include <stdio.h>    // funções padrão de entrada/saída e manipulação de arquivos (fopen, fprintf, fgets, fclose).
#include <string.h>   // funções para manipulação de strings e blocos de memória.
#include <sys/stat.h> // estrutura 'stat' e a função stat() para consultar metadados e tamanho de arquivos.
#include <unistd.h>   // funções POSIX do sistema de arquivos, como unlink() para apagar arquivos.

#include "esp_flash.h"    // funções para consultar informações do chip de memória Flash externa/interna.
#include "esp_log.h"      // sistema de registro de mensagens (logging) para depuração no monitor serial.
#include "esp_littlefs.h" // driver oficial do sistema de arquivos LittleFS para o ESP-IDF.

#include "operLittleFS.h" // cabeçalho deste módulo com caminhos, limites e protótipos de funções.

#include "configMCU.h"    // definições de hardware do MCU (utilizado aqui para acionar o buzzer).

//## Variáveis Globais e Handles Internos.

static const char *TAG = "operLittleFS";        // define a etiqueta (tag) de identificação deste módulo nos logs.
static SemaphoreHandle_t mutex_LittleFS = NULL; // declara o Mutex estático para garantir acesso exclusivo (thread-safe) ao arquivo.

//## Tasks e Sub-rotinas.

/* Sub-rotina de inicialização e montagem da partição LittleFS na memória Flash.
   Notas: cria o Mutex de sincronização, registra o VFS e exibe a capacidade total e usada da partição.
*/
esp_err_t initLittleFS ( void ) {

    ESP_LOGI(TAG, "Inicializando LittleFS..."); // Registra no log o início da montagem do sistema de arquivos.

    // Cria o Mutex caso ainda não tenha sido alocado, protegendo futuras operações concorrentes de leitura/escrita.
    if (mutex_LittleFS == NULL) {
        mutex_LittleFS = xSemaphoreCreateMutex();
        if (mutex_LittleFS == NULL) { // Verifica se houve falha na alocação de memória heap para o Mutex.
            ESP_LOGE(TAG, "Falha ao criar Mutex do LittleFS");
            return ESP_ERR_NO_MEM; // Retorna código de erro indicando falta de memória.
        }
    }

    uint32_t size_flash_chip = 0;                 // Variável para armazenar o tamanho total da Flash em bytes.
    esp_flash_get_size(NULL, &size_flash_chip);   // Obtém a capacidade total do chip Flash principal do ESP32-S2.
    // Desloca 20 bits à direita (divide por 1.048.576) para converter bytes em Megabytes (MB) e exibe no log.
    ESP_LOGI(TAG, "Flash chip size: %uMB", (unsigned int)(size_flash_chip >> 20));

    // Estrutura de configuração para registro do sistema de arquivos virtual (VFS) LittleFS.
    esp_vfs_littlefs_conf_t conf = {
        .base_path              = LITTLEFS_BASE_PATH, // Define o diretório raiz de montagem ("/littlefs").
        .partition_label        = LITTLEFS_PARTITION, // Define o nome da partição na tabela de partições ("littlefs").
        .format_if_mount_failed = true,               // Formata automaticamente a partição caso esteja corrompida ou virgem.
        .dont_mount             = false,              // Monta a partição imediatamente durante o registro.
    };

    esp_err_t ret = esp_vfs_littlefs_register(&conf); // Registra e monta o sistema de arquivos LittleFS no VFS.

    // Tratamento detalhado de possíveis falhas durante a montagem da partição.
    if (ret != ESP_OK) {
        if (ret == ESP_FAIL) {
            ESP_LOGE(TAG, "Falha ao montar ou formatar o sistema de arquivos");
        } else if (ret == ESP_ERR_NOT_FOUND) {
            ESP_LOGE(TAG, "Particao LittleFS '%s' nao encontrada", LITTLEFS_PARTITION);
        } else {
            ESP_LOGE(TAG, "Falha ao inicializar LittleFS (%s)", esp_err_to_name(ret));
        }
        return ret; // Propaga o código de erro para a função chamadora.
    }

    size_t total = 0, used = 0; // Variáveis para armazenar o espaço total e o espaço ocupado na partição.
    ret = esp_littlefs_info(conf.partition_label, &total, &used); // Consulta as estatísticas de uso da partição LittleFS.
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Falha ao obter informacoes da particao (%s)", esp_err_to_name(ret));
    } else {
        ESP_LOGI(TAG, "Tamanho da particao -> Total: %d bytes | Usado: %d bytes", total, used); // Exibe o relatório de espaço.
    }

    return ESP_OK; // Retorna sucesso na inicialização do sistema de arquivos.
}
// end initLittleFS().

/* Sub-rotina que grava uma nova linha de medição dos sensores no arquivo de texto da Flash.
   Notas: Gerencia o limite máximo de 2,56 KB reiniciando o arquivo quando cheio e emite bipe de confirmação.
*/
esp_err_t escreverVariaveisLittleFS(int lumin, float tempIntern, float tempAmb, float umid) {
    if (mutex_LittleFS == NULL) { // Garante que o sistema de arquivos e o Mutex já foram inicializados.
        return ESP_ERR_INVALID_STATE;
    }

    // Tenta adquirir o Mutex aguardando até 500 ms para evitar colisão com a task de leitura.
    if (xSemaphoreTake(mutex_LittleFS, pdMS_TO_TICKS(500)) != pdTRUE) {
        ESP_LOGE(TAG, "Timeout ao aguardar Mutex do LittleFS para escrita");
        return ESP_ERR_TIMEOUT; // Aborta se outra task estiver segurando o arquivo por muito tempo.
    }

    struct stat st;              // Estrutura para armazenar informações de status/tamanho do arquivo existente.
    char linhaRegistro[96];      // Buffer de 96 bytes para montar a linha formatada com os dados dos sensores.
    bool criarCabecalho = false; // Flag que indica se o cabeçalho inicial precisa ser escrito no arquivo.

    // Formata os valores dos sensores em uma única linha de texto e guarda o número exato de caracteres gerados.
    int lenLinha = snprintf(linhaRegistro, sizeof(linhaRegistro),
                            "Lumin: %03d%% | TempInt: %.1fC | TempAmb: %.1fC | Umid: %.1f%%\n", lumin, tempIntern, tempAmb, umid);

    // Verifica se o arquivo de medições já existe na partição (stat retorna 0 em caso de sucesso).
    if (stat(ARQUIVO_MEDICOES, &st) == 0) {
        ESP_LOGI(TAG, "Tamanho atual de medVariaveis.txt: %ld bytes (Limite: %d bytes)", (long)st.st_size, TAMANHO_MAX_ARQUIVO);

        // Verifica se a adição da nova linha ultrapassará o limite máximo estipulado de 2560 bytes (2,56 KB).
        if ((st.st_size + lenLinha) > TAMANHO_MAX_ARQUIVO) {
            ESP_LOGW(TAG, "Limite de 2,56 KB atingido! Apagando registros antigos...");
            unlink(ARQUIVO_MEDICOES); // Remove o arquivo antigo para liberar espaço (rotação simples de log).
            criarCabecalho = true;    // Sinaliza que o novo arquivo precisará receber o cabeçalho no topo.
        }
    } else {
        criarCabecalho = true; // Se o arquivo ainda não existe, sinaliza a criação do cabeçalho na primeira gravação.
    }

    // Abre o arquivo no modo "a" (append - acrescentar ao final); cria o arquivo automaticamente se não existir.
    FILE *f = fopen(ARQUIVO_MEDICOES, "a");
    if (f == NULL) { // Verifica se houve falha ao abrir ou criar o arquivo na Flash.
        ESP_LOGE(TAG, "Falha ao abrir %s para escrita", ARQUIVO_MEDICOES);
        xSemaphoreGive(mutex_LittleFS); // Libera o Mutex antes de retornar para não causar deadlock.
        return ESP_FAIL;
    }

    if (criarCabecalho) { // Escreve o título identificador caso o arquivo tenha acabado de ser criado ou reiniciado.
        fprintf(f, "=== REGISTRO DE VARIAVEIS DA ESTUFA (MAX 2.56 KB) ===\n");
    }

    fprintf(f, "%s", linhaRegistro); // Grava a linha formatada com as medições atuais no arquivo.
    fclose(f);                         // Fecha o arquivo e força a descarga (flush) dos buffers para a memória Flash.

    xSemaphoreGive(mutex_LittleFS);    // Libera o Mutex após concluir o acesso ao arquivo.

    ESP_LOGI(TAG, "Dados gravados com sucesso em %s", ARQUIVO_MEDICOES); // Confirma a operação no log serial.

    // Aciona bipe não-bloqueante de confirmação via Timer FreeRTOS (duração de 300 ms).
    acionarBuzzerNaoBloqueante(300);

    return ESP_OK; // Retorna sucesso na gravação.
}
// end escreverVariaveisLittleFS().

/* Sub-rotina que lê todas as medições armazenadas no arquivo LittleFS e imprime no terminal serial.
   Notas: Utiliza o Mutex para garantir que o arquivo não seja modificado ou apagado durante a leitura.
*/
void lerVariaveisLittleFS(void) {
    if (mutex_LittleFS == NULL) { // Verifica se o Mutex foi devidamente inicializado.
        return;
    }

    // Tenta adquirir o Mutex aguardando até 500 ms para realizar uma leitura consistente.
    if (xSemaphoreTake(mutex_LittleFS, pdMS_TO_TICKS(500)) != pdTRUE) {
        ESP_LOGE(TAG, "Timeout ao aguardar Mutex do LittleFS para leitura");
        return;
    }

    ESP_LOGI(TAG, "Lendo arquivo %s e enviando para serial...", ARQUIVO_MEDICOES); // Registra o início da leitura no log.

    FILE *f = fopen(ARQUIVO_MEDICOES, "r"); // Abre o arquivo em modo somente leitura ("r").
    if (f == NULL) { // Caso o arquivo ainda não exista ou ocorra erro de abertura:
        ESP_LOGE(TAG, "Falha ao abrir %s para leitura", ARQUIVO_MEDICOES);
        xSemaphoreGive(mutex_LittleFS); // Libera o Mutex antes de sair da função.
        return;
    }

    printf("\n------------------ CONTEUDO DE medVariaveis.txt ------------------\n"); // Imprime cabeçalho visual no console.
    char line[128]; // Buffer temporário de 128 bytes para armazenar cada linha lida do arquivo.
    // Lê o arquivo linha por linha até atingir o fim do arquivo (EOF, quando fgets retorna NULL).
    while (fgets(line, sizeof(line), f) != NULL) {
        printf("%s", line); // Envia a linha lida diretamente para a saída padrão (monitor serial UART/USB).
    }
    printf("------------------------------------------------------------------\n"); // Imprime rodapé visual no console.

    fclose(f);                      // Fecha o descritor do arquivo após ler todo o conteúdo.
    xSemaphoreGive(mutex_LittleFS); // Libera o Mutex para permitir novas operações de escrita ou leitura.
}
// end lerVariaveisLittleFS().

//#.
