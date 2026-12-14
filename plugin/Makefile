#!/usr/bin/make -f
# Wave Player plugin (DPF). Build from the repository root with `make` or `make windows`.
NAME = WavePlayer
FILES_DSP = WavePlayerPlugin.cpp WaveIndexData.cpp
FILES_UI  = WavePlayerUI.cpp Resources.cpp
UI_TYPE = opengl
USE_FILE_BROWSER = true
DPF_PATH = ../dpf
DPF_TARGET_DIR = ../bin
DPF_BUILD_DIR = ../build/$(NAME)
include $(DPF_PATH)/Makefile.plugins.mk
TARGETS ?= vst2 vst3 clap
all: $(TARGETS)
