idf_component_register(
    SRCS "configDisplayOLED.c"
    INCLUDE_DIRS "include"
    REQUIRES driver configMCU ssd1306
)