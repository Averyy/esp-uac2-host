set(srcs "uac2_desc.c" "uac2_host.c" "uac2_usb_address_guard.c")
set(priv_requires esp_timer)

idf_build_get_property(target IDF_TARGET)
if(NOT target STREQUAL "linux")
    list(APPEND srcs "uac2_usb_start_guard.c")
    if("${IDF_VERSION_MAJOR}" VERSION_GREATER_EQUAL 6)
        list(APPEND priv_requires esp_hal_usb)
    endif()
endif()

idf_component_register(SRCS ${srcs}
                       INCLUDE_DIRS "include"
                       REQUIRES usb
                       PRIV_REQUIRES ${priv_requires})

target_compile_options(${COMPONENT_LIB} PRIVATE -Werror -Wextra -Wno-unused-parameter)

if(CONFIG_UAC2_USB_ISR_IN_IRAM)
    # With ESP-IDF's default optimization (-Og), some functions of the USB interrupt
    # handler stay in flash, which leaves it little time in reserve at High Speed.
    foreach(component usb espressif__usb esp_hal_usb)
        if(TARGET idf::${component})
            idf_component_get_property(component_lib ${component} COMPONENT_LIB)
            target_compile_options(${component_lib} PRIVATE "SHELL:-O2")
        endif()
    endforeach()
    target_compile_options(${COMPONENT_LIB} PRIVATE "SHELL:-O2")
endif()

if(CONFIG_UAC2_USB_START_GUARD)
    target_link_libraries(${COMPONENT_LIB} INTERFACE
        "-Wl,--wrap=usb_dwc_hal_chan_activate" "-u __wrap_usb_dwc_hal_chan_activate")
endif()

if(CONFIG_UAC2_USB_ADDRESS_GUARD AND NOT target STREQUAL "linux")
    foreach(func enum_process usbh_devs_open usbh_dev_close)
        target_link_libraries(${COMPONENT_LIB} INTERFACE "-Wl,--wrap=${func}" "-u __wrap_${func}")
    endforeach()
endif()
