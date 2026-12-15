# Klondike, FreeCell, Spider and Pyramid for MS-DOS / FreeDOS / vmdos
# (DJGPP, 32-bit DPMI, SDL3's DOS port): the SDL front end in ../sdl.
#
#   make            KLONDIKE.EXE FREECELL.EXE SPIDER.EXE PYRAMID.EXE in build/,
#                   each with CWSDPMI inside (runs on plain DOS)
#   make dist       build/dist/SOLITAIR: the EXEs, CARDS.ZIP, SOUND.ZIP and a README
#   make run GAME=klondike    try one in DOSBox(-X)
#   make clean
#
# SDL3 with its DOS port, the SDL config headers and CWSDPMI come from
# WarpNES's msdos folder (https://github.com/jasonbrianhall/warpnes), so they
# aren't copied here. Point WARPNES_MSDOS at it; by default a warpnes checkout
# next to this one (../../warpnes/msdos) is used, or `make fetch` clones one
# into msdos/warpnes.
#
# The compiler, as in WarpNES: the djfdyuruiry/djgpp Docker image (pulled
# automatically) when there's no DJGPP cross compiler on the PATH
# (i586-pc-msdosdjgpp-g++; prebuilt:
# https://github.com/andrewwutw/build-djgpp/releases). DOCKER=1 / DOCKER=0
# forces either. Plus GNU make.

SRC     := ../sdl
BUILD   := build
GAMES   := klondike freecell spider pyramid
COMMON  := app gfx cards ui video sound zipfile stb_impl

WARPNES_MSDOS ?= $(firstword $(wildcard ../../warpnes/msdos warpnes/msdos))
SDL     := $(WARPNES_MSDOS)/SDL3
SDLCONF := $(WARPNES_MSDOS)/sdl3-config
CWSDPMI := $(WARPNES_MSDOS)/cwsdpmi/bin
SDL3_LIB = $(BUILD)/libSDL3.a

DJGPP_IMAGE = djfdyuruiry/djgpp
USER_ID  = $(shell id -u)
GROUP_ID = $(shell id -g)
CROSS ?= i586-pc-msdosdjgpp-
ifeq ($(origin DOCKER),undefined)
DOCKER := $(if $(shell command -v $(CROSS)gcc 2>/dev/null),0,1)
endif

ifeq ($(DOCKER),1)
# The solitaire tree (and WarpNES's msdos folder) are mounted; make runs
# again inside the image with DOCKER=0 and the tools without a prefix.
WARPNES_ABS := $(abspath $(WARPNES_MSDOS))
RUN = docker run --rm -v $(abspath ..):/src:z -v $(WARPNES_ABS):/warpnes:z -w /src/msdos \
      -u $(USER_ID):$(GROUP_ID) $(DJGPP_IMAGE) /bin/sh -c
else
CC_DOS   = $(CROSS)gcc
CXX_DOS  = $(CROSS)g++
AR_DOS   = $(CROSS)ar
EXE2COFF = $(shell command -v $(CROSS)exe2coff 2>/dev/null || echo $(dir $(shell command -v $(CROSS)gcc))../i586-pc-msdosdjgpp/bin/exe2coff)
endif

EXES = $(addprefix $(BUILD)/,$(addsuffix .exe,$(GAMES)))

all: check-warpnes $(EXES)

check-warpnes:
	@test -d "$(SDL)/src/video/dos" || { echo "SDL3 for DOS not found (WARPNES_MSDOS=$(WARPNES_MSDOS))."; \
	  echo "Run 'make fetch', or make WARPNES_MSDOS=/path/to/warpnes/msdos"; exit 1; }

# A shallow copy of WarpNES, just for its msdos folder
fetch:
	test -d warpnes || git clone --depth 1 https://github.com/jasonbrianhall/warpnes warpnes

# ---------------------------------------------------------------- SDL3
SDL_CFLAGS = -O2 -DNDEBUG -fno-strict-aliasing -w \
             -DSDL_BUILD_MAJOR_VERSION=3 -DSDL_BUILD_MINOR_VERSION=5 -DSDL_BUILD_MICRO_VERSION=0 \
             -DSDL_STATIC_LIB -DUSING_GENERATED_CONFIG_H \
             -I$(SDLCONF)/build_config -I$(SDLCONF) -I$(SDL)/include -I$(SDL)/src \
             -idirafter $(SDL)/src/video/khronos

