# Cross builds shunti IME for RenkuOS.
# Run ./fetch-data.sh first. GEN is the generated folder of a built RenkuOS tree.
#   make                  x86_64
#   make ARCH=x86_gcc2h   the 32-bit hybrid: the add-on is built with gcc 2
#                         like the input_server, shunti_im for x86 (lib/x86)
ARCH ?= x86_64
VERSION := 0.1.0-3
OUT := build/$(ARCH)
ifeq ($(ARCH),x86_64)
GEN ?= $(HOME)/renku/generated
PKG_ARCH := x86_64
CROSS := $(GEN)/cross-tools-x86_64/bin/x86_64-unknown-haiku-
DEVEL := $(GEN)/objects/haiku/x86_64/packaging/packages_build/regular/hpkg_-haiku_devel.hpkg/contents/develop
DEVEL_LIB := $(DEVEL)/lib
REL := $(GEN)/objects/haiku/x86_64/release
GCCLIB := $(wildcard $(GEN)/build_packages/gcc_syslibs-*-x86_64/lib)
PKG_LIB := lib/shunti
REQUIRES := haiku\n\tlib:libstdc++
else
GEN ?= $(HOME)/renku/generated.x86_gcc2h
PKG_ARCH := x86_gcc2
CROSS := $(GEN)/cross-tools-x86/bin/i586-pc-haiku-
CROSS_GCC2 := $(GEN)/cross-tools-x86_gcc2/bin/i586-pc-haiku-
DEVEL_PKGS := $(GEN)/objects/haiku/x86_gcc2/packaging/packages_build/regular
DEVEL := $(DEVEL_PKGS)/hpkg_-haiku_devel.hpkg/contents/develop
DEVEL_LIB := $(DEVEL_PKGS)/hpkg_-haiku_x86_devel.hpkg/contents/develop/lib/x86
REL := $(GEN)/objects/haiku/x86/release
REL_GCC2 := $(GEN)/objects/haiku/x86_gcc2/release
GCCLIB := $(wildcard $(GEN)/build_packages/gcc_x86_syslibs-*-x86_gcc2/lib/x86)
GCC2_LIB := $(wildcard $(GEN)/cross-tools-x86_gcc2/lib/gcc-lib/i586-pc-haiku/*)
PKG_LIB := lib/x86/shunti
# x87 code converts at half the speed. shunti_im_main.o is built without this
# and checks for SSE2 (Pentium 4, Pentium M, every Atom) first.
SSE := -msse2 -mfpmath=sse -mstackrealign
REQUIRES := haiku\n\thaiku_x86\n\tlib:libstdc++_x86
endif
CXX := $(CROSS)g++
STRIP := $(CROSS)strip
HDR := $(DEVEL)/headers
TOOLS := $(GEN)/objects/linux/x86_64/release/tools
HOST := env LD_LIBRARY_PATH=$(GEN)/objects/linux/lib
INC := -idirafter $(HDR) -idirafter $(HDR)/posix -idirafter $(HDR)/bsd \
	-idirafter $(HDR)/gnu -idirafter $(HDR)/os \
	$(foreach d,$(wildcard $(HDR)/os/*/),-idirafter $(d)) \
	-idirafter $(HDR)/os/add-ons/input_server -idirafter $(HDR)/os/add-ons/graphics
LIBS := -B$(DEVEL_LIB) -L$(REL)/kits -L$(REL)/kits/locale \
	-L$(REL)/system/libroot -L$(GCCLIB) -L$(DEVEL_LIB)
CXXFLAGS := -std=c++20 -O2 -g1 -fPIC -Wall -Wno-multichar -DNDEBUG $(SSE)
CORE := text romaji store settings converter style composer unknown_words \
	flow layout typo_alts datetime rephrase
ENGINE := engine glide glide_nn
IM := shunti_im_main shunti_looper candidate_window mode_icon flat_icon
OBJS := $(CORE:%=$(OUT)/core/%.o) $(ENGINE:%=$(OUT)/engine/%.o) $(IM:%=$(OUT)/%.o)
HPKG := build/shunti_ime-$(VERSION)-$(PKG_ARCH).hpkg
PKG := $(OUT)/package

