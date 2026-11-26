# btpan: Bluetooth tethering end-to-end test app (netbt + lwIP on ABI v29)
NANOOS_DIR ?= $(abspath ../..)
REPO       := $(abspath $(NANOOS_DIR)/..)
NETBT      := $(REPO)/netbt
LWIPDIR    := $(REPO)/third_party/lwip/src
APP_NAME   := btpan
APP_SRCS   := main.c
APP_USE_LIBC := 1
NET_INC    := -I$(NETBT)/include -I$(NETBT)/port -I$(NETBT)/port/lwip -I$(LWIPDIR)/include
APP_CFLAGS := -Wall -Wextra -Werror -I$(NANOOS_DIR)/sdk/src $(NET_INC) $(BTPAN_DEFS)

include $(NANOOS_DIR)/sdk/app.mk
include $(LWIPDIR)/Filelists.mk

# netbt (strict warnings) and lwIP (its own code, warnings not errors) into build/net
NET_FLAGS  := $(SDK_BASE_FLAGS) $(SDK_LIBC_INCLUDES) $(SDK_INCLUDES) $(NET_INC) -O2
NBT_SRCS   := $(NETBT)/src/nbt_core.c $(NETBT)/src/nbt_l2cap.c $(NETBT)/src/nbt_bnep.c $(NETBT)/port/nbt_lwip.c
LWIP_SRCS  := $(COREFILES) $(CORE4FILES) $(LWIPDIR)/netif/ethernet.c
NET_OBJS   := $(patsubst %.c,$(BUILD)/net/nbt_%.o,$(notdir $(NBT_SRCS))) \
              $(patsubst %.c,$(BUILD)/net/lwip_%.o,$(notdir $(LWIP_SRCS)))
vpath %.c $(NETBT)/src $(NETBT)/port $(LWIPDIR)/core $(LWIPDIR)/core/ipv4 $(LWIPDIR)/netif
$(BUILD)/net:
	mkdir -p $@
$(BUILD)/net/nbt_%.o: %.c | $(BUILD)/net
	$(CC) $(NET_FLAGS) -Wall -Wextra -Werror -c $< -o $@
$(BUILD)/net/lwip_%.o: %.c | $(BUILD)/net
	$(CC) $(NET_FLAGS) -w -c $< -o $@
APP_OBJS += $(NET_OBJS)
$(BUILD)/$(APP_NAME).elf: $(NET_OBJS)
