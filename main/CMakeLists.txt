idf_component_register(SRCS "auth.c" "gateway.c" "bridge.c" "modbus.c" "plc.c"
    INCLUDE_DIRS "."
    REQUIRES esp_wifi esp_http_server nvs_flash json mqtt esp_timer driver)
target_add_binary_data(${COMPONENT_LIB} "index.html" TEXT)
target_add_binary_data(${COMPONENT_LIB} "logo.svg" TEXT)
target_add_binary_data(${COMPONENT_LIB} "login.html" TEXT)
