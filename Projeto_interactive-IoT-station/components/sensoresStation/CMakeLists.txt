idf_component_register(
    SRCS "sensoresStation.c"
    INCLUDE_DIRS "include"
    REQUIRES driver esp_adc configMCU dht
)