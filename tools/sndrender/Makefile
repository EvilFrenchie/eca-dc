# tools/sndrender: the Model 3 sound board offline (docs/SOUND.md): Supermodel's SCSP and 68000 core
# (Musashi) and the few support files they need, compiled here straight from a Supermodel source
# checkout (GPL v3; nothing of it is copied into this repository). Supermodel itself need not be
# built: any C and C++17 compiler, on Linux or macOS.
#     make -C tools/sndrender all SUPERMODEL=<absolute path of a Supermodel checkout>
ifeq ($(SUPERMODEL),)
$(error set SUPERMODEL to a Supermodel source checkout (https://github.com/trzy/Supermodel))
endif
SM := $(SUPERMODEL)
OUT := ../../build
O := $(OUT)/sndrender-obj
CC ?= cc
CXX ?= c++
INC := -I$(SM)/Src -I$(SM)/Src/OSD -I$(SM)/Src/OSD/SDL -I$(SM)/Src/CPU/68K/Musashi -I$(SM)/Src/Pkgs -I$(O)
CFLAGS_SM := -O2 -w $(INC) -DINLINE="static inline"
CXXFLAGS_SM := -O2 -w -std=c++17 $(INC)
CXX_SRCS := Sound/SCSP.cpp Sound/SCSPDSP.cpp CPU/68K/68K.cpp Util/NewConfig.cpp Util/Format.cpp BlockFile.cpp
GEN := m68kops m68kopac m68kopdm m68kopnz
OBJS := $(addprefix $(O)/,$(notdir $(CXX_SRCS:.cpp=.o))) $(O)/m68kcpu.o $(addprefix $(O)/,$(addsuffix .o,$(GEN)))

all: $(OUT)/sndrender $(OUT)/adpcm

$(OUT)/sndrender: sndrender.cpp $(OBJS)
	$(CXX) $(CXXFLAGS_SM) -o $@ sndrender.cpp $(OBJS) -lm

$(OUT)/adpcm: adpcm.c
	@mkdir -p $(OUT)
	$(CC) -O2 -o $@ adpcm.c

# the 68000's opcode tables, generated as Supermodel's build does (one run makes all of them)
$(O)/m68kmake: $(SM)/Src/CPU/68K/Musashi/m68kmake.c
	@mkdir -p $(O)
	$(CC) -O2 -w -o $@ $<
$(O)/gen.stamp: $(O)/m68kmake $(SM)/Src/CPU/68K/Musashi/m68k_in.c
	$(O)/m68kmake $(O) $(SM)/Src/CPU/68K/Musashi/m68k_in.c
	@touch $@
$(addprefix $(O)/,$(addsuffix .c,$(GEN))) $(O)/m68kops.h: $(O)/gen.stamp

$(O)/%.o: $(O)/%.c $(O)/gen.stamp
	$(CC) $(CFLAGS_SM) -c $< -o $@
$(O)/m68kcpu.o: $(SM)/Src/CPU/68K/Musashi/m68kcpu.c $(O)/gen.stamp
	$(CC) $(CFLAGS_SM) -c $< -o $@
$(O)/SCSP.o: $(SM)/Src/Sound/SCSP.cpp $(O)/gen.stamp
	$(CXX) $(CXXFLAGS_SM) -c $< -o $@
$(O)/SCSPDSP.o: $(SM)/Src/Sound/SCSPDSP.cpp $(O)/gen.stamp
	$(CXX) $(CXXFLAGS_SM) -c $< -o $@
$(O)/68K.o: $(SM)/Src/CPU/68K/68K.cpp $(O)/gen.stamp
	$(CXX) $(CXXFLAGS_SM) -c $< -o $@
$(O)/NewConfig.o: $(SM)/Src/Util/NewConfig.cpp $(O)/gen.stamp
	$(CXX) $(CXXFLAGS_SM) -c $< -o $@
$(O)/Format.o: $(SM)/Src/Util/Format.cpp $(O)/gen.stamp
	$(CXX) $(CXXFLAGS_SM) -c $< -o $@
$(O)/BlockFile.o: $(SM)/Src/BlockFile.cpp $(O)/gen.stamp
	$(CXX) $(CXXFLAGS_SM) -c $< -o $@

clean:
	rm -rf $(O) $(OUT)/sndrender $(OUT)/adpcm

.PHONY: all clean
