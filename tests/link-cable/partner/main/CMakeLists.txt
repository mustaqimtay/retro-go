set(core "../../../../retro-core")
idf_component_register(SRCS "main.c" "${core}/main/link_radio.c" "${core}/components/gnuboy/gblink.c"
                       INCLUDE_DIRS "." "${core}/main" "${core}/components/gnuboy"
                       REQUIRES esp_wifi esp_timer nvs_flash esp_event esp_netif)
target_compile_definitions(${COMPONENT_LIB} PRIVATE GB_LINK)