# The SDL3 sources for DJGPP (as WarpNES's msdos/Makefile builds them)
SDL_SRCS = \
  src/SDL.c \
  src/SDL_assert.c \
  src/SDL_error.c \
  src/SDL_guid.c \
  src/SDL_hashtable.c \
  src/SDL_hints.c \
  src/SDL_list.c \
  src/SDL_log.c \
  src/SDL_properties.c \
  src/SDL_utils.c \
  src/atomic/SDL_atomic.c \
  src/atomic/SDL_spinlock.c \
  src/audio/SDL_audio.c \
  src/audio/SDL_audiocvt.c \
  src/audio/SDL_audiodev.c \
  src/audio/SDL_audioqueue.c \
  src/audio/SDL_audioresample.c \
  src/audio/SDL_audiotypecvt.c \
  src/audio/SDL_mixer.c \
  src/audio/SDL_wave.c \
  src/audio/disk/SDL_diskaudio.c \
  src/audio/dos/SDL_dosaudio_sb.c \
  src/audio/dummy/SDL_dummyaudio.c \
  src/camera/SDL_camera.c \
  src/camera/dummy/SDL_camera_dummy.c \
  src/core/SDL_core_unsupported.c \
  src/core/dos/SDL_dos.c \
  src/core/dos/SDL_dos_scheduler.c \
  src/cpuinfo/SDL_cpuinfo.c \
  src/dialog/SDL_dialog.c \
  src/dialog/dummy/SDL_dummydialog.c \
  src/dynapi/SDL_dynapi.c \
  src/events/SDL_categories.c \
  src/events/SDL_clipboardevents.c \
  src/events/SDL_displayevents.c \
  src/events/SDL_dropevents.c \
  src/events/SDL_events.c \
  src/events/SDL_eventwatch.c \
  src/events/SDL_keyboard.c \
  src/events/SDL_keymap.c \
  src/events/SDL_keysym_to_keycode.c \
  src/events/SDL_keysym_to_scancode.c \
  src/events/SDL_mouse.c \
  src/events/SDL_notificationevents.c \
  src/events/SDL_pen.c \
  src/events/SDL_quit.c \
  src/events/SDL_scancode_tables.c \
  src/events/SDL_touch.c \
  src/events/SDL_windowevents.c \
  src/events/imKStoUCS.c \
  src/filesystem/SDL_filesystem.c \
  src/filesystem/dos/SDL_sysfilesystem.c \
  src/filesystem/posix/SDL_sysfsops.c \
  src/gpu/SDL_gpu.c \
  src/gpu/xr/SDL_gpu_openxr.c \
  src/gpu/xr/SDL_openxrdyn.c \
  src/haptic/SDL_haptic.c \
  src/haptic/dummy/SDL_syshaptic.c \
  src/hidapi/SDL_hidapi.c \
  src/io/SDL_asyncio.c \
  src/io/SDL_iostream.c \
  src/io/generic/SDL_asyncio_generic.c \
  src/joystick/SDL_gamepad.c \
  src/joystick/SDL_joystick.c \
  src/joystick/SDL_steam_virtual_gamepad.c \
  src/joystick/controller_type.c \
  src/joystick/dos/SDL_sysjoystick.c \
  src/joystick/virtual/SDL_virtualjoystick.c \
  src/libm/e_atan2.c \
  src/libm/e_exp.c \
  src/libm/e_fmod.c \
  src/libm/e_log.c \
  src/libm/e_log10.c \
  src/libm/e_pow.c \
  src/libm/e_rem_pio2.c \
  src/libm/e_sqrt.c \
  src/libm/k_cos.c \
  src/libm/k_rem_pio2.c \
  src/libm/k_sin.c \
  src/libm/k_tan.c \
  src/libm/s_atan.c \
  src/libm/s_copysign.c \
  src/libm/s_cos.c \
  src/libm/s_fabs.c \
  src/libm/s_floor.c \
  src/libm/s_isinf.c \
  src/libm/s_isinff.c \
  src/libm/s_isnan.c \
  src/libm/s_isnanf.c \
  src/libm/s_modf.c \
  src/libm/s_scalbn.c \
  src/libm/s_sin.c \
  src/libm/s_tan.c \
  src/loadso/dummy/SDL_sysloadso.c \
  src/locale/SDL_locale.c \
  src/locale/dummy/SDL_syslocale.c \
  src/main/SDL_main_callbacks.c \
  src/main/SDL_runapp.c \
  src/main/dos/SDL_sysmain_runapp.c \
  src/main/generic/SDL_sysmain_callbacks.c \
  src/misc/SDL_libusb.c \
  src/misc/SDL_url.c \
  src/misc/dummy/SDL_sysurl.c \
  src/notification/SDL_notification.c \
  src/notification/dummy/SDL_dummynotification.c \
  src/power/SDL_power.c \
  src/process/SDL_process.c \
  src/process/dummy/SDL_dummyprocess.c \
  src/render/SDL_render.c \
  src/render/SDL_render_unsupported.c \
  src/render/SDL_yuv_sw.c \
  src/render/direct3d/SDL_render_d3d.c \
  src/render/direct3d/SDL_shaders_d3d.c \
  src/render/direct3d11/SDL_render_d3d11.c \
  src/render/direct3d11/SDL_shaders_d3d11.c \
  src/render/direct3d12/SDL_render_d3d12.c \
  src/render/direct3d12/SDL_shaders_d3d12.c \
  src/render/gpu/SDL_pipeline_gpu.c \
  src/render/gpu/SDL_render_gpu.c \
  src/render/gpu/SDL_shaders_gpu.c \
  src/render/ngage/SDL_render_ngage.c \
  src/render/opengl/SDL_render_gl.c \
  src/render/opengl/SDL_shaders_gl.c \
  src/render/opengles/SDL_render_gles.c \
  src/render/opengles2/SDL_render_gles2.c \
  src/render/opengles2/SDL_shaders_gles2.c \
  src/render/ps2/SDL_render_ps2.c \
  src/render/psp/SDL_render_psp.c \
  src/render/software/SDL_blendfillrect.c \
  src/render/software/SDL_blendline.c \
  src/render/software/SDL_blendpoint.c \
  src/render/software/SDL_drawline.c \
  src/render/software/SDL_drawpoint.c \
  src/render/software/SDL_render_sw.c \
  src/render/software/SDL_triangle.c \
  src/render/vitagxm/SDL_render_vita_gxm.c \
  src/render/vitagxm/SDL_render_vita_gxm_memory.c \
  src/render/vitagxm/SDL_render_vita_gxm_tools.c \
  src/render/vulkan/SDL_render_vulkan.c \
  src/render/vulkan/SDL_shaders_vulkan.c \
  src/sensor/SDL_sensor.c \
  src/sensor/dummy/SDL_dummysensor.c \
  src/stdlib/SDL_crc16.c \
  src/stdlib/SDL_crc32.c \
  src/stdlib/SDL_getenv.c \
  src/stdlib/SDL_iconv.c \
  src/stdlib/SDL_malloc.c \
  src/stdlib/SDL_memcpy.c \
  src/stdlib/SDL_memmove.c \
  src/stdlib/SDL_memset.c \
  src/stdlib/SDL_mslibc.c \
  src/stdlib/SDL_murmur3.c \
  src/stdlib/SDL_qsort.c \
  src/stdlib/SDL_random.c \
  src/stdlib/SDL_stdlib.c \
  src/stdlib/SDL_string.c \
  src/stdlib/SDL_strtokr.c \
  src/storage/SDL_storage.c \
  src/storage/generic/SDL_genericstorage.c \
  src/thread/SDL_thread.c \
  src/thread/dos/SDL_sysmutex.c \
  src/thread/dos/SDL_syssem.c \
  src/thread/dos/SDL_systhread.c \
  src/thread/dos/SDL_systls.c \
  src/thread/generic/SDL_syscond.c \
  src/thread/generic/SDL_sysrwlock.c \
  src/time/SDL_time.c \
  src/time/unix/SDL_systime.c \
  src/timer/SDL_timer.c \
  src/timer/dos/SDL_systimer.c \
  src/tray/SDL_tray_utils.c \
  src/tray/dummy/SDL_tray.c \
  src/video/SDL_RLEaccel.c \
  src/video/SDL_blit.c \
  src/video/SDL_blit_0.c \
  src/video/SDL_blit_1.c \
  src/video/SDL_blit_A.c \
  src/video/SDL_blit_N.c \
  src/video/SDL_blit_auto.c \
  src/video/SDL_blit_copy.c \
  src/video/SDL_blit_slow.c \
  src/video/SDL_bmp.c \
  src/video/SDL_clipboard.c \
  src/video/SDL_egl.c \
  src/video/SDL_fillrect.c \
  src/video/SDL_pixels.c \
  src/video/SDL_rect.c \
  src/video/SDL_rotate.c \
  src/video/SDL_stb.c \
  src/video/SDL_stretch.c \
  src/video/SDL_surface.c \
  src/video/SDL_video.c \
  src/video/SDL_video_unsupported.c \
  src/video/SDL_vulkan_utils.c \
  src/video/SDL_yuv.c \
  src/video/dos/SDL_dosevents.c \
  src/video/dos/SDL_dosframebuffer.c \
  src/video/dos/SDL_dosmodes.c \
  src/video/dos/SDL_dosmouse.c \
  src/video/dos/SDL_dosvideo.c \
  src/video/dummy/SDL_nullevents.c \
  src/video/dummy/SDL_nullframebuffer.c \
  src/video/dummy/SDL_nullvideo.c \
  src/video/yuv2rgb/yuv_rgb_lsx.c \
  src/video/yuv2rgb/yuv_rgb_sse.c \
  src/video/yuv2rgb/yuv_rgb_std.c


