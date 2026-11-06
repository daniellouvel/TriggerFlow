cmake_minimum_required(VERSION 3.16)
# Le nom du projet porte la version du firmware (2026-11-06) : le .bin s'appelle
# triggerflow_v0_2_1_esp32s3_poc.bin. Source unique : protocol/include/tf_version.h.
file(STRINGS "${CMAKE_CURRENT_LIST_DIR}/../../../protocol/include/tf_version.h" TF_VERSION_LINE REGEX "define TF_FW_VERSION")
string(REGEX MATCH "\"([0-9]+)\.([0-9]+)\.([0-9]+)\"" TF_VERSION_MATCH "${TF_VERSION_LINE}")
if(NOT TF_VERSION_MATCH)
    message(FATAL_ERROR "Version firmware illisible dans tf_version.h")
endif()
set(TF_FW_NAME "triggerflow_v${CMAKE_MATCH_1}_${CMAKE_MATCH_2}_${CMAKE_MATCH_3}_esp32s3_poc")
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(${TF_FW_NAME})
