option(PIKOO_WAKE_BENCHMARK "Synthetic-only wake timing image; no microphone, speaker or network" OFF)
get_filename_component(firmware_dir "${CMAKE_CURRENT_LIST_DIR}/../../.." ABSOLUTE)
set(plugins_dir "${firmware_dir}/plugins")
set(profile_headers "${CMAKE_BINARY_DIR}/hardware")
set(PIKOO_MAIN_SRCS "main.cpp" "power_manager.cpp" "flash_memory.cpp" "${firmware_dir}/core/pikoo_store.cpp" "agent_tunnel.cpp" "agent_storage.cpp" "agent_http.cpp" "websocket_tx.cpp")
if(PIKOO_CAMERA)
  list(APPEND PIKOO_MAIN_SRCS "${plugins_dir}/camera/ov5640.cpp")
  if(PIKOO_DRIVER_TCA9555)
    list(APPEND PIKOO_MAIN_SRCS "../drivers/i2c_priority.cpp")
  endif()
endif()
if(PIKOO_WIFI)
  list(APPEND PIKOO_MAIN_SRCS "${plugins_dir}/wifi/wifi_extension.cpp")
endif()
if(PIKOO_AUDIO)
  list(APPEND PIKOO_MAIN_SRCS "${plugins_dir}/audio/es7210_es8311.cpp")
else()
  list(APPEND PIKOO_MAIN_SRCS "${plugins_dir}/audio/no_audio.cpp")
endif()
if(PIKOO_AUDIO OR PIKOO_DRIVER_TCA9555 OR PIKOO_TOUCH OR PIKOO_BUTTON OR PIKOO_DRIVER_JD9853)
  list(APPEND PIKOO_MAIN_SRCS "hardware_io.cpp")
endif()
if(PIKOO_DRIVER_TCA9555)
  list(APPEND PIKOO_MAIN_SRCS "${firmware_dir}/platform/esp32/drivers/tca9555.cpp")
endif()
if(PIKOO_BUTTON)
  list(APPEND PIKOO_MAIN_SRCS "${plugins_dir}/button/button_driver.cpp")
endif()
if(PIKOO_TOUCH)
  list(APPEND PIKOO_MAIN_SRCS "${plugins_dir}/touch/axs5106l.cpp")
endif()
if(PIKOO_SD)
  list(APPEND PIKOO_MAIN_SRCS "${plugins_dir}/sd/sdmmc.cpp" "${firmware_dir}/core/pikoo_files.cpp")
endif()
if(PIKOO_RGB)
  list(APPEND PIKOO_MAIN_SRCS "${plugins_dir}/rgb/ws2812.cpp")
endif()
if(PIKOO_DRIVER_GC9A01)
  list(APPEND PIKOO_MAIN_SRCS "${plugins_dir}/display/gc9a01.cpp")
elseif(PIKOO_DRIVER_JD9853)
  list(APPEND PIKOO_MAIN_SRCS "${plugins_dir}/display/jd9853.cpp")
else()
  list(APPEND PIKOO_MAIN_SRCS "${plugins_dir}/display/no_display.cpp")
endif()
if(PIKOO_WAKE)
  list(APPEND PIKOO_MAIN_SRCS "${plugins_dir}/wake/wake_model.cpp")
else()
  list(APPEND PIKOO_MAIN_SRCS "${plugins_dir}/wake/no_wake.cpp")
endif()
if(PIKOO_WAKE_BENCHMARK)
  if(NOT PIKOO_DRIVER_GC9A01 OR NOT PIKOO_WAKE)
    message(FATAL_ERROR "The synthetic wake benchmark requires DualEye with wake enabled")
  endif()
  set(PIKOO_MAIN_SRCS "hardware_io.cpp" "${plugins_dir}/wake/wake_benchmark.cpp" "${plugins_dir}/display/gc9a01.cpp" "${plugins_dir}/wake/wake_model.cpp")
endif()
if(PIKOO_VOLUME AND NOT PIKOO_WAKE_BENCHMARK)
  list(APPEND PIKOO_MAIN_SRCS "${plugins_dir}/volume/volume_extension.cpp")
endif()
set(extension_dependencies "")
if(PIKOO_LIVE_VIDEO)
  list(APPEND PIKOO_MAIN_SRCS "live_media_check.cpp" "proxy_ice.cpp")
  list(APPEND extension_dependencies espressif__esp_peer espressif__esp_h264)
