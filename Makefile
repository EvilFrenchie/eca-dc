# eca-dc: the Dreamcast port. The game code (recompiled and decompiled), its shared runtime and the
# host runner come from the eca-decomp submodule; this repository adds the Dreamcast platform
# (dc/game), the asset tools and the disc. docs/LAYOUT.md says how the two fit together.
#
#   make setup          gamedata/ and .venv shared with eca-decomp/ (links)
#   make gen            the hybrid game code: eca-decomp/build/gen (decomp/verified-run.txt, this
#                       port's hot list dc/game/hot.txt); needs the Ghidra drafts in eca-decomp/build
#   make dc             build/eca-dc.elf (KallistiOS: source /opt/toolchains/dc/kos/environ.sh first)
#   make cdi            build/eca-dc.cdi
#   make analyse        once per checkout: the Ghidra project and drafts (GHIDRA=<Ghidra folder>),
#                       and the machine-code transliterations, regenerated from gamedata/
#   make assets         the disc's models, textures and sound from gamedata/ (tools/make_assets.sh)
#   make assets-runner  build/eca-host-assets: the host runner with the model-pack writer (dc/game/modelpack.c)
#   make check          eca-decomp's frame tests and long runs with this port's hot list, then the
#                       Dreamcast image (tools/check.sh); make check-quick: frame tests and the image
DECOMP := eca-decomp
# Python with capstone (tools/ppc2c.py) and with pycparser (tools/decomp2c.py)
PY := $(if $(wildcard .venv/bin/python),$(CURDIR)/.venv/bin/python,python3)
PYC ?= python3
# direct C calls between the decompiled functions (eca-decomp tools/decomp2c.py, DECOMP_DCALL);
# DIRECT_CALLS=0 for the register bridge everywhere
DIRECT_CALLS ?= 1
HOT := $(CURDIR)/dc/game/hot.txt
.PHONY: setup analyse gen dc cdi assets assets-runner check check-quick

setup:
	@[ -e $(DECOMP)/gamedata ] || ln -s ../gamedata $(DECOMP)/gamedata
	@[ -e $(DECOMP)/.venv ] || ! [ -d .venv ] || ln -s ../.venv $(DECOMP)/.venv

analyse:
	cd $(DECOMP) && mkdir -p build && rm -f build/decomp/use.txt && ECA_HOT_LIST=$(HOT) $(PY) tools/ppc2c.py > build/ppc2c.log
	cd $(DECOMP) && $(PY) tools/translit_build.py apply
	cd $(DECOMP) && tools/ghidra_rebuild.sh

gen:
	@[ -d $(DECOMP)/build/decomp/raw ] || { echo "no Ghidra drafts in $(DECOMP)/build/decomp/raw ($(DECOMP)/docs/DECOMP.md)"; exit 1; }
ifeq ($(DIRECT_CALLS),1)
	cd $(DECOMP) && tools/dcall_list.sh decomp/verified-run.txt > build/decomp/dcall.txt
	cd $(DECOMP) && DECOMP_DCALL=build/decomp/dcall.txt $(PYC) tools/decomp2c.py > build/decomp2c.log
else
	cd $(DECOMP) && DECOMP_BRIDGE_ONLY=1 $(PYC) tools/decomp2c.py > build/decomp2c.log
endif
	cd $(DECOMP) && ECA_HOT_LIST=$(HOT) python3 tools/decomp_use.py file decomp/verified-run.txt
	cd $(DECOMP) && ECA_HOT_LIST=$(HOT) $(PY) tools/ppc2c.py > build/ppc2c.log

dc:
	$(MAKE) -f dc/game/Makefile.dc -j10 build/eca-dc.elf

cdi: dc
	$(MAKE) -f dc/game/Makefile.dc cdi

assets:
	tools/make_assets.sh

assets-runner:
	$(MAKE) -C $(DECOMP) -f host/Makefile.host -j10 OUT=$(CURDIR)/build/eca-host-assets OBJ=build/host-obj-ext \
	    EXT_SRCS=$(CURDIR)/dc/game/modelpack.c EXT_CFLAGS=-I$(CURDIR)/dc/game

check:
	tools/check.sh
check-quick:
	tools/check.sh --quick
