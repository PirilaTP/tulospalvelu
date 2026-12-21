# Console programs and unit tests for Linux and macOS.  See posix/README.md.
#
#   make              HkMaali and JukMaali into build/<system>/
#   make HkMaali      individual competition
#   make JukMaali     relay
#   make test         unit tests (Tests/run.sh)
#   make smoke        run HkMaali and JukMaali (posix/smoke_test.py)
#   make clean
#
# Sources and preprocessor definitions come from the Visual Studio projects (VS/),
# Release|Win32 configuration, so that a file or a define added there is built the
# same way here.  posix/ stands in for the Windows API.

UNAME_S := $(shell uname -s)
CXX     ?= g++
PYTHON  ?= python3
BUILD   ?= build/$(UNAME_S)
OPT     ?= -O2 -g

# The sources are UTF-8 with BOM and their narrow literals are meant to be
# Windows-1252, as MSVC and C++Builder compile them; see doc/arkkitehtuuri/merkistot.md.
# char is unsigned (-funsigned-char), as the projects say with /J; vcxproj.py adds it.
# -fpermissive and -w: this is Windows C++ of the 1990s-2010s, compiled as such.
# __linux__ marks the POSIX build in the code; macOS defines it too.
CXXFLAGS = -std=gnu++11 $(OPT) -w -fpermissive -fno-strict-aliasing \
           -finput-charset=UTF-8 -fexec-charset=CP1252 \
           -include posix/include/posix_prelude.h -Iposix/include -Iinclude
ifeq ($(UNAME_S),Darwin)
  CXXFLAGS += -D__linux__
endif
LDLIBS = -lpthread

vcxproj = $(shell $(PYTHON) posix/vcxproj.py $(1) $(2))

TPUTIL_PROJ = VS/Libs/tputilv2.vcxproj
DBBOX_PROJ  = VS/Libs/dbboxm/dbboxm.vcxproj
HK_PROJ     = VS/Hk/HkMaali/HkMaali.vcxproj
JUK_PROJ    = VS/V/JukMaali520.vcxproj

TPUTIL_DEFS := $(call vcxproj,defines,$(TPUTIL_PROJ))
DBBOX_DEFS  := $(call vcxproj,defines,$(DBBOX_PROJ))
HK_DEFS     := $(call vcxproj,defines,$(HK_PROJ))
JUK_DEFS    := $(call vcxproj,defines,$(JUK_PROJ))

TPUTIL_OBJ := $(patsubst %.cpp,$(BUILD)/tputil/%.o,$(call vcxproj,sources,$(TPUTIL_PROJ)))
DBBOX_OBJ  := $(patsubst %.cpp,$(BUILD)/dbbox/%.o,$(call vcxproj,sources,$(DBBOX_PROJ)))
POSIX_OBJ  := $(patsubst %.cpp,$(BUILD)/posix/%.o,$(wildcard posix/*.cpp))
HK_OBJ     := $(patsubst %.cpp,$(BUILD)/hk/%.o,$(call vcxproj,sources,$(HK_PROJ)))
JUK_OBJ    := $(patsubst %.cpp,$(BUILD)/juk/%.o,$(call vcxproj,sources,$(JUK_PROJ)))

.PHONY: all HkMaali JukMaali test smoke clean
all: HkMaali JukMaali
HkMaali: $(BUILD)/HkMaali
JukMaali: $(BUILD)/JukMaali

$(BUILD)/libtputil.a: $(TPUTIL_OBJ) $(POSIX_OBJ)
$(BUILD)/libdbbox.a: $(DBBOX_OBJ)
$(BUILD)/%.a:
	@rm -f $@
	@ar rcs $@ $^

$(BUILD)/HkMaali: $(HK_OBJ) $(BUILD)/libtputil.a $(BUILD)/libdbbox.a
	$(CXX) $(OPT) -o $@ $(HK_OBJ) $(BUILD)/libtputil.a $(BUILD)/libdbbox.a $(LDLIBS)

$(BUILD)/JukMaali: $(JUK_OBJ) $(BUILD)/libtputil.a $(BUILD)/libdbbox.a
	$(CXX) $(OPT) -o $@ $(JUK_OBJ) $(BUILD)/libtputil.a $(BUILD)/libdbbox.a $(LDLIBS)

$(BUILD)/tputil/%.o: %.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) $(TPUTIL_DEFS) -MMD -MP -c $< -o $@

$(BUILD)/dbbox/%.o: %.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) $(DBBOX_DEFS) -MMD -MP -c $< -o $@

$(BUILD)/posix/%.o: %.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) -DWIN32 -DUNICODE -D_UNICODE -funsigned-char -MMD -MP -c $< -o $@

$(BUILD)/hk/%.o: %.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) $(HK_DEFS) -IHk -IHkConsole -ITp -MMD -MP -c $< -o $@

$(BUILD)/juk/%.o: %.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) $(JUK_DEFS) -IJuk -IJukConsole -ITp -MMD -MP -c $< -o $@

test:
	CXX=$(CXX) OUT=$(BUILD)/TpTest ./Tests/run.sh

smoke: all
	$(PYTHON) -I posix/smoke_test.py $(BUILD)

clean:
	rm -rf build

-include $(shell find $(BUILD) -name '*.d' 2>/dev/null)
