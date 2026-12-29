idf_component_register(SRC_DIRS "." "xtensa" INCLUDE_DIRS "."
                       REQUIRES retro-go xjit esp_mm esp_timer)
target_compile_definitions(${COMPONENT_LIB} PUBLIC RETRO_GO HAVE_DYNAREC XTENSA_ARCH
    SMALL_TRANSLATION_CACHE ROM_BUFFER_SIZE=3)
rg_setup_compile_options(-O3 -fomit-frame-pointer -ffast-math -Wno-error
    -Wno-unused-variable -Wno-implicit-fallthrough -Wno-missing-field-initializers -Wno-unused-label)
# Keep literals close enough for the LX7 l32r instruction in the large ARM translator.
set_source_files_properties(cpu_threaded.c PROPERTIES COMPILE_OPTIONS "-Os;-mtext-section-literals")
