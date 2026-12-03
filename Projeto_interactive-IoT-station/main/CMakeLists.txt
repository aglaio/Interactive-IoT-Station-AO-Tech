idf_component_register(
    SRCS "main.c"
    INCLUDE_DIRS "."
    REQUIRES driver freertos configMCU configDisplayOLED operLittleFS sensoresStation wifi_mqtt
)