SDL_OBJS = $(addprefix $(BUILD)/sdl/,$(SDL_SRCS:.c=.o))

# ---------------------------------------------------------------- the games
OPT      = -O2 -march=i486 -mtune=i586 -fomit-frame-pointer
CXXFLAGS = -std=gnu++17 $(OPT) -Wall -Wno-unused-parameter -I$(SDL)/include
LDFLAGS  = -s

COMMON_OBJS = $(addprefix $(BUILD)/obj/,$(addsuffix .o,$(COMMON)))

ifeq ($(DOCKER),1)
pull-djgpp:
	docker pull $(DJGPP_IMAGE)

# One container builds everything (make -j inside it); the EXEs come out in
# build/ as with a local compiler.
JOBS ?= $(shell nproc 2>/dev/null || echo 2)
docker-build: check-warpnes | pull-djgpp
	$(RUN) "make -j$(JOBS) DOCKER=0 CROSS= CC_DOS=gcc CXX_DOS=g++ AR_DOS=ar EXE2COFF=exe2coff WARPNES_MSDOS=/warpnes $(EXES)"

$(EXES): docker-build ;

.PHONY: pull-djgpp docker-build
else
$(BUILD)/sdl/%.o: $(SDL)/%.c
	@mkdir -p $(dir $@)
	$(CC_DOS) $(SDL_CFLAGS) -MMD -MP -c $< -o $@