endif()
if("$ENV{PIKOO_DEP_AUDIO}" STREQUAL "1")
  list(APPEND extension_dependencies esp_driver_i2s)
endif()
if("$ENV{PIKOO_DEP_IO}" STREQUAL "1")
  list(APPEND extension_dependencies esp_driver_gpio esp_driver_i2c)
endif()
if("$ENV{PIKOO_DEP_DISPLAY}" STREQUAL "1")
  list(APPEND extension_dependencies esp_driver_spi esp_driver_ledc esp_lcd)
endif()
if("$ENV{PIKOO_DEP_RGB}" STREQUAL "1")
  list(APPEND extension_dependencies esp_driver_rmt)
endif()
if("$ENV{PIKOO_DEP_WIFI}" STREQUAL "1")
  list(APPEND extension_dependencies esp_wifi esp_netif esp_event esp_http_server)
endif()
if("$ENV{PIKOO_DEP_SD}" STREQUAL "1")
  list(APPEND extension_dependencies fatfs esp_driver_sdmmc)
endif()
set(pikoo_linker_fragments "")
if(PIKOO_BOARD STREQUAL "waveshare-audio-v1.1" AND PIKOO_CAMERA AND PIKOO_AUDIO
   AND CONFIG_SPIRAM_ALLOW_BSS_SEG_EXTERNAL_MEMORY)
  list(APPEND pikoo_linker_fragments "round_memory.lf")
endif()
idf_component_register(LDFRAGMENTS ${pikoo_linker_fragments} SRCS ${PIKOO_MAIN_SRCS} INCLUDE_DIRS "."
  PRIV_INCLUDE_DIRS "${CMAKE_CURRENT_BINARY_DIR}" "${firmware_dir}" "${profile_headers}" "${plugins_dir}/interaction" "${plugins_dir}/camera" "${firmware_dir}/platform/esp32/drivers" "${plugins_dir}/touch" "${plugins_dir}/audio" "${plugins_dir}/audio/include"
    "${plugins_dir}/body/include" "${plugins_dir}/button/include" "${plugins_dir}/display"
    "${plugins_dir}/rgb" "${plugins_dir}/sd" "${plugins_dir}/volume" "${plugins_dir}/volume/include"
    "${plugins_dir}/wake" "${plugins_dir}/wake/include" "${plugins_dir}/wifi"
  REQUIRES esp_pm fatfs wear_levelling core features eyes nvs_flash esp_timer json mbedtls esp_driver_usb_serial_jtag app_update tcp_transport efuse esp_hw_support PRIV_REQUIRES ${extension_dependencies})
if(PIKOO_LIVE_VIDEO)
  # UDP is loopback-only. ICE TCP uses esp_peer's weak transport hooks to
  # restrict remote packets to a single authenticated HTTPS CONNECT tunnel.
  idf_component_get_property(peer_dir espressif__esp_peer COMPONENT_DIR)
  # Only this component version has been checked with the H.264 adapter.
  file(STRINGS "${peer_dir}/idf_component.yml" peer_version REGEX "^version:")
  if(NOT peer_version STREQUAL "version: 1.5.8")
    message(FATAL_ERROR "Revalidate RTP packetization before updating esp_peer")
  endif()
  target_include_directories(${COMPONENT_LIB} PRIVATE "${peer_dir}/src/transport")
  target_link_options(${COMPONENT_LIB} INTERFACE
      "-Wl,--wrap=dtls_srtp_read" "-Wl,--wrap=dtls_srtp_write"
      "-Wl,--wrap=dtls_srtp_decrypt_rtcp_packet"
      "-Wl,--wrap=rtp_encoder_init" "-Wl,--wrap=udp_socket_recvfrom_nowait"
      "-Wl,--wrap=udp_get_local_address" "-Wl,--wrap=udp_socket_sendto"
      "-Wl,--wrap=esp_netif_get_default_netif")
