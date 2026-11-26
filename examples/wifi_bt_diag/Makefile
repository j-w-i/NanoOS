NANOOS_DIR ?= $(abspath ../..)
APP_NAME   := wifi_bt_diag
WSTA_DIR   := $(abspath ../../../wifi-sta)
APP_SRCS   := main.c \
              $(WSTA_DIR)/radio/bcm2076_hci.c \
              $(WSTA_DIR)/radio/bcm2076_ctrl.c \
              $(WSTA_DIR)/radio/bcm2076_nanoos.c
APP_USE_LIBC := 1
APP_CFLAGS := -Wall -Wextra -Werror -I$(NANOOS_DIR)/sdk/src -I$(WSTA_DIR)/include -I$(WSTA_DIR)/radio
include $(NANOOS_DIR)/sdk/app.mk
