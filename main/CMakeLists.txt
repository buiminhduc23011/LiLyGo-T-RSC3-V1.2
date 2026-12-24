idf_component_register(
    SRCS
        "gateway.c" "config/parse.c"
        "hardware/hardware.c"
        "serial/bridge.c" "serial/modbus.c"
        "plc/plc.c"
        "http/status.c" "http/auth.c" "http/firmware.c" "http/http_output.c"
    INCLUDE_DIRS "." "${CMAKE_BINARY_DIR}"
    REQUIRES app_update esp_app_format esp_wifi esp_eth esp_http_server
             esp_http_client mbedtls nvs_flash json mqtt esp_timer driver
)

# Keep the UI offline and avoid separate network round trips for scripts and styles.
set(page "${CMAKE_BINARY_DIR}/index.html")
file(GLOB assets CONFIGURE_DEPENDS "web/css/*.css" "web/js/*.js")
add_custom_command(
    OUTPUT "${page}"
    COMMAND "${PYTHON}" "${PROJECT_DIR}/setup.py" --web "${page}"
    DEPENDS "${PROJECT_DIR}/setup.py" "web/index.html" ${assets}
    VERBATIM
)
target_add_binary_data(${COMPONENT_LIB} "${page}" TEXT)
target_add_binary_data(${COMPONENT_LIB} "web/logo.svg" TEXT)
target_add_binary_data(${COMPONENT_LIB} "web/login.html" TEXT)
