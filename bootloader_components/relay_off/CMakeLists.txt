idf_component_register(SRCS "relay_off.c" PRIV_REQUIRES soc)

# Nothing refers to the hook by name, so the linker would leave it out.
target_link_libraries(${COMPONENT_LIB} INTERFACE "-u bootloader_hooks_include")
