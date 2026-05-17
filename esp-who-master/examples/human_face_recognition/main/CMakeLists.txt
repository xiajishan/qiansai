set(src_dirs        ./
                     ./ui)

set(include_dirs    ./
                     ./ui)

set(requires who_spiflash_fatfs
             who_recognition_app)

idf_component_register(SRC_DIRS ${src_dirs} INCLUDE_DIRS ${include_dirs} REQUIRES ${requires})
