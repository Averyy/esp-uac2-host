# High Speed ports need the USB Host interrupt path in IRAM (see hcd_iram.lf)
set(ldfragments "")
if(CONFIG_IDF_TARGET_ESP32P4 AND IDF_VERSION_MAJOR GREATER_EQUAL 6 AND
   NOT CONFIG_USB_HOST_ISR_HANDLER_IN_IRAM)
    list(APPEND ldfragments "hcd_iram.lf")
endif()

idf_component_register(SRCS "main.c" "tone_gen.c"
                       INCLUDE_DIRS "."
                       PRIV_INCLUDE_DIRS "../ref"
                       PRIV_REQUIRES usb_host_uac2 usb esp_timer
                       LDFRAGMENTS ${ldfragments})