endif()
target_compile_definitions(${COMPONENT_LIB} PRIVATE
  PIKOO_PREVIEW_QVGA=$<BOOL:${PIKOO_PREVIEW_QVGA}>
  PIKOO_LIVE_VIDEO=$<BOOL:${PIKOO_LIVE_VIDEO}>
  PIKOO_HAS_CAMERA=$<BOOL:${PIKOO_CAMERA}>
  PIKOO_CAMERA_COMPANION=$<BOOL:${PIKOO_CAMERA_COMPANION}>
  PIKOO_VIEW_EYES=$<BOOL:${PIKOO_VIEW_EYES}>
  PIKOO_VIEW_STATUS=$<BOOL:${PIKOO_VIEW_STATUS}>
  PIKOO_DRIVER_GC9A01=$<BOOL:${PIKOO_DRIVER_GC9A01}>
  PIKOO_DRIVER_JD9853=$<BOOL:${PIKOO_DRIVER_JD9853}>
  PIKOO_DRIVER_TCA9555=$<BOOL:${PIKOO_DRIVER_TCA9555}>
  PIKOO_HAS_WIFI=$<BOOL:${PIKOO_WIFI}>
  PIKOO_HAS_BUTTON=$<BOOL:${PIKOO_BUTTON}>
  PIKOO_DEFAULT_GAIN_DB=${PIKOO_DEFAULT_GAIN_DB}
  PIKOO_HAS_VOLUME=$<BOOL:${PIKOO_VOLUME}>
  PIKOO_HAS_AUDIO=$<BOOL:${PIKOO_AUDIO}>
  PIKOO_HAS_DISPLAY=$<BOOL:${PIKOO_DISPLAY}>
  PIKOO_HAS_TOUCH=$<BOOL:${PIKOO_TOUCH}>
  PIKOO_HAS_SD=$<BOOL:${PIKOO_SD}>
  PIKOO_HAS_RGB=$<BOOL:${PIKOO_RGB}>
  PIKOO_HAS_WAKE=$<BOOL:${PIKOO_WAKE}>)
target_compile_features(${COMPONENT_LIB} PUBLIC cxx_std_17)
if(PIKOO_CAMERA OR (PIKOO_SD AND PIKOO_DRIVER_JD9853))
  target_add_binary_data(${COMPONENT_LIB}
    "${plugins_dir}/display/fonts/pikoo_photo_font.bin" BINARY)
endif()
if(PIKOO_CAMERA_COMPANION AND PIKOO_AUDIO)
  foreach(prompt ringback connected)
    target_add_binary_data(${COMPONENT_LIB}
      "${plugins_dir}/interaction/prompts/round_${prompt}.pcm" BINARY)
  endforeach()
endif()
# Shared with the host simulator. Reconfigure on additions, removals and edits.
set(catalog_tool "${firmware_dir}/../tools/plugin_catalog.py")
file(GLOB plugin_inputs CONFIGURE_DEPENDS
  "${firmware_dir}/core/*/plugin.json" "${plugins_dir}/*/plugin.json"
  "${firmware_dir}/core/*/SKILL.md" "${plugins_dir}/*/SKILL.md"
  "${firmware_dir}/core/*/plugin.hpp" "${plugins_dir}/*/plugin.hpp")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
  "${catalog_tool}" ${plugin_inputs})
execute_process(COMMAND "${Python3_EXECUTABLE}" "${catalog_tool}"
  --board "${PIKOO_BOARD}" --output "${CMAKE_CURRENT_BINARY_DIR}"
  RESULT_VARIABLE catalog_result)
if(NOT catalog_result EQUAL 0)
  message(FATAL_ERROR "Invalid Agent plugin catalog")
endif()

option(PIKOO_AGENT_TRACE "Log native Live event types during device diagnosis" OFF)
if(PIKOO_AGENT_TRACE)
  target_compile_definitions(${COMPONENT_LIB} PRIVATE PIKOO_AGENT_TRACE=1)
