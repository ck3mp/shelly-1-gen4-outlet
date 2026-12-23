idf_component_register(SRCS "app_main.cpp"
                            "button.cpp"
                            "fault_test.cpp"
                            "outlet.cpp"
                            "relay.cpp"
                            "status_led.cpp"
                            "switch_input.cpp"
                            "switch_type.cpp"
                            "thermal.cpp")
target_compile_options(${COMPONENT_LIB} PRIVATE "-DCHIP_HAVE_CONFIG_H")

# Crashes go through __wrap_esp_panic_handler() in relay.cpp first, which
# switches the relay off.
target_link_options(${COMPONENT_LIB} INTERFACE "-Wl,--wrap=esp_panic_handler")

# Readings of the temperature go through fault_test.cpp.
target_link_options(${COMPONENT_LIB} INTERFACE "-Wl,--wrap=temperature_sensor_get_celsius")
