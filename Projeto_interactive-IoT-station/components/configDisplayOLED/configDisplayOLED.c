
//## Inclusão das Bibliotecas.

// inclui o cabeçalho com as definições, pinos e protótipos de funções do display OLED.
#include "configDisplayOLED.h"

//## Tasks e Sub-rotinas.

/* Sub-rotina de configuração do display OLED com interface I2C.
   Notas: inicializa o barramento I2C e configura a resolução do controlador SSD1306.
*/
void configDiplayOLED ( void ) { // define a função de inicialização do display.

    ESP_LOGI( "SSD1306" , "INTERFACE IS I2C" ); // registra no monitor serial a comunicação usada -> I2C.

    ESP_LOGI( "SSD1306" , "CONFIG_SDA_GPIO=%d"   , OLED_SDA );   // exibe o GPIO configurado para os dados I2C (SDA).
    ESP_LOGI( "SSD1306" , "CONFIG_SCL_GPIO=%d"   , OLED_SCL );   // exibe o GPIO configurado para o clock I2C (SCL).
    ESP_LOGI( "SSD1306" , "CONFIG_RESET_GPIO=%d" , CONFIG_RST ); // exibe o GPIO configurado para o reset do display.

    // inicializa o controlador I2C como mestre utilizando a estrutura 'dev' e os pinos definidos.
    i2c_master_init( &dev , OLED_SDA , OLED_SCL , CONFIG_RST );

    ESP_LOGI( "SSD1306" , "Panel is 128x64" ); // resolução física do painel OLED.

    ssd1306_init( &dev , 128 , 64 ); // inicializa o driver do controlador SSD1306 com a resolução de 128x64 pixels.
}
// end configDiplayOLED().

/* Sub-rotina com a tela do menu inicial.
   Notas: sinaliza o estado nos LEDs, limpa a tela, exibe o título do projeto e aguarda comando.
*/
void menuInit ( void ) { // define a função da tela inicial.

    gpio_set_level ( LED1 , 0 ); // LED1 em nível lógico baixo.
    gpio_set_level ( LED2 , 1 ); // LED2 em nível lógico alto para indicar o menu ativo.

    ssd1306_clear_screen( &dev , false ); // limpa toda a tela do display OLED
    ssd1306_contrast( &dev , 0xFF );      // ajusta o contraste/brilho do display para o nível máximo.

    ssd1306_display_text( &dev , 0 , " -- AO TECH --  " , 16 , true  ); // exibe o cabeçalho na linha 0.
    ssd1306_display_text( &dev , 2 , "  Interactive   " , 16 , false );
    ssd1306_display_text( &dev , 3 , "Weather Station " , 16 , false );
    ssd1306_display_text( &dev , 4 , "      IoT       " , 16 , false );
    ssd1306_display_text( &dev , 5 , "  ADAFRUIT IO   " , 16 , false ); // exibe o nome do serviço/broker IoT.
    ssd1306_display_text( &dev , 7 , "BT6(ENT)        " , 16 , true  );

    vTaskDelay( 500 / portTICK_PERIOD_MS); // delay de 500[ms].
}
// end menuInit().

/* Sub-rotina que exibe o status da conexão Wi-Fi, IP, Broker MQTT e LEDs RGB no display OLED.
   Notas: formata os estados recebidos por parâmetro em strings seguras e atualiza as linhas do display.
   A função recebe flags booleanas de rede/LEDs e o ponteiro para o texto do IP.
*/
void oled_exibir_status_wifi ( bool wifi_ok , bool mqtt_ok , const char *ip_str , bool r , bool g , bool b ) {

    char linha_wifi[20]; // buffer para armazenar a string formatada do status do Wi-Fi.
    char linha_ip[20];   // buffer para armazenar a string formatada do endereço IP.
    char linha_mqtt[20]; // buffer para armazenar a string formatada do status do broker MQTT.
    char linha_rgb[20];  // buffer para armazenar a string formatada dos estados RGB.

    // formata o status do Wi-Fi de forma segura escolhendo o texto via operador ternário.
    snprintf(linha_wifi, sizeof(linha_wifi), "WiFi:%s", wifi_ok ? "CONECTADO" : "DESCONECT.");
    // formata o IP; usa "0.0.0.0" como fallback caso o ponteiro 'ip_str' seja nulo.
    snprintf(linha_ip,   sizeof(linha_ip),   "IP:%s", ip_str != NULL ? ip_str : "0.0.0.0");
    // formata o status do MQTT como "ONLINE" ou "OFFLINE" conforme o valor de 'mqtt_ok'.
    snprintf(linha_mqtt, sizeof(linha_mqtt), "MQTT:%s", mqtt_ok ? "ONLINE" : "OFFLINE");
    // converte os valores booleanos r, g e b para inteiros (1 ou 0) na string.
    snprintf(linha_rgb,  sizeof(linha_rgb),  "RGB: R:%d G:%d B:%d", r ? 1 : 0, g ? 1 : 0, b ? 1 : 0);

    ssd1306_clear_screen( &dev , false ); // limpa toda a tela do display OLED
    ssd1306_contrast( &dev , 0xFF );      // ajusta o contraste/brilho do display para o nível máximo.

    ssd1306_display_text(&dev, 0, "- STATUS WI-FI -", 16, true);          // cabeçalho da tela.
    ssd1306_display_text(&dev, 2, linha_wifi, strlen(linha_wifi), false); // status do Wi-Fi.
    ssd1306_display_text(&dev, 3, linha_ip,   strlen(linha_ip),   false); // endereço IP.
    ssd1306_display_text(&dev, 4, linha_mqtt, strlen(linha_mqtt), false); // status do broker MQTT.
    ssd1306_display_text(&dev, 5, linha_rgb,  strlen(linha_rgb),  false); // estado atual (0 ou 1) dos LEDs RGB.
    ssd1306_display_text(&dev, 7, "BT5(ESC)        ", 16, true);
}
// end oled_exibir_status_wifi().

//#.
