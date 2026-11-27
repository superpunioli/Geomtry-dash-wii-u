ifeq ($(strip $(DEVKITPRO)),)
$(error "Please set DEVKITPRO in your environment.")
endif

include $(DEVKITPRO)/wut/share/wut.mk

TARGET		:= GeometryDash
BUILD		:= build
SOURCES		:= .
INCLUDES	:= .

ARCH		:= -mcpu=750 -meabi -mhard-float
CFLAGS		:= -g -O2 -Wall $(ARCH) -I$(WUT_ROOT)/include -I$(PORTLIBS)/include -I$(PORTLIBS)/include/SDL2
CXXFLAGS	:= $(CFLAGS)

LDFLAGS		:= $(ARCH) -specs=$(WUT_ROOT)/share/wut.specs -L$(WUT_ROOT)/lib -L$(PORTLIBS)/lib
LIBS		:= -lSDL2_mixer -lvorbisidec -logg -lSDL2_image -lpng -ljpeg -lz -lSDL2 -lwut -lm

all: $(TARGET).rpx

$(TARGET).rpx: $(TARGET).elf
	$(ELF2RPX) $< $@

$(TARGET).elf: gd.o
	$(CXX) gd.o $(LDFLAGS) $(LIBS) -o $@

gd.o: gd.cxx
	$(CXX) $(CXXFLAGS) -c gd.cxx -o $@

clean:
	rm -f *.o $(TARGET).elf $(TARGET).rpx
