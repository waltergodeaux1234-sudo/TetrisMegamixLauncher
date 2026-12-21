ifeq ($(strip $(DEVKITPPC)),)$(error "Please set DEVKITPPC in your environment.")
endif

include $(DEVKITPPC)/wii_rules

TARGET   := boot
BUILD    := build
SOURCES  := source
DATA     := data
INCLUDES := include

CFLAGS   := -g -O2 -Wall $(MACHDEP)$(INCLUDE)
CXXFLAGS := $(CFLAGS)
LDFLAGS  := -g $(MACHDEP) -Wl,-Map,$(notdir$@).map

LIBS     := -lgrrlib -lfreetype -lpngu -lpng -ljpeg -lz -lfat -lwiiuse -lbte -logc -lm

LIBDIRS  := $(PORTLIBS)

ifneq ($(BUILD),$(notdir$(CURDIR)))
export OUTPUT   := $(CURDIR)/$(TARGET)
export TOPDIR   := $(CURDIR)
export VPATH    := $(foreach dir,$(SOURCES),$(CURDIR)/$(dir))
export DEPSDIR  := $(CURDIR)/$(BUILD)
CFILES   := $(foreach dir,$(SOURCES),$(notdir $(wildcard$(dir)/*.c)))
export OFILES   := $(CFILES:.c=.o)
export INCLUDE  := $(foreach dir,$(INCLUDES),-I$(CURDIR)/$(dir)) \ $(foreach dir,$(LIBDIRS),-I$(dir)/include) \
                   -I$(CURDIR)/$(BUILD)
export LIBPATHS := $(foreach dir,$(LIBDIRS),-L$(dir)/lib)

.PHONY: $(BUILD) clean all

all: $(BUILD)

$(BUILD):
@[ -d $@ ] \vert{}\vert{} mkdir -p$@
@$(MAKE) --no-print-directory -C $(BUILD) -f$(CURDIR)/Makefile

clean:
@rm -fr $(BUILD) $(TARGET).elf $(TARGET).dol
else
DEPENDS := $(OFILES:.o=.d)

$(OUTPUT).dol:$(OUTPUT).elf
$(OUTPUT).elf:$(OFILES)

-include $(DEPENDS)
endif