all: $(HPKG)

$(OUT)/core/%.o: upstream/desktop/core/%.cpp
	@mkdir -p $(@D)
	$(CXX) $(CXXFLAGS) -w $(INC) -Iupstream/entry/src/main/cpp -c $< -o $@
$(OUT)/engine/%.o: upstream/entry/src/main/cpp/%.cpp
	@mkdir -p $(@D)
	$(CXX) $(CXXFLAGS) -w $(INC) -c $< -o $@
$(OUT)/%.o: src/%.cpp $(wildcard src/*.h)
	@mkdir -p $(@D)
	$(CXX) $(CXXFLAGS) $(INC) -Iupstream/entry/src/main/cpp -c $< -o $@

$(OUT)/shunti_im_main.o: SSE :=

$(OUT)/shunti_im: $(OBJS)
	$(CXX) $^ $(LIBS) -lbe -lgcc_s -o $@
ifeq ($(ARCH),x86_64)
$(OUT)/shunti_ime: $(OUT)/relay.o
	$(CXX) -shared -Wl,-z,defs -Wl,-soname=shunti_ime $^ $(LIBS) \
		$(REL)/servers/input/input_server -lbe -lgcc_s -o $@
else
# The gcc 2 driver does not find the glue code by itself.
$(OUT)/shunti_ime: src/relay.cpp src/relay_protocol.h
	@mkdir -p $(@D)
	$(CROSS_GCC2)g++ -O2 -fPIC -Wall -Wno-multichar $(INC) -c $< -o $(OUT)/relay.o
	$(CROSS_GCC2)g++ -nostdlib -shared -Xlinker --no-undefined \
		-Xlinker -soname=shunti_ime $(DEVEL)/lib/crti.o $(GCC2_LIB)/crtbeginS.o \
		$(DEVEL)/lib/init_term_dyn.o $(OUT)/relay.o -L$(DEVEL)/lib \
		-L$(REL_GCC2)/kits -L$(REL_GCC2)/system/libroot \
		$(REL_GCC2)/servers/input/input_server -lbe -lroot $(GCC2_LIB)/libgcc.a \
		$(GCC2_LIB)/crtendS.o $(DEVEL)/lib/crtn.o -o $@
endif
$(OUT)/shunti_im.rsrc: src/shunti_im.rdef
	$(HOST) $(TOOLS)/rc/rc -o $@ $<

$(HPKG): $(OUT)/shunti_im $(OUT)/shunti_ime $(OUT)/shunti_im.rsrc packaging/PackageInfo.in $(wildcard data/*)
	rm -rf $(PKG) $@
	mkdir -p $(PKG)/add-ons/input_server/methods $(PKG)/$(PKG_LIB) $(PKG)/data/shunti-ime $(PKG)/data/licenses
	$(STRIP) -o $(PKG)/add-ons/input_server/methods/shunti_ime $(OUT)/shunti_ime
	$(STRIP) -o $(PKG)/$(PKG_LIB)/shunti_im $(OUT)/shunti_im
	$(HOST) $(TOOLS)/xres -o $(PKG)/$(PKG_LIB)/shunti_im $(OUT)/shunti_im.rsrc
	$(HOST) $(TOOLS)/addattr/addattr -t mime BEOS:TYPE application/x-vnd.Be-elfexecutable $(PKG)/$(PKG_LIB)/shunti_im
	$(HOST) $(TOOLS)/addattr/addattr -t mime BEOS:APP_SIG application/x-vnd.RenkuOS-shunti-im $(PKG)/$(PKG_LIB)/shunti_im
	cp data/*.bin data/*.tsv $(PKG)/data/shunti-ime/
	cp data/LICENSE.txt "$(PKG)/data/licenses/shunti IME data"
	sed -e 's/@VERSION@/$(VERSION)/; s/@ARCH@/$(PKG_ARCH)/; s/@REQUIRES@/$(REQUIRES)/' packaging/PackageInfo.in > $(PKG)/.PackageInfo
	$(HOST) $(TOOLS)/package/package create -C $(PKG) $@

.PHONY: all
