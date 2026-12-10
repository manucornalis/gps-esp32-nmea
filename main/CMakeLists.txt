idf_component_register(
    SRCS "gps.c"
    INCLUDE_DIRS "."
    REQUIRES driver spi_flash
)