$(SDL3_LIB): $(SDL_OBJS)
	rm -f $@
	$(AR_DOS) rcs $@ $(SDL_OBJS)

$(BUILD)/obj/%.o: $(SRC)/%.cpp
	@mkdir -p $(dir $@)
	$(CXX_DOS) $(CXXFLAGS) -MMD -MP -c $< -o $@

$(BUILD)/obj/stb_impl.o: CXXFLAGS += -w

-include $(SDL_OBJS:.o=.d) $(wildcard $(BUILD)/obj/*.d)

# Link, make a COFF image and put CWSDPMI's stub in front: one file that
# runs on plain DOS (under Windows 9x or HDPMI32 their DPMI host is used).
$(BUILD)/%.exe: $(BUILD)/obj/%.o $(COMMON_OBJS) $(SDL3_LIB)
	$(CXX_DOS) $(BUILD)/obj/$*.o $(COMMON_OBJS) $(OPT) $(LDFLAGS) -o $(BUILD)/$*-go32.exe $(SDL3_LIB) -lm
	cd $(BUILD) && cp $*-go32.exe $*.tmp.exe && $(EXE2COFF) $*.tmp.exe && rm $*.tmp.exe
	cat $(CWSDPMI)/CWSDSTUB.EXE $(BUILD)/$*.tmp > $@
	rm -f $(BUILD)/$*.tmp $(BUILD)/$*-go32.exe
endif

# ---------------------------------------------------------------- packaging
DIST := $(BUILD)/dist/SOLITAIR
dist: all
	rm -rf $(BUILD)/dist && mkdir -p $(DIST)
	for g in $(GAMES); do cp $(BUILD)/$$g.exe $(DIST)/`echo $$g | tr a-z A-Z`.EXE; done
	cp ../cards/cards.zip $(DIST)/CARDS.ZIP
	cp ../sound/sound.zip $(DIST)/SOUND.ZIP
	sed 's/$$/\r/' README.md > $(DIST)/README.TXT
	sed 's/$$/\r/' ../LICENSE.md > $(DIST)/LICENSE.TXT
	@echo "Created $(DIST)"

# DOSBox-X (or DOSBox) with the dist folder as C:
GAME ?= klondike
run: dist
	printf '[cpu]\ncore=dynamic\ncputype=pentium\ncycles=max\n[dosbox]\nmachine=svga_s3\nmemsize=64\n[sblaster]\nsbtype=sb16\n[autoexec]\nmount c $(abspath $(DIST))\nc:\nSET BLASTER=A220 I7 D1 H5 T6\n%s.EXE\n' `echo $(GAME) | tr a-z A-Z` > $(BUILD)/dosbox.conf
	$(if $(shell command -v dosbox-x 2>/dev/null),dosbox-x,dosbox) -conf $(BUILD)/dosbox.conf

clean:
	rm -rf $(BUILD)

.PHONY: all check-warpnes fetch dist run clean
