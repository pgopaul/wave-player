#!/usr/bin/make -f
# Wave Player — top-level build
#   make            native build (Linux/macOS)
#   make windows    cross-compile Windows VST2 + VST3 + CLAP with MinGW-w64

MINGW ?= x86_64-w64-mingw32

all: generated dpf/Makefile.base.mk
	$(MAKE) -C plugin HAVE_OPENGL=true

windows: generated dpf/Makefile.base.mk
	$(MAKE) -C plugin WINDOWS=true HAVE_OPENGL=true \
		CC=$(MINGW)-gcc-posix CXX=$(MINGW)-g++-posix AR=$(MINGW)-ar WINDRES=$(MINGW)-windres

generated: plugin/WaveIndexData.cpp plugin/Resources.cpp

plugin/WaveIndexData.cpp plugin/Resources.cpp: data/index.tsv art/panel.png art/DejaVuSansCondensed-Bold.ttf tools/embed.py
	python3 tools/embed.py

dpf/Makefile.base.mk:
	git submodule update --init --recursive

render-test: generated
	$(CXX) -O2 -std=gnu++17 -DDGL_USE_FILE_BROWSER -Iplugin -Idpf/distrho -Idpf/distrho/src \
		tools/render_test.cpp plugin/WavePlayerPlugin.cpp plugin/WaveIndexData.cpp -o bin/render_test -lpthread

clean:
	rm -rf bin build plugin/WaveIndexData.cpp plugin/Resources.cpp
	$(MAKE) -C dpf/dgl clean

.PHONY: all windows generated render-test clean
