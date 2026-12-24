idf_component_register(SRCS "auth.c" "gateway.c" "bridge.c" "modbus.c" "plc.c" "http_output.c" "firmware.c"
    INCLUDE_DIRS "."
    REQUIRES app_update esp_app_format esp_wifi esp_http_server esp_http_client mbedtls nvs_flash json mqtt esp_timer driver)
target_add_binary_data(${COMPONENT_LIB} "index.html" TEXT)
target_add_binary_data(${COMPONENT_LIB} "logo.svg" TEXT)
target_add_binary_data(${COMPONENT_LIB} "login.html" TEXT)
