cmake_minimum_required(VERSION 3.16)
# Firmware-Version im Image (esp_app_desc_t.version); beim Release erhöhen.
set(PROJECT_VER "0.4.6")

include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(lin_bus_adapter)