endif()
if(NOT PIKOO_WAKE_BENCHMARK)
  if(PIKOO_CAMERA AND PIKOO_BOARD STREQUAL "waveshare-audio-v1.1")
    # Keep the esp32-camera 2.2.0 HAL dependency local to the S3 adapter.
    idf_component_get_property(cam_dir espressif__esp32-camera COMPONENT_DIR)
    set(cam_adapter "${CMAKE_CURRENT_LIST_DIR}/../drivers/preview_dma.c")
    target_sources(${COMPONENT_LIB} PRIVATE "${cam_adapter}")
    set_source_files_properties("${cam_adapter}" PROPERTIES INCLUDE_DIRECTORIES
      "${cam_dir}/driver/private_include;${cam_dir}/target/private_include")
    target_compile_definitions(${COMPONENT_LIB} PRIVATE PIKOO_PREVIEW_RING=1)
    target_link_options(${COMPONENT_LIB} INTERFACE "-Wl,--wrap=ll_cam_dma_sizes")
  endif()
  if(PIKOO_CAMERA AND PIKOO_DRIVER_TCA9555)
    # Synchronize the external camera SCCB driver with board drivers without
    # maintaining a fork of either esp32-camera or ESP-IDF.
    foreach(op transmit transmit_receive receive probe)
      target_link_options(${COMPONENT_LIB} INTERFACE "-Wl,--wrap=i2c_master_${op}")
    endforeach()
  endif()
  target_link_options(${COMPONENT_LIB} INTERFACE "-Wl,--wrap=wl_read" "-Wl,--wrap=wl_write")
  target_include_directories(${COMPONENT_LIB} PRIVATE "${IDF_PATH}/components/tcp_transport/private_include")
  target_link_options(${COMPONENT_LIB} INTERFACE "-Wl,--wrap=esp_transport_ws_send_raw")
endif()
if(NOT PIKOO_WAKE AND NOT PIKOO_WAKE_BENCHMARK)
  return()
endif()
set(PIKOO_WAKE_MODEL "${firmware_dir}/../models/hi-pikoo/hi_pikoo.tflite" CACHE FILEPATH "Wake model")
get_filename_component(model_dir "${PIKOO_WAKE_MODEL}" DIRECTORY)
set(PIKOO_WAKE_POLICY "${model_dir}/wake-policy.json" CACHE FILEPATH "Model-specific wake policy")
if(NOT EXISTS "${PIKOO_WAKE_MODEL}" OR NOT EXISTS "${PIKOO_WAKE_POLICY}")
  message(FATAL_ERROR "A wake build requires a model and matching wake-policy.json")
endif()
file(SIZE "${PIKOO_WAKE_MODEL}" PIKOO_WAKE_MODEL_BYTES)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
  "${PIKOO_WAKE_POLICY}" "${PIKOO_WAKE_MODEL}"
  "${firmware_dir}/../tools/check_wake_policy.py")
idf_build_get_property(PIKOO_POLICY_PYTHON PYTHON)
execute_process(COMMAND "${PIKOO_POLICY_PYTHON}" "${firmware_dir}/../tools/check_wake_policy.py"
  --model "${PIKOO_WAKE_MODEL}" --policy "${PIKOO_WAKE_POLICY}"
  --output "${CMAKE_CURRENT_BINARY_DIR}/wake_policy_generated.hpp"
  RESULT_VARIABLE PIKOO_POLICY_RESULT ERROR_VARIABLE PIKOO_POLICY_ERROR)
if(NOT PIKOO_POLICY_RESULT EQUAL 0)
  message(FATAL_ERROR "Wake model/policy mismatch: ${PIKOO_POLICY_ERROR}")
endif()
target_include_directories(${COMPONENT_LIB} PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
set(PIKOO_WAKE_MAX_BYTES "524288" CACHE STRING "Wake flash budget; arena and timing require hardware validation")
if(NOT PIKOO_WAKE_MAX_BYTES MATCHES "^[0-9]+$" OR PIKOO_WAKE_MAX_BYTES LESS 65536 OR PIKOO_WAKE_MAX_BYTES GREATER 524288)
  message(FATAL_ERROR "Wake model budget must be 65536..524288 bytes")
endif()
if(PIKOO_WAKE_MODEL_BYTES GREATER PIKOO_WAKE_MAX_BYTES)
  message(FATAL_ERROR "Wake model exceeds the configured flash budget")
endif()
# Keep the linker symbol stable even for a privately trained model filename.
configure_file("${PIKOO_WAKE_MODEL}" "${CMAKE_CURRENT_BINARY_DIR}/hi_pikoo.tflite" COPYONLY)
target_add_binary_data(${COMPONENT_LIB} "${CMAKE_CURRENT_BINARY_DIR}/hi_pikoo.tflite" BINARY)
if(PIKOO_WAKE_BENCHMARK)
  target_compile_definitions(${COMPONENT_LIB} PRIVATE PIKOO_BENCH_MODEL_BYTES=${PIKOO_WAKE_MODEL_BYTES})
endif()
