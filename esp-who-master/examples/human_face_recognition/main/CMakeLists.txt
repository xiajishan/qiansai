set(src_dirs        ./
                     ./ui
                     ./webrtc)

set(include_dirs    ./
                     ./ui
                     ./webrtc)


set(requires who_spiflash_fatfs
             who_recognition_app
             esp_webrtc
             common
             media_lib_utils
             av_render
             codec_board)

idf_component_register(SRC_DIRS ${src_dirs} INCLUDE_DIRS ${include_dirs} REQUIRES ${requires})
